#include "wfd_rtsp.h"

WfdRTSP::WfdRTSP() {
	// log with sub category
	logger = spdlog::default_logger()->clone("wfd_rtsp");
}

WfdRTSP::~WfdRTSP() {

	if (gst_elem) {
		gst_element_set_state(gst_elem, GST_STATE_NULL);
		g_source_remove(bus_watch_id);
		gst_object_unref(gst_elem);
	}
}

static void on_recv_message() {}

bool WfdRTSP::connect(SView addr, int port) {
	// TODO: connect to rtsp control port of the source and negotiate

	return true;
}

bool WfdRTSP::disconnect() {
	if (gst_elem)
		stop_player();

	return true;
}

/* gstreamer player */

// from wds
static void on_gst_source_setup_cb(GstElement * playbin, GstElement * source,
                                   gpointer user_data) {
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
	if (err != NULL) {
		logger->error("parse gstreamer pipeline: [{}] {}", g_quark_to_string(err->domain),
		              err->message);
	}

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
