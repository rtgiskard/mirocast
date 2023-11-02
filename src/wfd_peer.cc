#include <sstream>

#include "wfd_peer.h"

WfdPeerManager::WfdPeerManager() {}

WfdPeerManager::~WfdPeerManager() { reset(); }

void WfdPeerManager::reset() { pool.clear(); }

void WfdPeerManager::add(WfdPeer & peer) {
	// override if exist
	pool[peer.addr] = peer;
}

void WfdPeerManager::remove(MAC & addr) {
	if (pool.contains(addr))
		pool.erase(addr);
}

void WfdPeerManager::remove(WfdPeer & peer) {
	if (pool.contains(peer.addr))
		pool.erase(peer.addr);
}

WfdPeer * WfdPeerManager::get(MAC & addr) {
	if (pool.contains(addr))
		return &pool[addr];
	else
		return nullptr;
}

bool WfdPeerManager::parse_obj_path(SView path, MAC & addr) {
	auto size     = path.size();
	auto mac_size = sizeof(MAC) * 2;
	if (size > mac_size && path[size - mac_size - 1] == '/') {
		auto   mac_str = path.substr(size - mac_size, mac_size);
		size_t v       = 0;

		std::istringstream iss(mac_str.data());
		iss >> std::hex >> v;

		// TODO: assume little endian
		std::memcpy(addr, &v, sizeof(MAC));

		return true;
	} else // invalid path
		return false;
}
