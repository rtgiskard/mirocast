#include <gst/pbutils/gstpluginsbaseversion.h>

#include "wfd_nd/wfd-video-codec.h"
#include "wfd_nd/wfd-audio-codec.h"

#include "utils.h"
#include "utils_gio.h"
#include "wfd_rtsp.h"

static gboolean on_rtsp_recv_cb(GIOChannel * channel, GIOCondition condition,
                                gpointer user_data) {
	auto rtsp   = (WfdRTSP *)user_data;
	auto logger = rtsp->logger;

	auto on_message_ok = [&](GstRTSPMessage * message) {
		auto msg_type = gst_rtsp_message_get_type(message);

		switch (msg_type) {
		case GST_RTSP_MESSAGE_INVALID:
			logger->warn("get invalid message");
		default:
			logger->trace("recv msg with type: {}", (int)msg_type);

			if (rtsp->settings->rtsp.debug)
				gst_rtsp_message_dump(message);

			rtsp->handle_message(message);
			break;
		}
	};

	auto elog_result = [&logger](GstRTSPResult result) {
		g_autofree char * emsg = gst_rtsp_strresult(result);
		logger->error("recv message: [{}] {}", (int)result, emsg);
	};

	// the buf, try to read as rtsp message, init to 0 with {}
	GstRTSPMessage message = {};
	auto           result  = rtsp->recv_message(&message);

	switch (result) {
	case GST_RTSP_OK:
		on_message_ok(&message);

		// release the message
		gst_rtsp_message_unset(&message);

		return G_SOURCE_CONTINUE;

	case GST_RTSP_EEOF:
		logger->info("rtsp connection closed");
		rtsp->disconnect();
		return G_SOURCE_REMOVE;

	case GST_RTSP_EPARSE:
		elog_result(result);

		return G_SOURCE_CONTINUE;

	default:
		elog_result(result);

		// TODO: catch G_IO_STATUS_AGAIN, better handle this
		logger->warn("recv message: unknown error");

		rtsp->disconnect();
		return G_SOURCE_REMOVE;
	}
}

WfdRTSP::WfdRTSP(ServiceSettings * s) : settings(s) {
	logger = spdlog::default_logger()->clone("rtsp");
}

WfdRTSP::~WfdRTSP() {
	if (stage != RS_NULL)
		disconnect();
}

bool WfdRTSP::connect(SView addr, int port) {
	std::string url_str = fmt::format("rtsp://{}:{}/", addr, port);
	logger->info("connect {} ..", url_str);

	if (conn) {
		logger->warn("disconnect exsiting connection");

		// teardown when possible
		if (stage == RS_STREAMING)
			msg_request_M8_teardown(nullptr);

		disconnect();

		// delay 20ms after disconnect
		g_usleep(2e4);
	}

	// init the cseq on connect
	cseq = 0;

	// create rtsp connection for negotiation
	GstRTSPUrl * rtsp_url = nullptr;
	gst_rtsp_url_parse(url_str.c_str(), &rtsp_url);
	gst_rtsp_connection_create(rtsp_url, &conn);
	gst_rtsp_url_free(rtsp_url);

	// connect the source
#if GST_CHECK_PLUGINS_BASE_VERSION(1, 18, 0)
	auto result = gst_rtsp_connection_connect_usec(conn, 1e6 * settings->rtsp.timeout);
#else
	auto tv_timeout = GTimeVal{.tv_sec = settings->rtsp.timeout};
	auto result     = gst_rtsp_connection_connect(conn, &tv_timeout);
#endif
	if (result != GST_RTSP_OK) {
		g_autofree char * msg = gst_rtsp_strresult(result);
		logger->error("connect failed({}): {}", (int)result, msg);

		gst_rtsp_connection_free(conn);
		conn = nullptr;

		return false;
	}

	// reset the related state
	stage    = RS_M0_CONNECTED;
	msg_info = {.presentation_url = fmt::format("rtsp://{}/wfd1.0/streamid=0", addr)};

	// watch the connection socket with glib mainloop
	GSocket * socket = gst_rtsp_connection_get_read_socket(conn);
	channel          = g_io_channel_unix_new(g_socket_get_fd(socket));
	watch_id =
		g_io_add_watch(channel, GIOCondition(G_IO_IN | G_IO_HUP), on_rtsp_recv_cb, this);

	return true;
}

bool WfdRTSP::connect_with_retry(SView addr, int port, uint retry) {
	if (retry == 0 && settings->rtsp.retry > 0)
		retry = settings->rtsp.retry;

	if (retry == 0)
		logger->warn("invalid retry count: {}", retry);

	// connect with retry
	for (uint i = 0; i < retry; i++) {
		if (connect(addr, port)) {
			return true;
		} else {
			logger->warn("connect retry: {}", i);
			m_gloop_wait(1000);
		}
	}

	return false;
}

