#ifndef INCLUDE_WFD_IE_H
#define INCLUDE_WFD_IE_H

#include <stdint.h>
#include <string>
#include <vector>

#include "types.h"

enum CoupledState {
	CS_NONE     = 0b00,
	CS_COUPLED  = 0b01,
	CS_TEARDOWN = 0b10,
	CS_RESERVED = 0b11,
};

struct IEConfig {
	std::string name;

	int          throughput;
	CoupledState cp_state;

	std::vector<MAC>         bssids;   // ap/go bssid
	std::vector<MAC>         macaddrs; // wifi macaddr (which connect to an ap)
	std::vector<std::string> addrs;    // ip addrs
};

struct R2DeviceInfoField {
	uint16_t type : 2; // 0x01: WFD R2 Primary Sink
	uint16_t rsvd : 14;
};

struct DeviceInfoField {
	uint16_t type       : 2; // 0b01: as Primary Sink
	uint16_t cs_src     : 1; // 0b0: Coupled Sink Operation support by WFD source
	uint16_t cs_sink    : 1; // 0b1: Coupled Sink Operation support by WFD sink
	uint16_t available  : 2; // 0b01: session available
	uint16_t discovery  : 1; // 0b1: service discovery support
	uint16_t pc         : 1; // 0b0: prefer wifi direct
	uint16_t cp         : 1; // 0b0: Content Protection with HDCP not supported
	uint16_t time_sync  : 1; // 0b0: Time Synchronization using 802.1AS support
	uint16_t audio_no   : 1; // 0b0: support audio render as primary sink
	uint16_t audio_only : 1; // 0b0: not audio only device
	uint16_t tlds_pg    : 1; // 0b0: TDLS persistent group not intended
	uint16_t tlds_pg_re : 1; // 0b0: not re-invocation
	uint16_t rsvd       : 2; // 0b00: reserved
};

struct CoupledSinkStatusField {
	uint8_t status : 2; // 0b00: not coupled/available for coupling
	uint8_t rsvd   : 6;
};

struct ExtendedCapabilityField {
	uint16_t uibc       : 1;
	uint16_t i2c        : 1;
	uint16_t prefer     : 1;
	uint16_t standby    : 1;
	uint16_t tdls       : 1;
	uint16_t tdls_bssid : 1;
	uint16_t rsvd       : 10;
};

class WfdSubElement {
  public:
	uint8_t  id  : 8;  // the subelement type
	uint16_t len : 16; // how many of byte for body

	std::byte * body = nullptr;

  public:
	WfdSubElement(uint id, uint len);
	~WfdSubElement();

	// calc: 1(id) + 2(len) + len(body)
	inline uint16_t nbytes() { return 3 + len; };

	uint32_t to_bytes(std::byte *& buf);

	static WfdSubElement * new_device_info(const IEConfig * conf);
	static WfdSubElement * new_device_info_r2();
	static WfdSubElement * new_associated_bssid(const MAC & mac);
	static WfdSubElement * new_alternative_macaddr(const MAC & mac);
	static WfdSubElement * new_coupled_sink_status(CoupledState state);
	static WfdSubElement * new_ext_caps();
};

class WfdIE {
  private:
	uint8_t                  id;       // 0xdd: IEEE 802.11 vendor specific usage
	uint8_t                  len;      // calc: 4 + sum_len(subs)
	std::array<std::byte, 3> oui;      // 0x506f9a: Wi-Fi Alliance Specific OUI
	uint8_t                  oui_type; // 0x0a: WFD IE version, Wi-Fi Alliance WFD v1.0

	std::vector<WfdSubElement *> subs;

  public:
	WfdIE(const IEConfig * conf = nullptr);
	~WfdIE();

	// byte length: 1(id) + 1(len) + len(misc)
	inline uint16_t nbytes() { return 2 + len; };

	uint32_t to_bytes(std::byte *& buf, bool only_subs = false);
};

#endif
