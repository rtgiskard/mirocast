#define DOCTEST_CONFIG_IMPLEMENTATION_IN_DLL
#include <doctest.h>
#include <cstring>

#include "utils.h"
#include "wfd_peer.h"

#define MAC_SAMPLE make_bytes(0x01, 0x02, 0x03, 0x04, 0x05, 0x06)

TEST_CASE("wfd_peer") {
	WfdPeerManager mgr;

	MAC     addr  = MAC_SAMPLE;
	WfdPeer peer0 = {"peer 0", MAC_SAMPLE};
	WfdPeer peer1 = {"peer 1", MAC_SAMPLE};

	// mac addr with different address
	CHECK(peer0.addr.begin() != peer1.addr.begin());

	mgr.add(peer0);
	mgr.add(peer1);

	// peer0 override by peer1 for same mac addr
	auto p = mgr.get(addr);
	CHECK(p->name == "peer 1");

	// remove by peer0 mac, which removes peer1
	mgr.remove(peer0);

	// access by a different mac value
	p = mgr.get(addr);
	CHECK(p == nullptr);

	MAC  tmp;
	auto path = "/fi/w1/wpa_supplicant1/Interfaces/2/Peers/010203040506";
	mgr.parse_obj_path(path, tmp);

	// check parsed value by memcmp
	CHECK(std::memcmp(tmp.begin(), addr.begin(), sizeof(MAC)) == 0);
	// check parsed value by key from mac
	CHECK(mgr.key_from_mac(tmp) == mgr.key_from_mac(addr));
	// check hex from converted mac
	CHECK(mgr.hex_of_mac(tmp) == mgr.hex_of_mac(addr));
}
