#include "spdlog/fmt/bin_to_hex.h"

#include "wfd_rtsp.h"

static gboolean on_rtsp_recv_cb(GIOChannel * channel, GIOCondition condition,
                                gpointer user_data) {
	auto data   = (RtspWatchData *)user_data;
	auto rtsp   = data->rtsp;
	auto logger = data->rtsp->logger;

	// TODO: it's possible conn == nullptr

	// try to read as rtsp message
	GstRTSPMessage message = {}; // required to initialize to 0
	if (rtsp->recv_message(&message)) {
		auto msg_type = gst_rtsp_message_get_type(&message);

		switch (msg_type) {
		case GST_RTSP_MESSAGE_INVALID:
			logger->warn("get invalid message");
		default:
			logger->trace("recv msg with type: {}", (int)msg_type);
			rtsp->handle_message(&message);
			break;
		}

		gst_rtsp_message_unset(&message);

		return G_SOURCE_CONTINUE;
	}

	// fallback to the low level socket read
	logger->debug("fallback to socket read");

	gsize     length = 0;
	GError *  error  = nullptr;
	GIOStatus status = g_io_channel_read_chars(channel, (gchar *)rtsp->buffer,
	                                           sizeof(rtsp->buffer), &length, &error);
	if (error) {
		logger->error("channel read: {}", error->message);
		g_error_free(error);
	}

	auto release = [](RtspWatchData * data) {
		g_io_channel_unref(data->channel);
		delete data;
	};

	switch (status) {
	case G_IO_STATUS_EOF:
		logger->info("rtsp connection closed");
		rtsp->disconnect();
		release(data);
		return G_SOURCE_REMOVE;
	case G_IO_STATUS_ERROR:
		logger->warn("channel read: error");
		release(data);
		return G_SOURCE_REMOVE;
	case G_IO_STATUS_AGAIN:
		logger->warn("channel read: again");
		return G_SOURCE_CONTINUE;
	case G_IO_STATUS_NORMAL:
		logger->warn("read bytes on recv message: {}",
		             spdlog::to_hex(rtsp->buffer, rtsp->buffer + length));
		return G_SOURCE_CONTINUE;
	default:
		return G_SOURCE_CONTINUE;
	}
}

WfdRTSP::WfdRTSP(ServiceSettings * s) : settings(s) {
	// log with sub category
	logger = spdlog::default_logger()->clone("rtsp");
}

WfdRTSP::~WfdRTSP() { disconnect(); }

bool WfdRTSP::connect(SView addr, int port) {
	// TODO: connect to rtsp control port of the source and negotiate
	std::string url_str = fmt::format("rtsp://{}:{}/", addr, port);
	logger->info("connect {} ..", url_str);

	if (conn) {
		logger->warn("disconnect exsiting connection");

		// teardown when possible
		if (stage == RS_STREAMING)
			msg_request_M8_teardown(nullptr);

		// TODO: may trigger disconnect again for socket EOF in the callback
		disconnect();

		// delay 20ms after disconnect
		g_usleep(2e4);
	}

	// create rtsp connection for negotiation
	GstRTSPUrl * rtsp_url = nullptr;
	gst_rtsp_url_parse(url_str.data(), &rtsp_url);
	gst_rtsp_connection_create(rtsp_url, &conn);
	gst_rtsp_url_free(rtsp_url);

	// connect the source
	auto result = gst_rtsp_connection_connect_usec(conn, timeout);
	if (result != GST_RTSP_OK) {
		auto msg = gst_rtsp_strresult(result);
		logger->error("connect failed({}): {}", (int)result, msg);
		g_free(msg);
		return false;
	}

	// reset the related state
	stage    = RS_M0_CONNECTED;
	msg_info = {.presentation_url = fmt::format("rtsp://{}/wfd1.0/streamid=0", addr)};

	// watch the connection socket with glib mainloop
	GSocket *    socket  = gst_rtsp_connection_get_read_socket(conn);
	GIOChannel * channel = g_io_channel_unix_new(g_socket_get_fd(socket));

	g_io_channel_set_encoding(channel, nullptr, nullptr);

	auto data = new RtspWatchData{
		.rtsp    = this,
		.channel = channel,
	};

	auto condition = G_IO_IN | G_IO_HUP;
	g_io_add_watch(channel, GIOCondition(condition), on_rtsp_recv_cb, data);

	return true;
}