bool WfdRTSP::disconnect_later() {
	if (stage == RS_NULL)
		return false;

	if (queued_disconnect_id)
		g_source_remove(queued_disconnect_id);

	queued_disconnect_id = g_idle_add(
		[](void * data) {
			auto rtsp = (WfdRTSP *)data;
			rtsp->disconnect();
			return G_SOURCE_REMOVE;
		},
		this);

	return true;
}

bool WfdRTSP::disconnect() {
	if (stage == RS_NULL)
		return false;

	stage    = RS_NULL;
	msg_info = {};

	if (idr_refersh_id)
		idr_refresh_on_streaming(false);

	if (channel) {
		g_source_remove(watch_id);
		watch_id = 0;

		g_io_channel_unref(channel);
		channel = nullptr;
	}

	if (conn) {
		gst_rtsp_connection_free(conn);
		conn = nullptr;
	}

	if (render) {
		delete render;
		render = nullptr;
	}

	// on post disconnect, clear the queued disconnect task if present
	if (queued_disconnect_id) {
		g_source_remove(queued_disconnect_id);
		queued_disconnect_id = 0;
	}

	return true;
}

GstRTSPResult WfdRTSP::recv_message(GstRTSPMessage * message) {
	if (conn == nullptr) {
		logger->warn("recv: connection not ready");
		return GST_RTSP_ERROR;
	}

#if GST_CHECK_PLUGINS_BASE_VERSION(1, 18, 0)
	return gst_rtsp_connection_receive_usec(conn, message, 1e6 * settings->rtsp.timeout);
#else
	auto tv_timeout = GTimeVal{.tv_sec = settings->rtsp.timeout};
	return gst_rtsp_connection_receive(conn, message, &tv_timeout);
#endif
}

GstRTSPResult WfdRTSP::send_message(GstRTSPMessage * message) {
	if (conn == nullptr) {
		logger->warn("send: connection not ready");
		return GST_RTSP_ERROR;
	}

	if (settings->rtsp.debug)
		gst_rtsp_message_dump(message);

#if GST_CHECK_PLUGINS_BASE_VERSION(1, 18, 0)
	return gst_rtsp_connection_send_usec(conn, message, 1e6 * settings->rtsp.timeout);
#else
	auto tv_timeout = GTimeVal{.tv_sec = settings->rtsp.timeout};
	return gst_rtsp_connection_send(conn, message, &tv_timeout);
#endif
}

bool WfdRTSP::handle_message_on_streaming(GstRTSPMessage * message) {

	auto msg_type = gst_rtsp_message_get_type(message);
	// gst_rtsp_message_dump(message);

	switch (msg_type) {
	case GST_RTSP_MESSAGE_REQUEST:
		// TODO: default with ok response
		msg_response_ok(message);

		if (message->type_data.request.method == GST_RTSP_TEARDOWN)
			disconnect();

		if (message->type_data.request.method == GST_RTSP_SET_PARAMETER) {
			auto v = get_line_suffix_in_body_from_message(message, "wfd_trigger_method: ");
			if (v == "TEARDOWN")
				disconnect();
		}

		break;
	default:
		break;
	}

	return true;
}

