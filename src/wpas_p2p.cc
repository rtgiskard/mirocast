#include <regex>

#include "utils.h"
#include "wpas.h"

// reference:
//	[Wi-Fi Direct® Specification]::(Figure A1—P2P State Machine)

static void on_device_found(GVariant * parameters, WPASupplicant * wpas) {
	// data: (objectpath '/fi/w1/wpa_supplicant1/Interfaces/2/Peers/7ab462cbc250',)'
	auto logger = wpas->logger;
	auto mgr    = wpas->peer_mgr;

	char * path = nullptr;
	g_variant_get(parameters, "(&o)", &path);

	WfdPeer peer = {.name = "<>"};
	mgr.parse_obj_path(path, peer.addr);

	// get peer name from dbus
	auto proxy = wpas->get_proxy_by_id(WPAS_PROXY_PEER, path);
	auto vprop = wpas->dbus->proxy_get_property(proxy, "DeviceName");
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

static void on_device_lost(GVariant * parameters, WPASupplicant * wpas) {
	// data: (objectpath '/fi/w1/wpa_supplicant1/Interfaces/2/Peers/7ab462cbc250',)
	auto logger = wpas->logger;
	auto mgr    = wpas->peer_mgr;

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

static void on_group_started(GVariant * parameters, WPASupplicant * wpas) {
	// data: ({
	// 	'interface_object': <objectpath '/fi/w1/wpa_supplicant1/Interfaces/4'>,
	// 	'role': <'GO'>,
	// 	'persistent': <false>,
	// 	'group_object': <objectpath '/fi/w1/wpa_supplicant1/Interfaces/4/Groups/wi'>
	// },)
	auto logger = wpas->logger;

	GVariant * v = nullptr;
	g_variant_get(parameters, "(@a{sv})", &v);

	const char * base_opath = nullptr;
	g_variant_lookup(v, "interface_object", "&o", &base_opath);

	const char * group_opath = nullptr;
	g_variant_lookup(v, "group_object", "&o", &group_opath);

	const char * role = nullptr;
	g_variant_lookup(v, "role", "&s", &group_opath);

	logger->debug("group started (role: {}): {}", role, group_opath);
	wpas->GO_path           = group_opath;
	wpas->GO_negotiate_lock = false;

	if (strcmp(role, "GO") != 0)
		return;

	// check group ifname from the map
	if (wpas->GO_path_to_name_map.contains(base_opath)) {
		auto ifname_group = wpas->GO_path_to_name_map[base_opath];
		wpas->run_dhcp_on_interface(ifname_group);
	} else
		logger->warn("group ifname not found");

	g_idle_add(
		[](void * data) {
			auto wpas = (WPASupplicant *)data;
			wpas->p2p_set_GO_VendorExtension();

			return G_SOURCE_REMOVE;
		},
		wpas);

	g_variant_unref(v);
}

static void on_group_finished(GVariant * parameters, WPASupplicant * wpas) {
	auto logger = wpas->logger;
	logger->debug("GO finished");
}

static void on_req_display_pin(GVariant * parameters, WPASupplicant * wpas) {
	// case: ProvisionDiscoveryRequestDisplayPin
	// data: (
	//	objectpath '/fi/w1/wpa_supplicant1/Interfaces/0/Peers/7ab462cbc250',
	//	'78267374')
	auto logger = wpas->logger;
	auto mgr    = wpas->peer_mgr;

	gchar * path = nullptr;
	gchar * pin  = nullptr;

	g_variant_get_child(parameters, 0, "&o", &path);
	g_variant_get_child(parameters, 1, "&s", &pin);

	MAC addr;
	mgr.parse_obj_path(path, addr);
	auto peer_mac = mgr.hex_of_mac(addr);

	logger->debug("req display pin: {}, from peer: {}", pin, peer_mac);
	wpas->notify_pin(pin, peer_mac);
}

static void on_go_neg_request(GVariant * parameters, WPASupplicant * wpas) {
	// data: (
	// 	objectpath '/fi/w1/wpa_supplicant1/Interfaces/2/Peers/7ab462cbc250',
	// 	uint16 1, byte 0x00
	// )
	auto logger = wpas->logger;
	auto mgr    = wpas->peer_mgr;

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
	wpas->notify_connected(peer_mac);

	if (wpas->GO_negotiate_lock) {
		logger->warn("GO neg already in process ..");
		return;
	}

	wpas->GO_negotiate_lock = true;

	if (wpas->GO_path == "") {
		wpas->p2p_connect(path); // complete the GO negotiation
	}
}

static void on_go_neg_success(GVariant * parameters, WPASupplicant * wpas) {
	// data: ({
	//	'peer_object': <objectpath '/fi/w1/wpa_supplicant1/Interfaces/0/Peers/7ab462cbc250'>,
	//	'status': <0>, 'passphrase': <'SYFirGyR'>, 'role_go': <'GO'>, 'frequency': <5785>,
	//	'ssid': <[byte 0x44, 0x49, 0x52, 0x45, 0x43, 0x54, 0x2d, 0x6e, 0x78, 0x47, 0x4f,
	// 0x2d]>, 	'peer_device_addr': <[byte 0x7a, 0xb4, 0x62, 0xcb, 0xc2, 0x50]>,
	//	'peer_interface_addr': <[byte 0x7a, 0xb4, 0x62, 0xcb, 0xc2, 0x50]>,
	//	'wps_method': <'Display'>,
	//	'frequency_list': <[5785]>, 'persistent_group': <0>,
	//	'peer_config_timeout': <uint32 20>},)

	// setup GO with the provided info
	// wpas->p2p_setup_GO();
}

static void on_go_neg_failure(GVariant * parameters, WPASupplicant * wpas) {
	wpas->logger->warn("GO negotiation failed");
}

static void on_find_stopped(GVariant * parameters, WPASupplicant * wpas) {
	wpas->logger->debug("find stopped");

	// find will stop on go negotiation success
	// wpas->p2p_find(); // break go nego
}

static void on_invitation(GVariant * parameters, WPASupplicant * wpas) {
	// case: p2p device connect
	// data: ({
	// 	'sa': <[byte 0x7a, 0xb4, 0x62, 0xcb, 0xc2, 0x50]>,
	// 	'go_dev_addr': <[byte 0x7a, 0xb4, 0x62, 0xcb, 0xc2, 0x50]>,
	// 	'bssid': <[byte 0x7a, 0xb4, 0x62, 0xcb, 0xc2, 0x50]>,
	// 	'op_freq': <2437>
	// },)
	auto logger = wpas->logger;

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
	memcpy(mac.begin(), p, sizeof(MAC));
	logger->info("invitation from: {}", wpas->peer_mgr.hex_of_mac(mac));

	g_variant_unref(v);
	g_variant_unref(v_ay);
}

static void on_wps_failed(GVariant * parameters, WPASupplicant * wpas) {
	auto logger = wpas->logger;
	logger->warn("WPS failed");
}

static void on_interface_added(GVariant * parameters, WPASupplicant * wpas) {
	auto logger = wpas->logger;

	gchar *    ifname = nullptr;
	gchar *    path   = nullptr;
	GVariant * props  = nullptr;

	g_variant_get_child(parameters, 0, "&o", &path);
	g_variant_get_child(parameters, 1, "@a{sv}", &props);

	g_variant_lookup(props, "Ifname", "&s", &ifname);
	logger->trace("interface added: {}, {}", ifname, path);

	// TODO: maintain a path-ifname map for p2p device,
	// when a group device created, the interface will be added and removed
	// in a very short time, not found any easy way to get the ifname of the
	// created group, now watch the create event and maintain the path to ifname
	// map for later refernce in wpas_get_obj_path()

	// if get any new device alreay in the map, remove it
	if (wpas->GO_path_to_name_map.contains(path))
		wpas->GO_path_to_name_map.erase(path);

	// check to add only p2p device to the map
	std::regex re(IFNAME_REGEX_P2P.data());
	if (std::regex_match(ifname, re))
		wpas->GO_path_to_name_map[path] = ifname;
}

static void on_interface_removed(GVariant * parameters, WPASupplicant * wpas) {
	// data: (objectpath '/fi/w1/wpa_supplicant1/Interfaces/0/Peers/7ab462cbc250',)
	char * path = nullptr;
	g_variant_get(parameters, "(&o)", &path);

	auto logger = wpas->logger;
	logger->trace("interface removed: {}", path);

	if (wpas->GO_path_to_name_map.contains(path))
		wpas->GO_path_to_name_map.erase(path);
}

static void on_wpas_p2p_signal(GDBusProxy * proxy, gchar * sender_name, gchar * signal_name,
                               GVariant * parameters, gpointer user_data) {
	auto wpas   = (WPASupplicant *)user_data;
	auto logger = wpas->logger;

	g_autofree gchar * parameters_str = g_variant_print(parameters, true);
	logger->trace("** get signal: {}: {}", signal_name, parameters_str);

	// the handler map
	std::unordered_map<SView, std::function<void(GVariant *, WPASupplicant *)>> map = {
		{"DeviceFound",						 on_device_found   },
		{"DeviceLost",						  on_device_lost    },
		{"GroupStarted",                        on_group_started  },
		{"GroupFinished",                       on_group_finished },
		{"InvitationReceived",                  on_invitation     },
		{"GONegotiationRequest",                on_go_neg_request },
		{"GONegotiationSuccess",                on_go_neg_success },
		{"GONegotiationFailure",                on_go_neg_failure },
		{"WpsFailed",						   on_wps_failed     },
		{"FindStopped",						 on_find_stopped   },

		{"ProvisionDiscoveryRequestDisplayPin", on_req_display_pin},
	};

	if (map.find(signal_name) != map.end())
		map[signal_name](parameters, wpas);
	else
		logger->trace("** [p2p] ignored signal: {}", signal_name);
}

static void on_wpas_main_signal(GDBusProxy * proxy, gchar * sender_name, gchar * signal_name,
                                GVariant * parameters, gpointer user_data) {
	auto wpas   = (WPASupplicant *)user_data;
	auto logger = wpas->logger;

	// g_autofree gchar * parameters_str = g_variant_print(parameters, true);
	// logger->trace("** get signal: {}: {}", signal_name, parameters_str);

	std::unordered_map<SView, std::function<void(GVariant *, WPASupplicant *)>> map = {
		{"InterfaceAdded",   on_interface_added  },
		{"InterfaceRemoved", on_interface_removed},
	};

	if (map.find(signal_name) != map.end())
		map[signal_name](parameters, wpas);
}

void WPASupplicant::attach_signals() {
	auto proxy_main = get_proxy_by_id(WPAS_PROXY_MAIN);
	g_signal_connect(proxy_main, "g-signal", G_CALLBACK(on_wpas_main_signal), this);

	auto proxy_p2p = get_proxy_by_id(WPAS_PROXY_P2P);
	g_signal_connect(proxy_p2p, "g-signal", G_CALLBACK(on_wpas_p2p_signal), this);
}

bool WPASupplicant::setup_p2p() {
	logger->info("setup p2p ..");

	// attach wpas related signals
	attach_signals();

	// scan
	p2p_find();

	// config setup
	p2p_set_IE();
	p2p_set_config();

	// extended listen
	p2p_listen();

	return true;
}
