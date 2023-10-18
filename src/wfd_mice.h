#ifndef INCLUDE_WFD_MICE_H
#define INCLUDE_WFD_MICE_H

#include <cstdint>
#include <vector>
#include <gio/gio.h>
#include "wfd/wfd-client.h"

#include "types.h"
#include "log.h"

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

class WfdMICE;

struct ChannelWatchData {
	WfdMICE *           mice;
	GSocketConnection * conn;
};

class WfdMICE {
  public:
	WfdClient *      wfd_cli = nullptr;
	GSocketService * server  = nullptr;

	std::vector<GSocketConnection *> conns;

	std::byte buffer[512];

	std::shared_ptr<spdlog::logger> logger;

	WfdMICE();
	~WfdMICE();

	bool attach(SView addr = "0.0.0.0", int port = 7250);
	void detach();

	bool launch_rtsp_client(SView addr, int port);
	bool handle_r2_cmd(R2_Message * msg, GSocketConnection * conn);
	uint read_tlv_source_ready(std::byte * ptr, uint8_t & type, void *& value);
	void on_cmd_source_ready(R2_Message * msg, GSocketConnection * conn);

	static bool on_r2_cmd_cb(GIOChannel * channel, GIOCondition condition,
	                         gpointer user_data);
	static bool on_incoming_cb(GSocketService * service, GSocketConnection * connection,
	                           GObject * source_object, gpointer user_data);

	// convert buffer data to message struct in place with respect to the endian
	static bool message_from_buffer_in_place(std::byte * ptr);
};

#endif
