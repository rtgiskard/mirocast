#include <regex>
#include <set>

#include "const.h"
#include "utils_gio.h"
#include "wfd_renderer.h"
#include "wfd_rtsp.h"

// global static counter for gst_init()/gst_deinit()
static uint gst_instance_ct = 0;

// addr set for alive rndrs that care cb() on subp stop
static std::set<void *> subp_rndrs;

Renderer::Renderer(WfdRTSP * rtsp) : rtsp(rtsp) {
	logger = spdlog::default_logger()->clone("renderer");
}

Renderer::~Renderer() {
	if (subp || gst_elem)
		stop();
}

bool Renderer::run_pipeline(SView pipeline) {
	if (gst_elem) {
		logger->warn("pipeline already present");
		return false;
	}

	logger->debug("run pipeline: {}", pipeline);

	// init gstreamer for rtsp
	if (!gst_instance_ct++)
		gst_init(nullptr, nullptr); // TODO: memory leak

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
	if (subp) {
		logger->warn("subprocess already present");
		return false;
	}

	logger->debug("run cmd: {}", cmd);

	subp = m_gsub_process(
		cmd, true, false,
		[](GObject * s, GAsyncResult * r, gpointer d) {
			// the instance may be deleted
			if (!subp_rndrs.contains(d))
				return;

			auto rndr = (Renderer *)d;
			if (rndr->subp || rndr->gst_elem)
				rndr->stop();
		},
		this);

	// add the instance addr to the set on subp start
	subp_rndrs.insert(this);

	return subp ? true : false;
}

bool Renderer::launch(SView title) {
	auto rndr = rtsp->settings->renderer;

	if (rndr.size() == 0) {
		// default to ffplay
		rndr = "ffplay -infbuf -fflags nobuffer -window_title '{TITLE}'"
			   " udp://{ADDR}:{PORT}/wfd1.0/streamid=0";

		/* use gstreamer
		rndr = "gst-launch-1.0 -q "
		       "udpsrc port={PORT} caps=\"application/x-rtp, media=video\" ! "
		       "rtpjitterbuffer latency=100 ! rtpmp2tdepay ! tsdemux name=demux "
		       "demux. ! queue max-size-buffers=0 max-size-time=0 ! "
		       "decodebin ! videoconvert ! autovideosink sync=false "
		       "demux. ! queue max-size-buffers=0 max-size-time=0 ! "
		       "decodebin ! audioconvert ! autoaudiosink sync=false";
		       */

		// TODO: is RTCP auto handled or manually configured?
		// 		RTCP port for server side is returned on M6 resp, hoever the launch
		// 		should run before M6 request to avoid missing frames
		// if (rtsp->settings->rtsp.rtcp_port > 0 && rtsp->msg_info.s_rtcp > 0)
		//	rndr += fmt::format(
		//		" udpsrc port={} caps=\"application/x-rtcp\" ! rtpbin.recv_rtcp_sink_0"
		//		" rtpbin.send_rtcp_src_0 ! udpsink port={} sync=false async=false",
		//		rtsp->settings->rtsp.rtcp_port, rtsp->msg_info.s_rtcp);
	}

	// replace {PORT}, {ADDR}, {TITLE}
	rndr = std::regex_replace(rndr, std::regex("\\{PORT\\}"),
	                          std::to_string(rtsp->settings->rtsp.rtp_port));

	// TODO: auto detect addr
	rndr = std::regex_replace(rndr, std::regex("\\{ADDR\\}"), "0.0.0.0");

	std::string window_title = m_cs(title.size() > 0 ? title : PRJ_NAME);
	rndr = std::regex_replace(rndr, std::regex("\\{TITLE\\}"), window_title);

	SView gst_prefix = "gst:";
	if (rndr.starts_with(gst_prefix))
		return run_pipeline(rndr.substr(gst_prefix.size()));
	else
		return run_cmd(rndr);
}

bool Renderer::stop() {
	logger->info("stop");

	if (subp) {
		g_subprocess_send_signal(subp, SIGTERM);
		g_object_unref(subp);
		subp = nullptr;

		// remove from the set as subp already released
		subp_rndrs.erase(this);
	}

	if (gst_elem) {
		gst_element_set_state(gst_elem, GST_STATE_NULL);
		gst_object_unref(gst_elem);
		gst_elem = nullptr;

		if (!--gst_instance_ct)
			gst_deinit();
	}

	if (rtsp)
		// queue the disconnect to avoid loop
		rtsp->disconnect_later();

	return true;
}
