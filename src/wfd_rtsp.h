#ifndef INCLUDE_WFD_RTSP_H
#define INCLUDE_WFD_RTSP_H

#include <vector>
#include <gio/gio.h>

#include <gst/gst.h>
#include <gst/rtsp/gstrtsp.h>

#include "types.h"
#include "log.h"

class WfdRTSP {
  private:
	guint               bus_watch_id;
	GstElement *        gst_elem = nullptr;
	GstRTSPConnection * conn     = nullptr; // TODO: consider switch to GstRTSPWatch
	gint64              timeout  = 1e6;     // us, timeout for rtsp connection

  public:
	WfdRTSP();
	~WfdRTSP();

	std::byte buffer[256]; // this buffer is only for exceptions

	std::shared_ptr<spdlog::logger> logger;

	bool connect(SView addr, int port);
	bool disconnect();

	bool recv_message(GstRTSPMessage * message);
	bool send_message(GstRTSPMessage * message);

	bool launch_player(SView url);
	bool stop_player();
};

struct RtspWatchData {
	WfdRTSP *    rtsp;
	GIOChannel * channel;
};

#endif
