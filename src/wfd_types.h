#ifndef INCLUDE_WFD_TYPES_H
#define INCLUDE_WFD_TYPES_H

#include <stdint.h>
#include <string>
#include <vector>

struct P2PDevConfig {
	std::string name;
	int         port;
	int         throughput;
};

struct ElR2DeviceInfoField {
	uint16_t type : 2; // 0x01: WFD R2 Primary Sink
	uint16_t rsvd : 14;
};

struct ElDeviceInfoField {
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
	uint64_t id       : 8;  // 0xdd: IEEE 802.11 vendor specific usage
	uint64_t len      : 8;  // calc: 4 + sum_len(subs)
	uint64_t oui      : 24; // 0x506f9a: Wi-Fi Alliance Specific OUI
	uint64_t oui_type : 8;  // 0x0a: WFD IE version, Wi-Fi Alliance WFD v1.0

	std::vector<WfdSubElement *> subs;
};

inline uint16_t get_bytes_length_subel(WfdSubElement * el) {
	// calc: 1(id) + 2(len) + len(body)
	return 3 + el->len;
}

inline uint16_t get_bytes_length_ie(WfdIE * ie) {
	// calc: 1(id) + 1(len) + len(misc)
	return 2 + ie->len;
}

template <typename T>
void set_and_move_to_be(std::byte *& ptr, const T & value);

WfdIE *         gen_wfd_info_element(const P2PDevConfig * conf);
WfdSubElement * gen_el_device_info(const P2PDevConfig * conf);
WfdSubElement * gen_el_device_info_r2();

bool info_element_to_bytes(WfdIE * ie, std::byte *& bytes);
bool subelement_to_bytes(WfdSubElement * el, std::byte *& bytes);

void free_info_element(WfdIE * ie);
void free_subelement(WfdSubElement * el);

#endif
