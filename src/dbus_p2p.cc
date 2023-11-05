#include "utils.h"
#include "dbus.h"

// reference:
//	[Wi-Fi Direct® Specification]::(Figure A1—P2P State Machine)

static void on_device_found(GVariant * parameters, DbusUtils * dbus) {
	// data: (objectpath '/fi/w1/wpa_supplicant1/Interfaces/2/Peers/7ab462cbc250',)'
	auto logger = spdlog::default_logger()->clone("wpas");
	auto mgr    = dbus->peer_mgr;

	char * path = nullptr;
	g_variant_get(parameters, "(&o)", &path);

	WfdPeer peer = {.name = "<>"};
	mgr.parse_obj_path(path, peer.addr);

	// get peer name from dbus
	auto proxy = dbus->wpas_get_proxy_by_id(WPAS_PROXY_PEER, path);
	auto vprop = dbus->proxy_get_property(proxy, "DeviceName");
	if (!vprop) {
		logger->warn("peer found: failed to access peer via dbus");
		return;
	}
	peer.name = m_gv_get_string(vprop);
	m_gv_free(vprop);

	// add peer and log
	mgr.add(peer);
	logger->debug("peer found: ({}, {})", peer.name, mgr.hex_of_mac(peer.addr));
}

static void on_device_lost(GVariant * parameters, DbusUtils * dbus) {
	// data: (objectpath '/fi/w1/wpa_supplicant1/Interfaces/2/Peers/7ab462cbc250',)
	auto logger = spdlog::default_logger()->clone("wpas");
	auto mgr    = dbus->peer_mgr;

	char * path = nullptr;
	g_variant_get(parameters, "(&o)", &path);

	MAC addr;
	mgr.parse_obj_path(path, addr);
	auto peer = mgr.get(addr);

	// case that peer not add to the pool, peer already found before the server
	if (peer) {
		logger->debug("peer lost: ({}, {})", peer->name, mgr.hex_of_mac(addr));
		mgr.remove(addr);
	} else {
		logger->debug("peer lost: (<unknown>, {})", mgr.hex_of_mac(addr));
	}
}

static void on_group_started(GVariant * parameters, DbusUtils * dbus) {
	// data: ({
	// 	'interface_object': <objectpath '/fi/w1/wpa_supplicant1/Interfaces/4'>,
	// 	'role': <'GO'>,
	// 	'persistent': <false>,
	// 	'group_object': <objectpath '/fi/w1/wpa_supplicant1/Interfaces/4/Groups/wi'>
	// },)
	auto logger = spdlog::default_logger()->clone("wpas");

	GVariant * v = nullptr;
	g_variant_get(parameters, "(@a{sv})", &v);

	const char * base_opath = nullptr;
	g_variant_lookup(v, "interface_object", "&o", &base_opath);

	const char * group_opath = nullptr;
	g_variant_lookup(v, "group_object", "&o", &group_opath);

	logger->debug("group started: {}", group_opath);
	dbus->group_path = group_opath;

	// TODO: group interface may not be present
	// auto ifname_base  = dbus->wpas_get_ifname(base_opath);
	// auto ifname_group = dbus->wpas_get_ifname(group_opath);

	// dbus->run_dhcp_on_interface(ifname_group);
	dbus->wpas_p2p_set_WPSVendorExtensions();

	g_variant_unref(v);
}

static void on_group_finished(GVariant * parameters, DbusUtils * dbus) {
	auto logger = spdlog::default_logger()->clone("wpas");
	logger->debug("GO finished");
}

static void on_req_display_pin(GVariant * parameters, DbusUtils * dbus) {
	// case: ProvisionDiscoveryRequestDisplayPin
	// data: (
	//	objectpath '/fi/w1/wpa_supplicant1/Interfaces/0/Peers/7ab462cbc250',
	//	'78267374')
	auto logger = spdlog::default_logger()->clone("wpas");
	auto mgr    = dbus->peer_mgr;

	gchar * path = nullptr;
	gchar * pin  = nullptr;

	g_variant_get_child(parameters, 0, "&o", &path);
	g_variant_get_child(parameters, 1, "&s", &pin);

	MAC addr;
	mgr.parse_obj_path(path, addr);
	auto peer_mac = mgr.hex_of_mac(addr);

	logger->debug("req display pin: {}, from peer: {}", pin, peer_mac);
	dbus->wpas_notify_pin(pin);
}

