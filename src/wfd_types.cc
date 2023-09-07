#include <bit>
#include <cstring>

#include "wfd_types.h"

template <typename T>
void set_and_move_to_be(std::byte *& ptr, const T & value) {
	// bytes order use big-endian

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

bool subelement_to_bytes(WfdSubElement * el, std::byte *& bytes) {
	// pass nullptr to malloc new bytes

	if (!bytes) {
		bytes = new std::byte[get_bytes_length_subel(el)];
		if (!bytes)
			return false;
	}

	auto ptr = bytes;
	set_and_move_to_be<uint8_t>(ptr, el->id);
	set_and_move_to_be<uint16_t>(ptr, el->len);
	std::memcpy(ptr, el->body, el->len);

	return true;
}

bool info_element_to_bytes(WfdIE * ie, std::byte *& bytes) {
	// pass nullptr to malloc new bytes

	if (!bytes) {
		bytes = new std::byte[get_bytes_length_ie(ie)];
		if (!bytes)
			return false;
	}

	auto ptr = bytes;
	set_and_move_to_be<uint8_t>(ptr, ie->id);
	set_and_move_to_be<uint8_t>(ptr, ie->len);

	// NOTE: this is little endian, oui_type byte should be after
	// oui bytes, so move oui_type to the higher part of uin32_t:
	// . 0x78 << 24 | 0x123456 == 0x78123456 -> 56 34 12 78 (o)
	// . 0x123456 << 8 | 0x78 == 0x12345678 -> 78 56 34 12 (x)
	// now that there is conversion, just treat it as big-endian
	set_and_move_to_be<uint32_t>(ptr, (ie->oui << 8) | ie->oui_type);

	for (auto el : ie->subs) {
		// write in place to ptr
		if (!subelement_to_bytes(el, ptr))
			return false;

		// move cursor
		ptr += get_bytes_length_subel(el);
	}

	return true;
}

WfdSubElement * gen_el_device_info(const P2PDevConfig * conf) {

	auto el = new WfdSubElement;
	if (!el)
		return nullptr;

	el->id   = 0x00;   // WFD Device Information
	el->len  = 0x0006; // device info + port + throughput
	el->body = new std::byte[el->len];

	// check for malloc
	if (el->len > 0 && !el->body) {
		free_subelement(el);
		return nullptr;
	}

	auto info = ElDeviceInfoField{
		.type          = 0b01, // primary sink
		.cs_sink       = 0b1,  // support coupled operation as wfd sink
		.session_avail = 0b01, // session available
		.discovery     = 0b1,  // support discovery
	};

	std::byte * ptr = el->body;
	set_and_move_to_be(ptr, info);                       // fill the device info field
	set_and_move_to_be<uint16_t>(ptr, conf->port);       // tcp port to listen for rtsp
	set_and_move_to_be<uint16_t>(ptr, conf->throughput); // throughput: 1000 Mbps

	return el;
}

WfdSubElement * gen_el_device_info_r2() {

	auto el = new WfdSubElement;
	if (!el)
		return nullptr;

	el->id   = 11;     // WFD R2 Device Information
	el->len  = 0x0002; // WFD R2 Device info field
	el->body = new std::byte[el->len];

	// check for malloc
	if (el->len > 0 && !el->body) {
		free_subelement(el);
		return nullptr;
	}

	auto info = ElR2DeviceInfoField{
		.type = 0b01, // R2 primary sink
	};

	std::byte * ptr = el->body;
	set_and_move_to_be(ptr, info); // fill the device info field

	return el;
}

WfdIE * gen_wfd_info_element(const P2PDevConfig * conf) {
	auto ie = new WfdIE;
	if (!ie)
		return nullptr;

	ie->id       = 0xdd;     // IEEE 802.11 vendor specific usage
	ie->len      = 4;        // calc: 4 + sum_len(subs)
	ie->oui      = 0x506f9a; // Wi-Fi Alliance Specific OUI
	ie->oui_type = 0x0a;     // WFD IE version, WFD v1.0

	ie->subs.push_back(gen_el_device_info(conf));
	ie->subs.push_back(gen_el_device_info_r2());

	for (auto el : ie->subs)
		ie->len += get_bytes_length_subel(el);

	return ie;
}