bool WfdRTSP::disconnect() {
	if (gst_elem)
		stop_renderer();

	if (conn) {
		gst_rtsp_connection_free(conn);
		conn = nullptr;
	}

	stage    = RS_NULL;
	msg_info = {};

	return true;
}

bool WfdRTSP::recv_message(GstRTSPMessage * message) {
	if (conn == nullptr) {
		logger->warn("recv: connection not ready");
		return false;
	}

	GstRTSPResult result = gst_rtsp_connection_receive_usec(conn, message, timeout);

	switch (result) {
	case GST_RTSP_OK:
		return true;
	default:
		logger->warn("failed to recv rtsp message");
		return false;
	}
}

bool WfdRTSP::send_message(GstRTSPMessage * message) {
	if (conn == nullptr) {
		logger->warn("send: connection not ready");
		return false;
	}

	GstRTSPResult result = gst_rtsp_connection_send_usec(conn, message, timeout);

	switch (result) {
	case GST_RTSP_OK:
		return true;
	default:
		logger->warn("failed to send rtsp message");
		return false;
	}
}

bool WfdRTSP::handle_message(GstRTSPMessage * message) {
	// TODO: what if the status code is not OK
	switch (stage) {
	case RS_NULL:
		logger->warn("stage: {}, missing connection setup", (int)stage);
		break;

	case RS_M0_CONNECTED:
		stage = RS_M1_REQ_RECEIVED;
		logger->debug("stage: {}, response M1 RTSP OPTIONS", (int)stage);
		msg_response_M1_options(message);

		logger->debug("stage: {}, resquest M2 RTSP OPTIONS", (int)stage);
		msg_request_M2_query_support(message);

		stage = RS_M2_REQ_SENT;
		break;

	case RS_M2_REQ_SENT:
		logger->debug("stage: {}, M2 response received", (int)stage);
		stage = RS_M2_RESP_RECEIVED;
		break;

	case RS_M2_RESP_RECEIVED:
		logger->debug("stage: {}, M3 request received, response M3", (int)stage);
		msg_response_M3_params(message);
		stage = RS_M3_RESP_SENT;
		break;

	case RS_M3_RESP_SENT:
		logger->debug("stage: {}, M4 request received, response M4", (int)stage);
		// msg_info.presentation_url = msg_M4_get_presentation_url(message);
		msg_response_ok(message);
		stage = RS_M4_RESP_SENT;
		break;

	case RS_M4_RESP_SENT:
		logger->debug("stage: {}, M5 request received, trigger setup", (int)stage);
		msg_response_ok(message);

		// TODO: play on rtp, then inform source to play
		launch_renderer();

		logger->debug("stage: {}, M6 request setup", (int)stage);
		msg_request_M6_setup(message);
		stage = RS_M6_SETUP_SENT;
		break;

	case RS_M6_SETUP_SENT:
		logger->debug("stage: {}, M6 response received, request play", (int)stage);
		msg_info.session_id = msg_M6_get_session_id(message);
		logger->trace("session id: {}", msg_info.session_id);
		msg_request_M7_play(message);
		stage = RS_STREAMING;
		break;

	case RS_STREAMING:
		logger->debug("stage: {}, other exchange", (int)stage);
		msg_response_ok(message);
		break;

	default:
		logger->warn("stage: {}, unexpected stage", (int)stage);
		break;
	}

	return true;
}
