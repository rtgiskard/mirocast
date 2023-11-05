#ifndef INCLUDE_WFD_VEA_H
#define INCLUDE_WFD_VEA_H

#include <stdint.h>
#include <vector>

#include "wfd_ie.h"

class WPSVendorExtention {
  public:
	uint16_t wscvea;
	uint16_t len;
	uint32_t oui : 24;

	std::vector<WfdSubElement *> subs;

  public:
	WPSVendorExtention(const IEConfig * conf = nullptr);
	~WPSVendorExtention();

	// byte length: 2(wscvea) + 2(len) + len(misc)
	inline uint16_t nbytes() { return 4 + len; };

	uint32_t to_bytes(std::byte *& buf, bool only_subs = false);
};

#endif
