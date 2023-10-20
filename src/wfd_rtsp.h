#ifndef INCLUDE_WFD_RTSP_H
#define INCLUDE_WFD_RTSP_H

#include <vector>
#include <gio/gio.h>

#include "wfd/wfd-client.h"

#include "types.h"
#include "log.h"

class WfdRTSP {
  private:
	GstElement * gst_elem;
	guint        bus_watch_id;

	// TODO: consider switch to GstRTSPWatch
	GstRTSPConnection * conn;
	gint64              timeout = 1e6; // us, timeout for rtsp connection

  public:
	std::shared_ptr<spdlog::logger> logger;

	std::byte   buffer[512];
	WfdClient * wfd_cli = nullptr;

	WfdRTSP();
	~WfdRTSP();

	bool connect(SView addr = "0.0.0.0", int port = 7250);
	bool disconnect();

	bool read_message();
	bool send_message();

	bool launch_player(SView url);
	bool stop_player();
};

struct RtspWatchData {
	WfdRTSP *    rtsp;
	GIOChannel * channel;
};

#endif
