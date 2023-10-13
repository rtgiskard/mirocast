#include <bit>
#include <cstring>
#include <cassert>
#include <algorithm>

#include "wfd_types.h"

template <typename T>
void set_and_move_to_be(std::byte *& ptr, const T & value) {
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

void free_subelement(WfdSubElement * el) {
	if (!el)
		return;

	if (el->body)
		delete[] el->body;

	delete el;
}

void free_info_element(WfdIE * ie) {
	if (!ie)
		return;

	for (auto el : ie->subs)
		free_subelement(el);

	delete ie;
}

uint32_t subelement_to_bytes(WfdSubElement * el, std::byte *& bytes) {
	// pass nullptr to malloc new bytes

	uint32_t size = get_bytes_length_subel(el);
	assert(size > 0);

	if (!bytes) {
		bytes = new std::byte[size];
		if (!bytes)
			return 0;
	}

	auto ptr = bytes;
	set_and_move_to_be<uint8_t>(ptr, el->id);
	set_and_move_to_be<uint16_t>(ptr, el->len);
	std::memcpy(ptr, el->body, el->len);

	return size;
}

uint32_t info_element_to_bytes(WfdIE * ie, std::byte *& bytes, bool only_subs) {
	// pass nullptr to malloc new bytes

	uint32_t size = only_subs ? (ie->len - 4) : get_bytes_length_ie(ie);
	assert(size > 0);

	if (!bytes) {
		bytes = new std::byte[size];
		if (!bytes)
			return 0;
	}

	auto ptr = bytes;

	if (!only_subs) {
		set_and_move_to_be<uint8_t>(ptr, ie->id);
		set_and_move_to_be<uint8_t>(ptr, ie->len);

		// NOTE: for little endian, oui_type byte should be after oui bytes,
		// so move oui_type to the higher part of uin32_t:
		// . 0x78 << 24 | 0x123456 == 0x78123456 -> 56 34 12 78 (o)
		// . 0x123456 << 8 | 0x78 == 0x12345678 -> 78 56 34 12 (x)
		// now that there is conversion, just treat it as big-endian
		set_and_move_to_be<uint32_t>(ptr, (ie->oui << 8) | ie->oui_type);
	}

	for (auto el : ie->subs) {
		// write in place to ptr
		if (!subelement_to_bytes(el, ptr))
			return false;

		// move cursor
		ptr += get_bytes_length_subel(el);
	}

	return size;
}

static WfdSubElement * gen_subelement_base(uint id, uint len) {

	auto el = new WfdSubElement;
	if (!el)
		return nullptr;

	el->id   = id;
	el->len  = len;
	el->body = len > 0 ? new std::byte[len] : nullptr;

	// check for malloc
	if (el->len > 0 && !el->body) {
		free_subelement(el);
		return nullptr;
	}

	return el;
}

WfdSubElement * gen_el_device_info(const P2PDevConfig * conf) {

	auto el = gen_subelement_base(0x00, 0x0006);
	assert(el);

	auto info = DeviceInfoField{
		.type      = 0b01, // primary sink
		.cs_sink   = 0b1,  // coupled sink support
		.available = 0b01, // session available
		.discovery = 0b1,  // support discovery
	};

	std::byte * ptr = el->body;
	set_and_move_to_be(ptr, info);                       // fill the device info field
	set_and_move_to_be<uint16_t>(ptr, conf->port);       // tcp port to listen for rtsp
	set_and_move_to_be<uint16_t>(ptr, conf->throughput); // throughput: 1000 Mbps

	return el;
}

WfdSubElement * gen_el_device_info_r2() {

	auto el = gen_subelement_base(0x0b, 0x0002);
	assert(el);

	auto info = R2DeviceInfoField{
		.type = 0b01, // R2 primary sink
	};

	std::byte * ptr = el->body;
	set_and_move_to_be(ptr, info); // copy R2 device info

	return el;
}

static WfdSubElement * gen_el_mac_only_with_id(uint id, std::byte * mac) {
	auto el = gen_subelement_base(id, 0x0006);
	assert(el);

	// fill the mac data
	std::memcpy(el->body, mac, 6);

	return el;
}

WfdSubElement * gen_el_associated_bssid(std::byte * mac) {
	return gen_el_mac_only_with_id(0x01, mac);
}

WfdSubElement * gen_el_alternative_macaddr(std::byte * mac) {
	return gen_el_mac_only_with_id(0x0a, mac);
}

WfdSubElement * gen_el_coupled_sink_status(CoupledStatus state) {

	auto el = gen_subelement_base(0x06, 0x0007);
	assert(el);

	auto info = CoupledSinkStatusField{
		.status = (uint8_t)state,
	};

	std::byte * ptr = el->body;
	set_and_move_to_be(ptr, info); // copy coupled sink status
	std::memset(ptr, 0, 6);        // empty mac addr: available for coupling

	return el;
}

WfdSubElement * gen_el_ext_caps() {

	auto el = gen_subelement_base(0x07, 0x0002);
	assert(el);

	auto info = ExtendedCapabilityField{
		.uibc    = 0b1, // +uibc
		.prefer  = 0b1, // +prefer
		.standby = 0b1, // +standby
	};

	std::byte * ptr = el->body;
	set_and_move_to_be(ptr, info); // fill the device info field

	return el;
}

WfdIE * gen_wfd_info_element(const P2PDevConfig * conf) {

	auto ie = new WfdIE;
	assert(ie);

	ie->id       = 0xdd;     // IEEE 802.11 vendor specific usage
	ie->len      = 4;        // calc: 4 + sum_len(subs)
	ie->oui      = 0x506f9a; // Wi-Fi Alliance Specific OUI
	ie->oui_type = 0x0a;     // WFD IE version, WFD v1.0

	ie->subs.push_back(gen_el_device_info(conf));
	ie->subs.push_back(gen_el_device_info_r2());
	ie->subs.push_back(gen_el_coupled_sink_status(conf->cp_state));
	ie->subs.push_back(gen_el_ext_caps());

	// sort the sub elem by id, not neccessary, it's auto sorted on server side
	std::ranges::sort(
		ie->subs, [](WfdSubElement * a, WfdSubElement * b) { return (a->id) <= (b->id); });

	for (auto mac : conf->bssids)
		ie->subs.push_back(gen_el_associated_bssid(mac));
	for (auto mac : conf->macaddrs)
		ie->subs.push_back(gen_el_alternative_macaddr(mac));

	for (auto el : ie->subs)
		ie->len += get_bytes_length_subel(el);

	return ie;
}
