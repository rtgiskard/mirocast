#include <cstring>

#include "wfd_types.h"

std::byte * get_bytes_device_info(int & length, uint16_t port) {
	auto info = SubElDeviceInfoField{
		.type          = 0b01, // primary sink
		.cs_sink       = 0b1,  // support coupled operation as wfd sink
		.session_avail = 0b01, // session available
		.discovery     = 0b1,  // support discovery
	};

	length     = 1 + 2 + sizeof(info) + 2 + 2;
	auto bytes = new std::byte[length];

	std::byte * ptr = bytes;
	set_and_move<uint8_t>(ptr, 0x00);      // device info subelement id
	set_and_move<uint16_t>(ptr, 0x0006);   // length: 0x0006
	std::memcpy(ptr, &info, sizeof(info)); // fill the device info field
	ptr += sizeof(info);                   // move to next field
	set_and_move<uint16_t>(ptr, port);     // tcp port to listen for rtsp
	set_and_move<uint16_t>(ptr, 1000);     // throughput: 1000 Mbps

	return bytes;
}

std::byte * bytes_from_WfdIE(int & length, WfdIE & ie) {
	// TODO: bytes from WfdIE
	return nullptr;
}
