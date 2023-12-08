#include <cstring>
#include <cassert>
#include <algorithm>

#include "utils.h"
#include "wfd_ve.h"

P2PAttr::P2PAttr(uint id, uint len) : id(id), len(len) {
	if (len > 0) {
		body = new std::byte[len];
		assert(body);

		// reset for std::byte
		memset(body, 0, len);
	}
}

P2PAttr::~P2PAttr() {
	if (body)
		delete[] body;
}

uint32_t P2PAttr::to_bytes(std::byte *& buf) {
	// pass nullptr to malloc new bytes

	uint32_t size = nbytes();
	assert(size > 0);

	if (!buf) {
		buf = new std::byte[size];
		if (!buf)
			return 0;
	}

	auto ptr = buf;
	buf_write_BE<uint16_t>(ptr, id);
	buf_write_BE<uint16_t>(ptr, len);
	if (body)
		std::memcpy(ptr, body, len);

	return size;
}

P2PAttr * P2PAttr::new_capability() {
	auto el = new P2PAttr(0x2001, 0x0001);
	assert(el);

	auto info = CapabilityInfo{
		.mice = 0b1,   // mice support
		.enc  = 0b0,   // must be 1 for pin = 1
		.ver  = 0b001, // protocol version
		.pin  = 0b0,   // pin support
	};

	auto ptr = el->body;
	buf_write_BE(ptr, info);

	return el;
}

P2PAttr * P2PAttr::new_hostname(SView hostname) {
	auto el = new P2PAttr(0x2002, hostname.size());
	std::memcpy(el->body, hostname.data(), hostname.size());
	return el;
}

P2PAttr * P2PAttr::new_bssid(const MAC & mac) {
	auto el = new P2PAttr(0x2003, 0x0006);
	std::memcpy(el->body, mac.cbegin(), sizeof(MAC));
	return el;
}

P2PAttr * P2PAttr::new_conn_preference() {
	auto el     = new P2PAttr(0x2004, 0x0004);
	el->body[0] = std::byte(0x12);
	return el;
}

P2PAttr * P2PAttr::new_ip_addr(SView addr) {
	auto el = new P2PAttr(0x2005, addr.size());
	std::memcpy(el->body, addr.data(), addr.size());
	return el;
}

/* MS-MICE: Vendor Extension Attribute */

VendorExtention::VendorExtention(const P2PSettings * conf, SView hostname) {

	wscvea = make_bytes(0x10, 0x49);       // it's a WSC vendor extension
	oui    = make_bytes(0x00, 0x01, 0x37); // Wi-Fi Protected Setup (WPS) OUI
	len    = 3;                            // calc: 3(oui) + sum_len(subs)

	if (conf) {
		subs.push_back(P2PAttr::new_capability());
		subs.push_back(P2PAttr::new_conn_preference());

		if (hostname.size() > 0)
			subs.push_back(P2PAttr::new_hostname(hostname));

		// no more than 1 according to MS-MICE SPEC: 2.2.8.3
		if (conf->bssids.size() > 0)
			subs.push_back(P2PAttr::new_bssid(conf->bssids.front()));

		for (auto addr : conf->addrs)
			subs.push_back(P2PAttr::new_ip_addr(addr));

		// sort the sub elem by id, not neccessary, it's auto sorted on server side
		std::ranges::sort(subs, [](P2PAttr * a, P2PAttr * b) { return (a->id) <= (b->id); });

		for (auto el : subs)
			len += el->nbytes();
	}
}

VendorExtention::~VendorExtention() {
	for (auto el : subs)
		delete el;
}

uint32_t VendorExtention::to_bytes(std::byte *& buf, bool only_subs) {
	// pass nullptr to malloc new bytes

	uint32_t size = only_subs ? (len - 3) : nbytes();
	assert(size > 0);

	if (!buf) {
		buf = new std::byte[size];
		if (!buf)
			return 0;
	}

	auto ptr = buf;

	if (!only_subs) {
		memcpy(ptr, wscvea.cbegin(), wscvea.size());
		ptr += wscvea.size();

		buf_write_BE<uint16_t>(ptr, len);

		memcpy(ptr, oui.cbegin(), oui.size());
		ptr += oui.size();
	}

	for (auto el : subs) {
		// write in place to ptr
		if (!el->to_bytes(ptr)) {
			delete[] buf;
			buf = nullptr;
			return 0;
		}

		// move cursor
		ptr += el->nbytes();
	}

	return size;
}
