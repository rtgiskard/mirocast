#ifndef INCLUDE_WFD_PEERS_H
#define INCLUDE_WFD_PEERS_H

#include <string>
#include <unordered_map>

#include "types.h"

struct WfdPeer {
	std::string name;   // DeviceName
	MAC         addr;   // DeviceAddress
	MAC         ifaddr; // interface addr
};

class WfdPeerManager {
  private:
	std::unordered_map<size_t, WfdPeer> pool;

  public:
	WfdPeerManager();
	~WfdPeerManager();

	void reset();
	void add(WfdPeer & peer);

	void remove(const MAC & addr);
	void remove(WfdPeer & peer);

	WfdPeer * get(const MAC & addr);

	static void        clear_mac(MAC & addr);
	static bool        is_mac_null(MAC & addr);
	static size_t      key_from_mac(const MAC & addr);
	static std::string hex_of_mac(const MAC & addr, bool colon = false);
	static bool        mac_from_hex(SView hex, MAC & addr);
	static bool        parse_obj_path(SView path, MAC & addr);
};

#endif
