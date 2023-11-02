#ifndef INCLUDE_WFD_PEERS_H
#define INCLUDE_WFD_PEERS_H

#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_map>

#include "types.h"

using MAC = uint8_t[6];

struct WfdPeer {
	std::string name; // DeviceName
	MAC         addr; // DeviceAddress
};

struct MACHash {
	std::size_t operator()(const MAC & addr) const noexcept {
		size_t h = 0;
		std::memcpy(&h, addr, sizeof(MAC));
		return h;
	}
};

struct MACEqual {
	bool operator()(const MAC & lhs, const MAC & rhs) const {
		return std::memcmp(lhs, rhs, sizeof(MAC));
	}
};

class WfdPeerManager {
  private:
	std::unordered_map<MAC, WfdPeer, MACHash, MACEqual> pool;

  public:
	WfdPeerManager();
	~WfdPeerManager();

	void reset();
	void add(WfdPeer & peer);

	void remove(MAC & addr);
	void remove(WfdPeer & peer);

	WfdPeer * get(MAC & addr);

	bool parse_obj_path(SView path, MAC & addr);
};

#endif
