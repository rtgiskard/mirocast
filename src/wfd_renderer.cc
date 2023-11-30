#include <regex>

#include "utils_gio.h"
#include "wfd_renderer.h"
#include "wfd_rtsp.h"

Renderer::Renderer(WfdRTSP * rtsp) : rtsp(rtsp) {
	logger = spdlog::default_logger()->clone("renderer");
}

Renderer::~Renderer() { stop(); }

static void on_state_changed(GstBus * bus, GstMessage * msg, gpointer data) {
	auto rndr = (Renderer *)data;

	GstState old_state, new_state, pending_state;
	gst_message_parse_state_changed(msg, &old_state, &new_state, &pending_state);

	if (new_state == GST_STATE_NULL)
		rndr->stop();
}

bool Renderer::run_pipeline(SView pipeline) {
	if (gst_elem) {
		logger->warn("pipeline already present");
		return false;
	}

	logger->debug("run pipeline: {}", pipeline);

	// TODO: log stream info
	// TODO: stop rtsp on player stopped

	GError * err = NULL;
	gst_elem     = gst_parse_launch(pipeline.data(), &err);
	if (err != NULL) {
		logger->error("parse gstreamer pipeline: [{}] {}", g_quark_to_string(err->domain),
		              err->message);
		return false;
	}

	if (!gst_elem)
		return false;

	gst_bus = gst_element_get_bus(gst_elem);
	gst_bus_add_signal_watch(gst_bus);
	g_signal_connect(gst_bus, "message::state-changed", G_CALLBACK(on_state_changed), this);

	gst_element_set_state(gst_elem, GST_STATE_PLAYING);

	return true;
}

bool Renderer::run_cmd(SView cmd) {
	logger->debug("run cmd: {}", cmd);
	return m_gsub_call(
		cmd, false,
		[](GObject * s, GAsyncResult * r, gpointer d) {
			auto rndr = (Renderer *)d;
			rndr->stop();
		},
		this);
}

bool Renderer::launch() {
	bool        is_cmd  = false;
	std::string run_str = "udpsrc port={PORT} caps=\"application/x-rtp, media=video\" ! "
						  "rtpjitterbuffer latency=100 ! rtpmp2tdepay ! tsdemux ! "
						  "queue max-size-buffers=0 max-size-time=0 ! h264parse ! "
						  "avdec_h264 ! videoconvert ! autovideosink";

	SView rndr = rtsp->settings->renderer;

	if (rndr.length() > 0) {
		SView cmd_prefix = "ext:";
		if (rndr.starts_with(cmd_prefix)) {
			is_cmd  = true;
			run_str = rndr.substr(cmd_prefix.size());
		} else
			run_str = rndr;
	}

	// replace {PORT} && {ADDR}
	run_str = std::regex_replace(run_str, std::regex("\\{PORT\\}"),
	                             std::to_string(rtsp->settings->rtp_port));
	// TODO: auto detect addr
	run_str = std::regex_replace(run_str, std::regex("\\{ADDR\\}"), "0.0.0.0");

	return is_cmd ? run_cmd(run_str) : run_pipeline(run_str);
}

bool Renderer::stop() {
	logger->info("stop");

	if (gst_elem) {
		gst_element_set_state(gst_elem, GST_STATE_NULL);
		gst_object_unref(gst_elem);
		gst_elem = nullptr;
	}

	if (gst_bus) {
		gst_bus_remove_signal_watch(gst_bus);
		gst_object_unref(gst_bus);
		gst_bus = nullptr;
	}

	// delay the disconnect after current call finished
	if (rtsp) {
		g_idle_add(
			[](void * data) {
				auto rtsp = (WfdRTSP *)data;
				rtsp->disconnect();
				return G_SOURCE_REMOVE;
			},
			rtsp);
	}

	return true;
}
