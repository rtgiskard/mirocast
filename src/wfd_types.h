#ifndef INCLUDE_WFD_TYPES_H
#define INCLUDE_WFD_TYPES_H

#include <stdint.h>
#include <string>
#include <vector>

struct P2PDevConfig {
	std::string name;
};

struct SubElDeviceInfoField {
	uint16_t type          : 2; // 0b01: as Primary Sink
	uint16_t cs_src        : 1; // 0b0: Coupled Sink Operation support by WFD source
	uint16_t cs_sink       : 1; // 0b1: Coupled Sink Operation support by WFD sink
	uint16_t session_avail : 2; // 0b01: session available
	uint16_t discovery     : 1; // 0b1: service discovery support
	uint16_t pc            : 1; // 0b0: prefer wifi direct
	uint16_t cp            : 1; // 0b0: HDCP not supported
	uint16_t time_sync     : 1; // 0b0: Time Synchronization using 802.1AS support
	uint16_t audio_no      : 1; // 0b0: support audio render as primary sink
	uint16_t audio_only    : 1; // 0b0: not audio only device
	uint16_t tlds_pg       : 1; // 0b0: TDLS persistent group not intended
	uint16_t tlds_pg_re    : 1; // 0b0: not re-invocation
	uint16_t rsvd          : 2; // 0b00: reserved
};

struct WfdSubElement {
	uint32_t id  : 8;  // the subelement type
	uint32_t len : 16; // how many of byte for body

	std::byte * body;
};

struct WfdIE {
	uint64_t id       : 8;
	uint64_t len      : 8;
	uint64_t oui      : 24;
	uint64_t oui_type : 8;

	std::vector<WfdSubElement> subs;
};

template <typename T>
inline void set_and_move(std::byte *& ptr, T value) {
	*(T *)ptr  = value;
	ptr       += sizeof(T);
}

std::byte * get_bytes_device_info(int & length, uint16_t port);
std::byte * bytes_from_WfdIE(int & length, WfdIE & ie);

#endif
