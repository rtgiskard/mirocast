#include <regex>

#include "wfd_renderer.h"

Renderer::Renderer(ServiceSettings * s) : settings(s) {
	logger = spdlog::default_logger()->clone("renderer");
}

bool Renderer::launch() {
	std::string pipeline;

	if (settings->renderer.length() > 0)
		pipeline = settings->renderer;
	else
		pipeline = "udpsrc port={PORT} caps=\"application/x-rtp, media=video\" ! "
				   "rtpjitterbuffer latency=100 ! rtpmp2tdepay ! tsdemux ! "
				   "queue max-size-buffers=0 max-size-time=0 ! h264parse ! "
				   "avdec_h264 ! videoconvert ! autovideosink";

	// replace {PORT} && {ADDR}
	// TODO: auto detect addr
	pipeline = std::regex_replace(pipeline, std::regex("\\{PORT\\}"),
	                              std::to_string(settings->rtp_port));
	pipeline = std::regex_replace(pipeline, std::regex("\\{ADDR\\}"), "0.0.0.0");

	logger->info("launch: {}", pipeline);

	// TODO: log stream info
	// TODO: stop rtsp on player stopped

	GError * err = NULL;
	gst_elem     = gst_parse_launch(pipeline.data(), &err);
	if (err != NULL)
		logger->error("parse gstreamer pipeline: [{}] {}", g_quark_to_string(err->domain),
		              err->message);

	if (gst_elem)
		gst_element_set_state(gst_elem, GST_STATE_PLAYING);

	return true;
}

bool Renderer::stop() {
	if (!gst_elem) {
		logger->warn("not playing");
		return false;
	}

	logger->info("stop");

	gst_element_set_state(gst_elem, GST_STATE_NULL);
	gst_object_unref(gst_elem);

	gst_elem = nullptr;

	return true;
}