static void on_go_neg_request(GVariant * parameters, DbusUtils * dbus) {
	// data: (
	// 	objectpath '/fi/w1/wpa_supplicant1/Interfaces/2/Peers/7ab462cbc250',
	// 	uint16 1, byte 0x00
	// )
	auto logger = spdlog::default_logger()->clone("wpas");
	auto mgr    = dbus->peer_mgr;

	gchar * path      = nullptr;
	guint16 go_intent = 0;
	guint8  byte      = 0;

	g_variant_get_child(parameters, 0, "&o", &path);
	g_variant_get_child(parameters, 1, "q", &go_intent);
	g_variant_get_child(parameters, 2, "y", &byte);

	MAC addr;
	mgr.parse_obj_path(path, addr);
	auto peer_mac = mgr.hex_of_mac(addr);

	logger->debug("go neg req: {}, {}, {:#x}", peer_mac, go_intent, byte);
	dbus->wpas_notify_connected(peer_mac);

	if (dbus->group_path == "")
		dbus->wpas_p2p_setup_GO();
}

static void on_invitation(GVariant * parameters, DbusUtils * dbus) {
	// case: p2p device connect
	// data: ({
	// 	'sa': <[byte 0x7a, 0xb4, 0x62, 0xcb, 0xc2, 0x50]>,
	// 	'go_dev_addr': <[byte 0x7a, 0xb4, 0x62, 0xcb, 0xc2, 0x50]>,
	// 	'bssid': <[byte 0x7a, 0xb4, 0x62, 0xcb, 0xc2, 0x50]>,
	// 	'op_freq': <2437>
	// },)
	auto logger = spdlog::default_logger()->clone("wpas");

	GVariant * v = nullptr;
	g_variant_get(parameters, "(@a{sv})", &v);

	GVariant * v_ay = nullptr;

	std::vector<SView> keys = {"sa", "go_dev_addr", "bssid"};
	for (auto key : keys) {
		if (g_variant_lookup(v, key.data(), "@ay", &v_ay))
			break;
	}

	if (!v_ay) {
		logger->warn("on invitation: can't extract info");
		return;
	}

	size_t n;
	auto   p = (guint8 *)g_variant_get_fixed_array(v_ay, &n, 1);

	MAC mac;
	memcpy(mac, p, sizeof(MAC));
	logger->info("invitation from: {}", dbus->peer_mgr.hex_of_mac(mac));

	g_variant_unref(v);
	g_variant_unref(v_ay);
}

static void on_wps_failed(GVariant * parameters, DbusUtils * dbus) {
	auto logger = spdlog::default_logger()->clone("wpas");
	logger->warn("WPS failed");
}

static void on_wpas_p2p_signal(GDBusProxy * proxy, gchar * sender_name, gchar * signal_name,
                               GVariant * parameters, gpointer user_data) {
	auto dbus   = (DbusUtils *)user_data;
	auto logger = spdlog::default_logger()->clone("wpas");

	g_autofree gchar * parameters_str = g_variant_print(parameters, true);
	logger->trace("** get signal: {}: {}", signal_name, parameters_str);

	// the handler map
	std::unordered_map<SView, std::function<void(GVariant *, DbusUtils *)>> map = {
		{"DeviceFound",						 on_device_found   },
		{"DeviceLost",						  on_device_lost    },
		{"GroupStarted",                        on_group_started  },
		{"GroupFinished",                       on_group_finished },
		{"InvitationReceived",                  on_invitation     },
		{"GONegotiationRequest",                on_go_neg_request },
		{"WpsFailed",						   on_wps_failed     },

		{"ProvisionDiscoveryRequestDisplayPin", on_req_display_pin},
	};

	//{"FindStopped"sv,              on_ignore        },
	//{"GONegotiationSuccess"sv,     on_ignore        },
	//{"GONegotiationFailure"sv,     on_ignore        },
	//{"ServiceDiscoveryRequest"sv,  on_ignore        },
	//{"ServiceDiscoveryResponse"sv, on_ignore        },

	if (map.find(signal_name) != map.end())
		map[signal_name](parameters, dbus);
	else
		logger->trace("** ignored signal: {}", signal_name);
}

void DbusUtils::attach_wpas_p2p_signal() {
	auto proxy = wpas_get_proxy_by_id(WPAS_PROXY_P2P);
	g_signal_connect(proxy, "g-signal", G_CALLBACK(on_wpas_p2p_signal), this);
}
