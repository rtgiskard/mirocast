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
			logger->debug("recv msg with type: {}", (int)msg_type);
			rtsp->handle_message(&message);
			break;
		}

		return G_SOURCE_CONTINUE;
	}

	// fallback to the low level socket read
	logger->debug("failed to recv message, fallback to socket read");

	gsize     length = 0;
	GError *  error  = nullptr;
	GIOStatus status = g_io_channel_read_chars(channel, (gchar *)rtsp->buffer,
	                                           sizeof(rtsp->buffer), &length, &error);
	if (error) {
		logger->error("failed to read rtsp mesage: {}", error->message);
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

WfdRTSP::WfdRTSP() {
	// log with sub category
	logger = spdlog::default_logger()->clone("rtsp");
}

WfdRTSP::~WfdRTSP() {
	if (gst_elem) {
		gst_element_set_state(gst_elem, GST_STATE_NULL);
		g_source_remove(bus_watch_id);
		gst_object_unref(gst_elem);
	}
}

void WfdRTSP::load_settings(const ServiceSettings * settings) {
	rtp_port  = settings->port;
	acodec    = settings->acodec;
	vcodec    = settings->vcodec;
	uibc_caps = settings->uibc_caps;
}

bool WfdRTSP::connect(SView addr, int port) {
	// TODO: connect to rtsp control port of the source and negotiate
	std::string url_str = fmt::format("rtsp://{}:{}/", addr, port);
	logger->info("connect {} ..", url_str);

	if (conn) {
		logger->warn("disconnect exsiting connection");
		disconnect();

		// delay 100ms after disconnect
		g_usleep(1e5);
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
	stage    = RS_M0_INVALID;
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
	if (stage == RS_DONE) {
		msg_request_M8_teardown(nullptr);
		stage = RS_NONE;
	}

	if (gst_elem)
		stop_player();

	if (conn) {
		gst_rtsp_connection_free(conn);
		conn = nullptr;
	}

	stage    = RS_NONE;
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
		return false;
	}
}

bool WfdRTSP::handle_message(GstRTSPMessage * message) {
	// TODO: what if the status code is not OK
	switch (stage) {
	case RS_NONE:
		logger->warn("stage: NONE, missing connection setup");
		break;

	case RS_M0_INVALID:
		logger->debug("stage: {}, get M1 request, response M1", (int)stage);
		msg_response_M1_options(message);
		stage = RS_M1_SOURCE_QUERY_OPTIONS;

		logger->debug("stage: {}, request M2", (int)stage);
		msg_request_M2_query_support(message);
		stage = RS_M2_SINK_QUERY_OPTIONS;
		break;

	case RS_M2_SINK_QUERY_OPTIONS:
		logger->debug("stage: {}, get M2 resp, waiting M3 req", (int)stage);
		stage = RS_M3_SOURCE_GET_PARAMS;
		break;

	case RS_M3_SOURCE_GET_PARAMS:
		logger->debug("stage: {}, get M3 req, response M3", (int)stage);
		msg_response_M3_params(message);
		stage = RS_M4_SOURCE_SET_PARAMS;
		logger->debug("stage: {}, waiting M4 req", (int)stage);
		break;

	case RS_M4_SOURCE_SET_PARAMS:
		logger->debug("stage: {}, get M4 req, response ok", (int)stage);
		// msg_info.presentation_url = msg_M4_get_presentation_url(message);
		msg_response_ok(message);
		stage = RS_M5_SOURCE_TRIGGER_SETUP;
		break;

	case RS_M5_SOURCE_TRIGGER_SETUP:
		logger->debug("stage: {}, get M5 req, response ok", (int)stage);
		msg_response_ok(message);
		stage = RS_M6_RTP_SETUP;

		// TODO: play on rtp, then inform source to play
		// launch_player(msg_info.presentation_url);

		logger->debug("stage: {}, request M6 setup", (int)stage);
		msg_request_M6_setup(message);
		stage = RS_M7_RTP_PLAY;
		break;

	case RS_M7_RTP_PLAY:
		logger->debug("stage: {}, get M6 resp", (int)stage);
		msg_info.session_id = msg_M6_get_session_id(message);
		logger->trace("session id: {}", msg_info.session_id);
		msg_request_M7_play(message);
		stage = RS_DONE;
		break;

	case RS_DONE:
		logger->debug("stage: {}, other exchange", (int)stage);
		msg_response_ok(message);
		break;

	default:
		logger->warn("stage: {}, unexpected stage", (int)stage);
		break;
	}

	return true;
}

/* gstreamer player */

// from wds
static void on_gst_source_setup_cb(GstElement * playbin, GstElement * source,
                                   gpointer user_data) {
	// TODO: gst caps adjust as need
	GstCaps * caps = gst_caps_new_simple("application/x-rtp", "media", G_TYPE_STRING, "video",
	                                     "clock-rate", G_TYPE_INT, 1, "encoding-name",
	                                     G_TYPE_STRING, "MP2T", NULL);

	g_object_set(source, "caps", caps, NULL);
	gst_caps_unref(caps);
}

static gboolean on_gst_bus_cb(GstBus * bus, GstMessage * message, gpointer data) {

	auto rtsp   = (WfdRTSP *)data;
	auto logger = rtsp->logger;

	GError * err   = nullptr;
	gchar *  debug = nullptr;

	switch (GST_MESSAGE_TYPE(message)) {
	case GST_MESSAGE_ERROR:
		gst_message_parse_error(message, &err, &debug);
		logger->debug(debug);
		logger->error("[{}] {}", g_quark_to_string(err->domain), err->message);
		g_error_free(err);
		g_free(debug);
		break;
	case GST_MESSAGE_WARNING:
		gst_message_parse_warning(message, &err, &debug);
		logger->debug(debug);
		logger->warn("[{}] {}", g_quark_to_string(err->domain), err->message);
		g_error_free(err);
		g_free(debug);
		break;
	case GST_MESSAGE_INFO:
		gst_message_parse_info(message, &err, &debug);
		logger->debug(debug);
		logger->info("[{}] {}", g_quark_to_string(err->domain), err->message);
		g_error_free(err);
		g_free(debug);
		break;
	default:
		logger->warn("get unhandled message");
		break;
	}

	return true;
}

bool WfdRTSP::launch_player(SView url) {
	std::string gst_pipeline = "playbin uri=" + std::string(url);

	GError * err = NULL;
	gst_elem     = gst_parse_launch(gst_pipeline.c_str(), &err);
	if (err != NULL)
		logger->error("parse gstreamer pipeline: [{}] {}", g_quark_to_string(err->domain),
		              err->message);

	if (gst_elem) {
		GstBus * bus = gst_pipeline_get_bus(GST_PIPELINE(gst_elem));
		bus_watch_id = gst_bus_add_watch(bus, on_gst_bus_cb, this);
		gst_object_unref(bus);

		g_signal_connect(gst_elem, "source-setup", G_CALLBACK(on_gst_source_setup_cb), NULL);
		gst_element_set_state(gst_elem, GST_STATE_PLAYING);
	}

	return true;
}

bool WfdRTSP::stop_player() {
	if (!gst_elem) {
		logger->warn("not playing");
		return false;
	}

	logger->info("stop playing");

	GstState current_state;
	gst_element_get_state(gst_elem, &current_state, NULL, GST_CLOCK_TIME_NONE);
	gst_element_set_state(gst_elem, GST_STATE_NULL);

	g_source_remove(bus_watch_id);
	gst_object_unref(gst_elem);

	gst_elem     = nullptr;
	bus_watch_id = 0;

	return true;
}
