#ifndef INCLUDE_WFD_VEA_H
#define INCLUDE_WFD_VEA_H

#include <stdint.h>
#include <vector>

#include "types.h"
#include "wfd_ie.h"

struct CapabilityInfo {
	uint8_t rsvd : 2; // reserved
	uint8_t pin  : 1; // pin support
	uint8_t ver  : 3; // version
	uint8_t enc  : 1; // stream encryption
	uint8_t mice : 1; // mice support
};

class P2PAttr {
  public:
	uint16_t id;
	uint16_t len;

	std::byte * body = nullptr;

  public:
	P2PAttr(uint id, uint len);
	~P2PAttr();

	// calc: 2(id) + 2(len) + len(body)
	inline uint16_t nbytes() { return 4 + len; };

	uint32_t to_bytes(std::byte *& buf);

	static P2PAttr * new_capability(const IEConfig * conf);
	static P2PAttr * new_hostname(SView hostname);
	static P2PAttr * new_bssid(const MAC & mac);
	static P2PAttr * new_conn_preference();
	static P2PAttr * new_ip_addr(SView addr);
};

class WPSVendorExtention {
  public:
	std::array<std::byte, 2> wscvea;
	uint16_t                 len;
	std::array<std::byte, 3> oui;

	std::vector<P2PAttr *> subs;

  public:
	WPSVendorExtention(const IEConfig * conf = nullptr);
	~WPSVendorExtention();

	// byte length: 2(wscvea) + 2(len) + len(misc)
	inline uint16_t nbytes() { return 4 + len; };

	uint32_t to_bytes(std::byte *& buf, bool only_subs = false);
};

#endif
