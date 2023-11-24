#ifndef INCLUDE_WFD_MICE_H
#define INCLUDE_WFD_MICE_H

#include <vector>
#include <gio/gio.h>

#include "config.h"
#include "types.h"
#include "log.h"
#include "wfd_rtsp.h"

struct R2_Message {
	uint16_t    size;
	uint8_t     version;
	uint8_t     cmd;
	std::byte * msg;
};

enum R2_CMD_Type {
	SOURCE_READY = 0x01,
	STOP_PROJECTION,
	SECURITY_HANDSHAKE,
	SESSION_REQUEST,
	PIN_CHALLENGE,
	PIN_RESPONSE,
};

struct MiceWatchData {
	guint               id = 0;
	GSocketConnection * conn;
	GIOChannel *        channel;
};

class WfdMICE {
  public:
	std::shared_ptr<spdlog::logger> logger;

	ServiceSettings * settings = nullptr;
	GSocketService *  server   = nullptr;
	std::byte         buffer[512];

	WfdRTSP *       rtsp_client = nullptr; // rtsp client, which can be reused
	MiceWatchData * watch_data  = nullptr; // track connected connection

	WfdMICE(ServiceSettings * settings);
	~WfdMICE();

	bool attach(SView addr = "0.0.0.0", int port = 7250);
	void detach();

	void release_watch();
	void terminate_connection(GSocketConnection * conn);

	void process_buffer(int length, GSocketConnection * conn);
	bool handle_r2_cmd(R2_Message * msg, GSocketConnection * conn);
	uint read_tlv_source_ready(std::byte * ptr, uint8_t & type, void *& value);
	void process_cmd_source_ready(R2_Message * msg, GSocketConnection * conn);
	void process_cmd_stop_projection(R2_Message * msg, GSocketConnection * conn);
	bool launch_rtsp_connection(SView addr, int port);
};

#endif
