#ifndef INCLUDE_WFD_RTSP_H
#define INCLUDE_WFD_RTSP_H

#include <vector>
#include <gio/gio.h>
#include <gst/gst.h>
#include <gst/rtsp/gstrtsp.h>

#include "types.h"
#include "config.h"
#include "log.h"
#include "wfd_renderer.h"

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

	// rtp and rtcp port on server side
	int s_rtp  = -1;
	int s_rtcp = -1;
};

class WfdRTSP {
  private:
	size_t     cseq   = 0;
	RtspStage  stage  = RS_NULL;
	Renderer * render = nullptr;

	// disconnect may be queued to avoid loop: render.stop()
	guint queued_disconnect_id = 0;
	guint idr_refersh_id       = 0;

  public:
	WfdRTSP(ServiceSettings * s);
	~WfdRTSP();

	std::shared_ptr<spdlog::logger> logger;

	ServiceSettings * settings = nullptr;

	RtspMsgInfo msg_info = {}; // info from response during negotiate

	GstRTSPConnection * conn     = nullptr; // rtsp connection to the source control port
	GIOChannel *        channel  = nullptr; // connection socket channel
	guint               watch_id = 0;       // glib source id to watch

	bool connect(SView addr, int port);
	bool connect_with_retry(SView addr, int port, uint retry = 0);
	bool disconnect();
	bool disconnect_later();

	GstRTSPResult recv_message(GstRTSPMessage * message);
	GstRTSPResult send_message(GstRTSPMessage * message);
	bool          handle_message(GstRTSPMessage * message);
	bool          handle_message_on_streaming(GstRTSPMessage * message);

	// msg verification
	bool msg_verify_M1_req(GstRTSPMessage * message);
	bool msg_verify_M2_resp(GstRTSPMessage * message);
	bool msg_verify_M3_req(GstRTSPMessage * message);
	bool msg_verify_M4_req(GstRTSPMessage * message);
	bool msg_verify_M5_req(GstRTSPMessage * message);
	bool msg_verify_M6_resp(GstRTSPMessage * message);

	// msg processor
	bool msg_response_M1_options(GstRTSPMessage * message);
	bool msg_request_M2_query_support(GstRTSPMessage * message);
	bool msg_response_M3_params(GstRTSPMessage * message);
	bool msg_request_M6_setup(GstRTSPMessage * message);
	bool msg_request_M7_play(GstRTSPMessage * message);
	bool msg_request_M8_teardown(GstRTSPMessage * message);
	bool msg_request_M13_idr_refresh(GstRTSPMessage * message);
	bool msg_response_ok(GstRTSPMessage * message);

	// utils to extract info from message
	std::string msg_M3_gen_body_text();
	std::string msg_M6_get_session_id(GstRTSPMessage * message);
	bool        msg_M6_get_ports(GstRTSPMessage * message, int & rtp, int & rtcp);

	void idr_refresh_on_streaming(bool enable);

	std::string get_line_suffix_in_body_from_message(GstRTSPMessage * message, SView prefix);
	std::string gen_acodec_desc_from_settings();
	std::string gen_vcodec_desc_from_settings();
};

#endif
