#include <cstring>

#include "wfd_types.h"

inline uint16_t get_bytes_length_subel(WfdSubElement * el) {
	// calc: 1(id) + 2(len) + len(body)
	return 3 + el->len;
}

inline uint16_t get_bytes_length_ie(WfdIE * ie) {
	// calc: 1(id) + 1(len) + len(misc)
	return 2 + ie->len;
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
	set_and_move<uint8_t>(ptr, el->id);
	set_and_move<uint16_t>(ptr, el->len);
	std::memcpy(ptr, &el->body, el->len);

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
	set_and_move<uint8_t>(ptr, ie->id);
	set_and_move<uint8_t>(ptr, ie->len);
	set_and_move<uint32_t>(ptr, ie->oui_type << 24 | ie->oui);

	for (auto el : ie->subs) {
		if (!subelement_to_bytes(el, ptr))
			return false;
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
	std::memcpy(ptr, &info, sizeof(info));         // fill the device info field
	ptr += sizeof(info);                           // move to next field
	set_and_move<uint16_t>(ptr, conf->port);       // tcp port to listen for rtsp
	set_and_move<uint16_t>(ptr, conf->throughput); // throughput: 1000 Mbps

	return el;
}

WfdIE * gen_wfd_info_element(const P2PDevConfig * conf) {
	auto ie = new WfdIE;
	if (!ie)
		return nullptr;

	ie->id       = 0xdd;     // IEEE 802.11 vendor specific usage
	ie->oui      = 0x506f9a; // Wi-Fi Alliance Specific OUI
	ie->oui_type = 0x0a;     // WFD IE version, WFD v1.0

	auto el_devinfo = gen_el_device_info(conf);
	ie->subs.push_back(el_devinfo);

	return ie;
}
