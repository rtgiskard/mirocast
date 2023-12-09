#include <cstring>
#include <sstream>
#include <iomanip>

#include "wfd_peer.h"

WfdPeerManager::WfdPeerManager() {}

WfdPeerManager::~WfdPeerManager() {
	reset();
}

void WfdPeerManager::reset() {
	pool.clear();
}

void WfdPeerManager::add(WfdPeer & peer) {
	auto key  = key_from_mac(peer.addr);
	pool[key] = peer;
}

void WfdPeerManager::remove(const MAC & addr) {
	auto key = key_from_mac(addr);
	if (pool.contains(key))
		pool.erase(key);
}

void WfdPeerManager::remove(WfdPeer & peer) {
	auto key = key_from_mac(peer.addr);
	if (pool.contains(key))
		pool.erase(key);
}

WfdPeer * WfdPeerManager::get(const MAC & addr) {
	auto key = key_from_mac(addr);
	if (pool.contains(key))
		return &pool[key];
	else
		return nullptr;
}

size_t WfdPeerManager::key_from_mac(const MAC & addr) {
	size_t v = 0;

	for (uint i = 0; i < sizeof(MAC); i++)
		v = (v << 8) | (size_t)addr[i];

	return v;
}

void WfdPeerManager::clear_mac(MAC & addr) {
	memset(addr.begin(), 0, sizeof(MAC));
}

bool WfdPeerManager::is_mac_null(MAC & addr) {
	for (const auto byte : addr) {
		if (byte != std::byte(0x00))
			return false;
	}

	return true;
}

std::string WfdPeerManager::hex_of_mac(const MAC & addr, bool colon) {
	std::ostringstream oss;

	if (colon) {
		for (uint i = 0; i < sizeof(MAC); i++) {
			oss << std::setfill('0') << std::setw(2) << std::hex << (size_t)addr[i];

			if ((i + 1) < sizeof(MAC))
				oss << ':';
		}

	} else {
		oss << std::setfill('0') << std::setw(sizeof(MAC) * 2) << std::hex
			<< key_from_mac(addr);
	}
	return oss.str();
}

bool WfdPeerManager::mac_from_hex(SView hex, MAC & addr) {
	if (hex.size() != sizeof(MAC) * 2)
		return false;

	// TODO: handle hex with colons
	size_t             v = 0;
	std::istringstream iss(hex.data());
	iss >> std::hex >> v;

	// string is wrote from left to right
	for (uint i = sizeof(MAC); i > 0;) {
		addr[--i] = std::byte(v & 0xff);

		v >>= 8;
	}

	return true;
}

bool WfdPeerManager::parse_obj_path(SView path, MAC & addr) {
	constexpr auto mac_size = sizeof(MAC) * 2;
	const auto     size     = path.size();
	if (size > mac_size && path[size - mac_size - 1] == '/') {
		return mac_from_hex(path.substr(size - mac_size), addr);
	} else // invalid path
		return false;
}
