#include <regex>

#include "utils_gio.h"
#include "wfd_renderer.h"
#include "wfd_rtsp.h"

Renderer::Renderer(WfdRTSP * rtsp) : rtsp(rtsp) {
	logger = spdlog::default_logger()->clone("renderer");
}

Renderer::~Renderer() {
	stop();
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
						  "rtpjitterbuffer latency=100 ! rtpmp2tdepay ! tsdemux name=demux "
						  "demux. ! queue max-size-buffers=0 max-size-time=0 ! "
						  "decodebin ! videoconvert ! autovideosink sync=false "
						  "demux. ! queue max-size-buffers=0 max-size-time=0 ! "
						  "decodebin ! audioconvert ! autoaudiosink sync=false";

	/* TODO: is RTCP auto handled or manually configured?
	if (rtsp->settings->rtsp.rtcp_port > 0 && rtsp->msg_info.s_rtcp > 0)
	    run_str += fmt::format(
	        " udpsrc port={} caps=\"application/x-rtcp\" ! rtpbin.recv_rtcp_sink_0"
	        " rtpbin.send_rtcp_src_0 ! udpsink port={} sync=false async=false",
	        rtsp->settings->rtsp.rtcp_port, rtsp->msg_info.s_rtcp);
	*/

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
	                             std::to_string(rtsp->settings->rtsp.rtp_port));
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

	if (rtsp)
		rtsp->disconnect();

	return true;
}
