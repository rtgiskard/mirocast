#define DOCTEST_CONFIG_IMPLEMENTATION_IN_DLL
#include <doctest.h>

#include "wfd_peer.h"

TEST_CASE("wfd_peer") {
	WfdPeerManager mgr;

	WfdPeer peer0 = {
		"peer 0", {0x01, 0x02, 0x03, 0x04, 0x05, 0x06}
    };

	WfdPeer peer1 = {
		"peer 1", {0x01, 0x02, 0x03, 0x04, 0x05, 0x06}
    };

	CHECK(peer0.addr != peer1.addr);

	mgr.add(peer0);
	mgr.add(peer1);

	MAC addr = {0x01, 0x02, 0x03, 0x04, 0x05, 0x06};

	auto p = mgr.get(addr);
	CHECK(p->name == "peer 1");

	mgr.remove(peer0.addr);

	p = mgr.get(addr);
	CHECK(p == nullptr);

	MAC  tmp;
	auto path = "/fi/w1/wpa_supplicant1/Interfaces/2/Peers/010203040506";
	mgr.parse_obj_path(path, tmp);
	CHECK(std::memcmp(tmp, addr, sizeof(MAC)) == true);
}
