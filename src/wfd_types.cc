#include <bit>
#include <cstring>
#include <cassert>
#include <algorithm>

#include "wfd_types.h"

template <typename T>
static void buf_write_BE(std::byte *& ptr, const T & value) {
	// bytes order use big-endian
	assert(ptr);

	if constexpr (std::endian::native == std::endian::big) {
		// native big endian, just copy
		*(T *)ptr  = value;
		ptr       += sizeof(T);

	} else if constexpr (std::endian::native == std::endian::little) {
		// le -> be, reverse byte by byte
		for (int i = sizeof(T); i--;)
			*ptr++ = ((std::byte *)&value)[i];

	} else
		// TODO: mixed endian, unhandled
		return;
}

WfdSubElement::WfdSubElement(uint id, uint len) : id(id), len(len) {
	if (len > 0)
		body = new std::byte[len];
}

WfdSubElement::~WfdSubElement() {
	if (body)
		delete[] body;
}

uint32_t WfdSubElement::to_bytes(std::byte *& buf) {
	// pass nullptr to malloc new bytes

	uint32_t size = nbytes();
	assert(size > 0);

	if (!buf) {
		buf = new std::byte[size];
		if (!buf)
			return 0;
	}

	auto ptr = buf;
	buf_write_BE<uint8_t>(ptr, id);
	buf_write_BE<uint16_t>(ptr, len);
	if (body)
		std::memcpy(ptr, body, len);

	return size;
}

WfdSubElement * WfdSubElement::new_device_info(const IEConfig * conf) {

	auto el = new WfdSubElement(0x00, 0x0006);
	assert(el);

	auto info = DeviceInfoField{
		.type      = 0b01, // primary sink
		.cs_sink   = 0b1,  // coupled sink support
		.available = 0b01, // session available
		.discovery = 0b1,  // support discovery
	};

	std::byte * ptr = el->body;
	buf_write_BE(ptr, info);                       // fill the device info field
	buf_write_BE<uint16_t>(ptr, 0);                // this is sink, not the source
	buf_write_BE<uint16_t>(ptr, conf->throughput); // throughput: 1000 Mbps

	return el;
}

WfdSubElement * WfdSubElement::new_device_info_r2() {

	auto el = new WfdSubElement(0x0b, 0x0002);
	assert(el);

	auto info = R2DeviceInfoField{
		.type = 0b01, // R2 primary sink
	};

	std::byte * ptr = el->body;
	buf_write_BE(ptr, info); // copy R2 device info

	return el;
}

WfdSubElement * WfdSubElement::new_associated_bssid(std::byte * mac) {
	auto el = new WfdSubElement(0x01, 0x0006);
	std::memcpy(el->body, mac, 6);
	return el;
}

WfdSubElement * WfdSubElement::new_alternative_macaddr(std::byte * mac) {
	auto el = new WfdSubElement(0x0a, 0x0006);
	std::memcpy(el->body, mac, 6);
	return el;
}

WfdSubElement * WfdSubElement::new_coupled_sink_status(CoupledState state) {

	auto el = new WfdSubElement(0x06, 0x0007);
	assert(el);

	auto info = CoupledSinkStatusField{
		.status = (uint8_t)state,
	};

	std::byte * ptr = el->body;
	buf_write_BE(ptr, info); // copy coupled sink status
	std::memset(ptr, 0, 6);  // empty mac addr: available for coupling

	return el;
}

WfdSubElement * WfdSubElement::new_ext_caps() {

	auto el = new WfdSubElement(0x07, 0x0002);
	assert(el);

	auto info = ExtendedCapabilityField{
		.uibc    = 0b1, // +uibc
		.standby = 0b1, // +standby
	};

	std::byte * ptr = el->body;
	buf_write_BE(ptr, info); // fill the device info field

	return el;
}

/* WFD Information Element */

WfdIE::WfdIE(const IEConfig * conf) {

	id       = 0xdd;     // IEEE 802.11 vendor specific usage
	len      = 4;        // calc: 4 + sum_len(subs)
	oui      = 0x506f9a; // Wi-Fi Alliance Specific OUI
	oui_type = 0x0a;     // WFD IE version, WFD v1.0

	if (conf) {
		subs.push_back(WfdSubElement::new_device_info(conf));
		subs.push_back(WfdSubElement::new_device_info_r2());
		subs.push_back(WfdSubElement::new_coupled_sink_status(conf->cp_state));
		subs.push_back(WfdSubElement::new_ext_caps());

		// TDLS related, not ready at the time
		for (auto mac : conf->bssids)
			subs.push_back(WfdSubElement::new_associated_bssid(mac));
		for (auto mac : conf->macaddrs)
			subs.push_back(WfdSubElement::new_alternative_macaddr(mac));

		// sort the sub elem by id, not neccessary, it's auto sorted on server side
		std::ranges::sort(
			subs, [](WfdSubElement * a, WfdSubElement * b) { return (a->id) <= (b->id); });

		for (auto el : subs)
			len += el->nbytes();
	}
}

WfdIE::~WfdIE() {
	for (auto el : subs)
		delete el;
}

uint32_t WfdIE::to_bytes(std::byte *& buf, bool only_subs) {
	// pass nullptr to malloc new bytes

	uint32_t size = only_subs ? (len - 4) : nbytes();
	assert(size > 0);

	if (!buf) {
		buf = new std::byte[size];
		if (!buf)
			return 0;
	}

	auto ptr = buf;

	if (!only_subs) {
		buf_write_BE<uint8_t>(ptr, id);
		buf_write_BE<uint8_t>(ptr, len);

		// NOTE: for little endian, oui_type byte should be after oui bytes,
		// so move oui_type to the higher part of uin32_t:
		// . 0x78 << 24 | 0x123456 == 0x78123456 -> 56 34 12 78 (o)
		// . 0x123456 << 8 | 0x78 == 0x12345678 -> 78 56 34 12 (x)
		// now that there is conversion, just treat it as big-endian
		buf_write_BE<uint32_t>(ptr, (oui << 8) | oui_type);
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
