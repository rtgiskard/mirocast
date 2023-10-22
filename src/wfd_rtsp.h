#ifndef INCLUDE_WFD_RTSP_H
#define INCLUDE_WFD_RTSP_H

#include <vector>
#include <gio/gio.h>

#include <gst/gst.h>
#include <gst/rtsp/gstrtsp.h>

#include "wfd/wfd-params.h"

#include "types.h"
#include "log.h"

enum RtspStage {
	RS_NONE,                    // initial stage, no connection
	RS_M0_INVALID,              // tcp connection done, waiting M1 from source
	RS_M1_SOURCE_QUERY_OPTIONS, // received M1, send back M1, will send M2
	RS_M2_SINK_QUERY_OPTIONS,   // waiting M2 OPTIONS
	RS_M3_SOURCE_GET_PARAMS,    // waiting M3 GET_PARAMETER
	RS_M4_SOURCE_SET_PARAMS,    // waiting M4 SET_PARAMS
	RS_M5_SOURCE_TRIGGER_SETUP, // waiting M5 trigger setup
	RS_M6_RTP_SETUP,            // received M5, send M6 request, wait M6 response
	RS_M7_RTP_PLAY,             // waiting M7 RTP setup

	RS_DONE = 6666,
};

struct RtspMsgInfo {
	std::string presentation_url;
	std::string session_id;
};

class WfdRTSP {
  private:
	guint        bus_watch_id;
	GstElement * gst_elem = nullptr;

	// load from service settings
	guint       rtp_port  = 0;
	std::string vcodec    = "";
	std::string acodec    = "";
	std::string uibc_caps = "";

	gint64 timeout = 1e6; // us, timeout for rtsp connection

	RtspStage   stage    = RS_NONE; // initial stage
	RtspMsgInfo msg_info = {};      // info from response during negotiate

  public:
	WfdRTSP();
	~WfdRTSP();

	GstRTSPConnection * conn = nullptr; // TODO: consider switch to GstRTSPWatch
	std::byte           buffer[256];    // this buffer is only for exceptions

	std::shared_ptr<spdlog::logger> logger;

	void load_settings(const ServiceSettings * settings);

	bool connect(SView addr, int port);
	bool disconnect();

	bool recv_message(GstRTSPMessage * message);
	bool send_message(GstRTSPMessage * message);
	bool handle_message(GstRTSPMessage * message);

	// msg processor
	bool msg_response_M1_options(GstRTSPMessage * message);
	bool msg_request_M2_query_support(GstRTSPMessage * message);
	bool msg_response_M3_params(GstRTSPMessage * message);
	bool msg_request_M6_setup(GstRTSPMessage * message);
	bool msg_request_M7_play(GstRTSPMessage * message);
	bool msg_request_M8_teardown(GstRTSPMessage * message);
	bool msg_response_ok(GstRTSPMessage * message);

	// utils to extract info from message
	WfdParams * msg_M3_gen_params();
	std::string msg_M3_gen_params_body();
	std::string msg_M3_gen_params_body_fixed();
	std::string msg_M4_get_presentation_url(GstRTSPMessage * message);
	std::string msg_M6_get_session_id(GstRTSPMessage * message);

	bool launch_player(SView url);
	bool stop_player();
};

struct RtspWatchData {
	WfdRTSP *    rtsp;
	GIOChannel * channel;
};

#endif
