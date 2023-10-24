#ifndef INCLUDE_WFD_RTSP_H
#define INCLUDE_WFD_RTSP_H

#include <vector>
#include <gio/gio.h>

#include <gst/gst.h>
#include <gst/rtsp/gstrtsp.h>

#include "wfd_nd/wfd-video-codec.h"
#include "wfd_nd/wfd-audio-codec.h"

#include "types.h"
#include "log.h"

// rtsp connection stage, ref: Miracast SPEC: 4.6
enum RtspStage {
	RS_NULL,             // initial stage, no connection
	RS_M0_CONNECTED,     // just connected, waiting M1 req from source
	RS_M1_REQ_RECEIVED,  // received M1, next: response M1, request M2
	RS_M2_REQ_SENT,      // waiting M2 OPTIONS
	RS_M2_RESP_RECEIVED, // waiting M3 GET_PARAMETER
	RS_M3_RESP_SENT,     // waiting M4 SET_PARAMS
	RS_M4_RESP_SENT,     // waiting M5 trigger setup
	RS_M6_SETUP_SENT,    // requested M6 setup, waiting M6 response
	RS_STREAMING,        // waiting M7 RTP play response
};

struct RtspMsgInfo {
	std::string presentation_url;
	std::string session_id;
};

class WfdRTSP {
  private:
	// load from service settings
	ServiceSettings * settings = nullptr;

	guint        bus_watch_id;
	GstElement * gst_elem = nullptr;

	const gint64 timeout = 1e6; // us, timeout for rtsp connection

	RtspStage   stage    = RS_NULL; // initial stage
	RtspMsgInfo msg_info = {};      // info from response during negotiate

  public:
	WfdRTSP(ServiceSettings * s);
	~WfdRTSP();

	std::shared_ptr<spdlog::logger> logger;

	GstRTSPConnection * conn     = nullptr; // rtsp connection to the source control port
	GIOChannel *        channel  = nullptr; // connection socket channel
	guint               watch_id = 0;       // glib source id to watch

	bool connect(SView addr, int port);
	bool disconnect();

	GstRTSPResult recv_message(GstRTSPMessage * message);
	GstRTSPResult send_message(GstRTSPMessage * message);
	bool          handle_message(GstRTSPMessage * message);

	// msg processor
	bool msg_response_M1_options(GstRTSPMessage * message);
	bool msg_request_M2_query_support(GstRTSPMessage * message);
	bool msg_response_M3_params(GstRTSPMessage * message);
	bool msg_request_M6_setup(GstRTSPMessage * message);
	bool msg_request_M7_play(GstRTSPMessage * message);
	bool msg_request_M8_teardown(GstRTSPMessage * message);
	bool msg_response_ok(GstRTSPMessage * message);

	// utils to extract info from message
	std::string msg_M3_gen_body_text();
	std::string msg_M4_get_presentation_url(GstRTSPMessage * message);
	std::string msg_M6_get_session_id(GstRTSPMessage * message);

	void gen_codecs_from_settings(WfdAudioCodec *& acodec, WfdVideoCodec *& vcodec,
	                              WfdResolution *& resolution);

	bool launch_renderer();
	bool stop_renderer();
};

#endif