bool WfdRTSP::handle_message(GstRTSPMessage * message) {

	auto msg_fail = [this](SView s) {
		logger->error(s);
		disconnect();
		return false;
	};

	switch (stage) {
	case RS_NULL:
		logger->warn("stage: {}, missing connection setup", (int)stage);
		break;

	case RS_M0_CONNECTED:
		if (!msg_verify_M1_req(message))
			return msg_fail("get invalid M1 request");

		stage = RS_M1_REQ_RECEIVED;
		logger->debug("stage: {}, response M1 RTSP OPTIONS", (int)stage);
		msg_response_M1_options(message);

		logger->debug("stage: {}, resquest M2 RTSP OPTIONS", (int)stage);
		msg_request_M2_query_support(message);

		stage = RS_M2_REQ_SENT;
		break;

	case RS_M2_REQ_SENT:
		if (!msg_verify_M2_resp(message))
			return msg_fail("get invalid M2 response");

		logger->debug("stage: {}, M2 response received", (int)stage);
		stage = RS_M2_RESP_RECEIVED;
		break;

	case RS_M2_RESP_RECEIVED:
		if (!msg_verify_M3_req(message))
			return msg_fail("get invalid M3 request");

		logger->debug("stage: {}, M3 request received, response M3", (int)stage);
		msg_response_M3_params(message);
		stage = RS_M3_RESP_SENT;
		break;

	case RS_M3_RESP_SENT:
		if (!msg_verify_M4_req(message))
			return msg_fail("get invalid M4 request");

		logger->debug("stage: {}, M4 request received, response M4", (int)stage);

		msg_response_ok(message);
		stage = RS_M4_RESP_SENT;
		break;

	case RS_M4_RESP_SENT:
		if (!msg_verify_M5_req(message))
			return msg_fail("get invalid M5 request");

		logger->debug("stage: {}, M5 request received, trigger setup", (int)stage);
		msg_response_ok(message);

		logger->debug("stage: {}, M6 request setup", (int)stage);
		msg_request_M6_setup(message);
		stage = RS_M6_SETUP_SENT;
		break;

	case RS_M6_SETUP_SENT:
		if (!msg_verify_M6_resp(message))
			return msg_fail("get invalid M6 response");

		logger->debug("stage: {}, M6 response received, request play", (int)stage);

		// msg_info set in msg_verify_M6_resp()
		logger->trace("session id: {}, s_rtp: {}, s_rtcp: {}", msg_info.session_id,
		              msg_info.s_rtp, msg_info.s_rtcp);

		// launch the renderer to wait for rtp stream
		if (!render) {
			render = new Renderer(this);
			render->launch();
		} else
			logger->warn("renderer already present");

		msg_request_M7_play(message);
		stage = RS_STREAMING;
		break;

	case RS_STREAMING:
		logger->debug("stage: {}, get message on streaming", (int)stage);
		handle_message_on_streaming(message);

		// start the idr refresh loop, should run on M7 response
		if (!idr_refersh_id)
			idr_refresh_on_streaming(true);

		break;

	default:
		logger->warn("stage: {}, unexpected stage", (int)stage);
		break;
	}

	return true;
}

std::string WfdRTSP::gen_vcodec_desc_from_settings() {
	g_autoptr(WfdVideoCodec) vcodec = nullptr;

	if (settings->rtsp.vcodec.length() > 0) {
		// NOTE: according to WfdVideoCodec implementation,
		// skip the first 6 chars, accept H.264-codec only
		const int skip_len = 6;

		if (settings->rtsp.vcodec.length() > skip_len) {
			// verify with the conversion
			vcodec = wfd_video_codec_new_from_desc(
				0x00, settings->rtsp.vcodec.substr(skip_len).c_str());
			if (vcodec)
				return settings->rtsp.vcodec;
		}

		logger->warn("invalid vcodec in settings, using default");
	}

	// sink may support multiple resolution with the cea_sup(ref: Miracast spec, MS-WFDPE)
	vcodec          = wfd_video_codec_new();
	vcodec->profile = WFD_H264_PROFILE_HIGH;
	vcodec->level   = 0x10;
	vcodec->cea_sup = 0x07FFFFFF;

	g_autofree gchar * vcodec_desc = wfd_video_get_descriptor(vcodec);
	return vcodec_desc;
}

std::string WfdRTSP::gen_acodec_desc_from_settings() {

	if (settings->rtsp.acodec.length() > 0) {
		bool invalid = false;

		for (SView desc : m_split(settings->rtsp.acodec, ", ")) {
			WfdAudioCodec * acodec = wfd_audio_codec_new_from_desc(m_cs(desc));

			if (acodec)
				wfd_audio_codec_unref(acodec);
			else {
				invalid = true;
				break;
			}
		}

		if (!invalid)
			return settings->rtsp.acodec;

		logger->warn("invalid acodec in settings, using default");
	}

	std::vector<WfdAudioCodec> acodecs = {
		{WFD_AUDIO_LPCM, 0x00000003},
		{WFD_AUDIO_AC3,  0x00000007},
		{WFD_AUDIO_AAC,  0x0000000f},
	};

	std::string acodec_desc;

	for (auto acodec : acodecs) {
		g_autofree gchar * desc = wfd_audio_get_descriptor(&acodec);
		if (acodec_desc.size() > 0)
			acodec_desc += ", ";
		acodec_desc += desc;
	}

	return acodec_desc;
}

std::string WfdRTSP::get_line_suffix_in_body_from_message(GstRTSPMessage * message,
                                                          SView            prefix) {
	guint    len;
	guint8 * ptr = nullptr;
	gst_rtsp_message_get_body(message, &ptr, &len);
	if (!ptr)
		return "";

	std::istringstream stream((const char *)ptr);
	std::string        line;

	while (std::getline(stream, line)) {
		if (line.starts_with(prefix)) {
			// line end with '\r\n', getline remove the '\n' only
			auto len = line.size() - prefix.size() - 1;
			if (len > 0)
				return line.substr(prefix.size(), len);
		}
	}

	return "";
}
