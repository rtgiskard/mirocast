#include <regex>

#include "wfd_rtsp.h"

bool WfdRTSP::launch_renderer() {
	// TODO: renderer

	std::string renderer;

	if (settings->renderer.length() > 0)
		renderer = settings->renderer;
	else
		renderer = "udpsrc port={PORT} caps=\"application/x-rtp, media=video\" ! "
				   "rtpjitterbuffer latency=100 ! rtpmp2tdepay ! tsdemux ! "
				   "queue max-size-buffers=0 max-size-time=0 ! h264parse ! "
				   "avdec_h264 ! videoconvert ! autovideosink";

	// replace {PORT} && {ADDR}
	// TODO: auto detect addr
	renderer = std::regex_replace(renderer, std::regex("\\{PORT\\}"),
	                              std::to_string(settings->rtp_port));
	renderer = std::regex_replace(renderer, std::regex("\\{ADDR\\}"), "0.0.0.0");

	logger->info("renderer: {}", renderer);

	GError * err = NULL;
	gst_elem     = gst_parse_launch(renderer.data(), &err);
	if (err != NULL)
		logger->error("parse gstreamer pipeline: [{}] {}", g_quark_to_string(err->domain),
		              err->message);

	if (gst_elem)
		gst_element_set_state(gst_elem, GST_STATE_PLAYING);

	return true;
}

bool WfdRTSP::stop_renderer() {
	if (!gst_elem) {
		logger->warn("not playing");
		return false;
	}

	logger->info("stop playing");

	gst_element_set_state(gst_elem, GST_STATE_NULL);
	gst_object_unref(gst_elem);

	gst_elem = nullptr;

	return true;
}
