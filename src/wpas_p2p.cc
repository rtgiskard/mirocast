#include <regex>

#include "utils_gio.h"
#include "wpas.h"
#include "wfd_p2p.h"

// reference:
//	[Wi-Fi Direct® Specification]::(Figure A1—P2P State Machine)

static void on_device_found(GVariant * parameters, WPASupplicant * wpas) {
	// data: (objectpath '/fi/w1/wpa_supplicant1/Interfaces/2/Peers/7ab462cbc250',)'
	auto logger = wpas->logger;
	auto mgr    = &wpas->peer_mgr;

	char * path = nullptr;
	g_variant_get(parameters, "(&o)", &path);

	WfdPeer peer = {.name = wpas->get_peer_name(path)};
	mgr->parse_obj_path(path, peer.addr);

	// add peer and log
	mgr->add(peer);
	logger->debug("peer found: ({}, {})", peer.name, mgr->hex_of_mac(peer.addr));
}

static void on_device_lost(GVariant * parameters, WPASupplicant * wpas) {
	// data: (objectpath '/fi/w1/wpa_supplicant1/Interfaces/2/Peers/7ab462cbc250',)
	auto logger = wpas->logger;
	auto mgr    = &wpas->peer_mgr;

	char * path = nullptr;
	g_variant_get(parameters, "(&o)", &path);

	MAC addr;
	mgr->parse_obj_path(path, addr);
	auto peer = mgr->get(addr);

	// case that peer not add to the pool, peer already found before the server
	if (peer) {
		logger->debug("peer lost: ({}, {})", peer->name, mgr->hex_of_mac(addr));
		mgr->remove(addr);
	} else {
		logger->debug("peer lost: (<unknown>, {})", mgr->hex_of_mac(addr));
	}
}

static void on_provision_req_pbc(GVariant * parameters, WPASupplicant * wpas) {
	// data: (objectpath '/fi/w1/wpa_supplicant1/Interfaces/21/Peers/7ab462cbc250',)
	auto logger = wpas->logger;
	auto mgr    = &wpas->peer_mgr;

	gchar * path = nullptr;
	g_variant_get_child(parameters, 0, "&o", &path);

	MAC addr;
	mgr->parse_obj_path(path, addr);
	auto peer_mac = mgr->hex_of_mac(addr);

	logger->debug("req pbc from peer: {}", peer_mac);

	// TODO: not sure, if GO already setup, start WPS and invite peer to join
	if (wpas->go_info.role != GroupRole_NULL) {
		wpas->p2p_start_WPS(WPS_MODE_PBC, peer_mac);
		wpas->p2p_invite(path); // TODO: invite always fail, how to use it?

		// wpas->p2p_connect(path);
	}
}

static void on_provision_req_pin(GVariant * parameters, WPASupplicant * wpas) {
	// case: ProvisionDiscoveryRequestDisplayPin
	// data: (
	//	objectpath '/fi/w1/wpa_supplicant1/Interfaces/0/Peers/7ab462cbc250',
	//	'78267374')
	auto logger = wpas->logger;
	auto mgr    = &wpas->peer_mgr;

	gchar * path = nullptr;
	gchar * pin  = nullptr;

	g_variant_get_child(parameters, 0, "&o", &path);
	g_variant_get_child(parameters, 1, "&s", &pin);

	MAC addr;
	mgr->parse_obj_path(path, addr);
	auto peer_mac = mgr->hex_of_mac(addr);

	logger->debug("req display pin: {}, from peer: {}", pin, peer_mac);
	wpas->notify_pin(pin, peer_mac);

	if (wpas->go_info.role != GroupRole_NULL) {
		wpas->p2p_start_WPS(WPS_MODE_PIN, pin);
		wpas->p2p_invite(path); // TODO: invite always fail, how to use it?

		// wpas->p2p_connect(path);
	}
}

static void on_go_neg_request(GVariant * parameters, WPASupplicant * wpas) {
	// data: (
	// 	objectpath '/fi/w1/wpa_supplicant1/Interfaces/2/Peers/7ab462cbc250',
	// 	uint16 1, byte 0x00
	// )
	auto logger = wpas->logger;
	auto mgr    = &wpas->peer_mgr;

	gchar * path      = nullptr;
	guint16 passwd_id = 0;
	guint8  go_intent = 0;

	g_variant_get_child(parameters, 0, "&o", &path);
	g_variant_get_child(parameters, 1, "q", &passwd_id);
	g_variant_get_child(parameters, 2, "y", &go_intent);

	MAC addr;
	mgr->parse_obj_path(path, addr);
	auto peer_mac = mgr->hex_of_mac(addr);

	logger->debug("go neg req: {}, {}, {:#x}", peer_mac, passwd_id, go_intent);
	wpas->notify_connected(peer_mac);

	if (wpas->go_info.nego_lock) {
		logger->warn("GO neg already in process ..");
		return;
	}

	wpas->go_info.nego_lock = true;

	// skip if GO already there
	if (wpas->go_info.path_group.size() == 0)
		wpas->p2p_connect(path); // auto create Group on connect
}

static void on_go_neg_success(GVariant * parameters, WPASupplicant * wpas) {
	// data android: ({
	//	'peer_object': <objectpath '/fi/w1/wpa_supplicant1/Interfaces/0/Peers/7ab462cbc250'>,
	//	'status': <0>, 'passphrase': <'SYFirGyR'>, 'role_go': <'GO'>, 'frequency': <5785>,
	//	'ssid': <[byte 0x44, 0x49, 0x52, 0x45, 0x43, 0x54, 0x2d, 0x6e, 0x78, 0x47, 0x4f,
	//		0x2d]>,
	//	'peer_device_addr': <[byte 0x7a, 0xb4, 0x62, 0xcb, 0xc2, 0x50]>,
	//	'peer_interface_addr': <[byte 0x7a, 0xb4, 0x62, 0xcb, 0xc2, 0x50]>,
	//	'wps_method': <'Display'>,
	//	'frequency_list': <[5785]>, 'persistent_group': <0>,
	//	'peer_config_timeout': <uint32 20>},)
	//
	// data windows: ({
	//	'peer_object': <objectpath '/fi/w1/wpa_supplicant1/Interfaces/17/Peers/a4423bf5205e'>,
	//	'status': <0>, 'role_go': <'client'>, 'frequency': <5220>,
	//	'ssid': <[byte 0x44, 0x49, 0x52, 0x45, 0x43, 0x54, 0x2d, 0x5a, 0x78, 0x4c, 0x41, 0x50,
	//		0x54, 0x4f, 0x50, 0x2d, 0x53, 0x4c, 0x4e, 0x46, 0x52, 0x36, 0x45, 0x4a, 0x44,
	//		0x51, 0x4a, 0x47]>,
	//	'peer_device_addr': <[byte 0xa4, 0x42, 0x3b, 0xf5, 0x20, 0x5e]>,
	//	'peer_interface_addr': <[byte 0xa6, 0x42, 0x3b, 0xf5, 0x20, 0x5d]>,
	//	'wps_method':<'Display'>,
	//	'frequency_list': <[2412, 2417, 2422, 2427, 2432, 2437, 2442, 2447, 2452, 2457, 2462,
	//		5180, 5220]>,
	//	'persistent_group': <0>,
	//	'peer_config_timeout': <uint32 50>
	//},)
	auto logger = wpas->logger;
	auto mgr    = &wpas->peer_mgr;

	GVariant * v = nullptr;
	g_variant_get(parameters, "(@a{sv})", &v);

	const char * peer_path = nullptr;
	g_variant_lookup(v, "peer_object", "&o", &peer_path);

	MAC ifaddr; // get peer ifaddr
	{
		GVariant * v_ay = nullptr;
		g_variant_lookup(v, "peer_interface_addr", "@ay", &v_ay);

		size_t n;
		auto   p = (guint8 *)g_variant_get_fixed_array(v_ay, &n, 1);
		assert(n == sizeof(MAC));

		memcpy(ifaddr.begin(), p, sizeof(MAC));
		g_variant_unref(v_ay);
	}

	std::string ssid;
	{
		GVariant * v_ay = nullptr;
		g_variant_lookup(v, "ssid", "@ay", &v_ay);
		gsize len        = 0;
		auto  ssid_bytes = (char *)g_variant_get_fixed_array(v_ay, &len, 1);
		ssid             = std::string(ssid_bytes, len);
		g_variant_unref(v_ay);
	}

	const char * role = nullptr;
	g_variant_lookup(v, "role_go", "&s", &role);

	const char * wps_method = nullptr;
	g_variant_lookup(v, "wps_method", "&s", &wps_method);

	guint32 freq = 0;
	g_variant_lookup(v, "frequency", "i", &freq);

	// passphrase will not be present if not GO
	const char * passphrase = nullptr;
	g_variant_lookup(v, "passphrase", "&s", &passphrase);

	guint32 config_timeout = 0;
	g_variant_lookup(v, "peer_config_timeout", "u", &config_timeout);

	// TODO: every peer must connect with GO_NEGO: set peer ifaddr
	MAC addr;
	mgr->parse_obj_path(peer_path, addr);
	auto p = mgr->get(addr);
	if (!p) {
		WfdPeer peer = {
			.name   = wpas->get_peer_name(peer_path),
			.addr   = addr,
			.ifaddr = ifaddr,
		};
		mgr->add(peer);
		p = mgr->get(addr);
	} else {
		p->ifaddr = ifaddr;
	}

	logger->info("GO negotiation success with peer({}, {}):\n"
	             "\trole: {}, freq: {} MHz, wps_method: {}\n"
	             "\tssid: {}, passphrase: {}",
	             p->name, mgr->hex_of_mac(p->addr), role, freq, wps_method, ssid,
	             passphrase ?: "-");

	// save peer for later connect on group started
	wpas->go_info.path_peer = peer_path;

	if (wpas->go_info.watchdog_id)
		g_source_remove(wpas->go_info.watchdog_id);

	wpas->go_info.watchdog_id = g_timeout_add_seconds(
		config_timeout,
		[](void * data) {
			auto wpas = (WPASupplicant *)data;
			wpas->logger->warn("GO setup timeout, reset ..");
			wpas->go_info.watchdog_id = 0;
			wpas->p2p_remove_GO();
			wpas->p2p_listen();
			return G_SOURCE_REMOVE;
		},
		wpas);

	// wpas will setup the GO device automatically
	// wpas->p2p_setup_GO();

	g_variant_unref(v);
}

static void on_group_started(GVariant * parameters, WPASupplicant * wpas) {
	// data: ({
	// 	'interface_object': <objectpath '/fi/w1/wpa_supplicant1/Interfaces/4'>,
	// 	'role': <'GO'>,
	// 	'persistent': <false>,
	// 	'group_object': <objectpath '/fi/w1/wpa_supplicant1/Interfaces/4/Groups/wi'>
	// },)
	auto logger = wpas->logger;

	// reset the watchdog start in on_go_neg_success()
	if (wpas->go_info.watchdog_id) {
		g_source_remove(wpas->go_info.watchdog_id);
		wpas->go_info.watchdog_id = 0;
	}

	GVariant * v = nullptr;
	g_variant_get(parameters, "(@a{sv})", &v);

	const char * base_opath = nullptr;
	g_variant_lookup(v, "interface_object", "&o", &base_opath);

	const char * group_opath = nullptr;
	g_variant_lookup(v, "group_object", "&o", &group_opath);

	const char * role = nullptr;
	g_variant_lookup(v, "role", "&s", &role);

	logger->debug("group started (role: {}): {}", role, group_opath);
	wpas->go_info.path_if    = base_opath;
	wpas->go_info.path_group = group_opath;
	wpas->go_info.nego_lock  = false;

	std::string g_role = role;
	g_variant_unref(v);

	// TODO: handle Group Role as client
	if (g_role == "client") {
		wpas->go_info.role = GroupRole_CLIENT;
		return;
	}

	wpas->go_info.role = GroupRole_GO;
	std::string ifname_go;

	// check group ifname from the map, logged in on_device_found()
	if (wpas->go_info.path_to_ifname.contains(base_opath)) {
		ifname_go = wpas->go_info.path_to_ifname[wpas->go_info.path_if];
	} else { // maybe usb wifi adaptor, not sure
		logger->warn("fallback to use wifi device name");
		ifname_go = wpas->conf->ifname;
	}

	// run dhcp on GO interface
	wpas->run_dhcp_on_interface(ifname_go);

	// maybe for MICE
	// wpas->p2p_set_GO_VendorExtension();

	// TODO: is it possible that peer joined group before attach the signals
	wpas->attach_GO_signals();
}

static void on_group_finished(GVariant * parameters, WPASupplicant * wpas) {
	// case: group removed
	// data: ({
	//	'interface_object': <objectpath '/fi/w1/wpa_supplicant1/Interfaces/2'>,
	//	'role': <'GO'>,
	//	'group_object': <objectpath '/fi/w1/wpa_supplicant1/Interfaces/2/Groups/Ec'>},)
	wpas->logger->info("GO finished");
	wpas->p2p_remove_GO();
	wpas->p2p_listen();
}

static void on_go_neg_failure(GVariant * parameters, WPASupplicant * wpas) {
	wpas->logger->warn("GO negotiation failed");
	wpas->p2p_remove_GO();
	wpas->p2p_listen();
}

static void on_go_formation_failure(GVariant * parameters, WPASupplicant * wpas) {
	wpas->logger->warn("Group formation failed");
	wpas->p2p_remove_GO();
	wpas->p2p_listen();
}

static void on_find_stopped(GVariant * parameters, WPASupplicant * wpas) {
	wpas->logger->debug("find stopped");

	// find will stop on go negotiation success
	/*
	wpas->find_restart_source = g_timeout_add_seconds(
	    wpas->conf->wps_timeout,
	    [](void * data) {
	        auto wpas = (WPASupplicant *)data;
	        wpas->logger->debug("p2p restart ..");
	        wpas->p2p_setup_routine();
	        wpas->find_restart_source = 0;
	        return G_SOURCE_REMOVE;
	    },
	    wpas);
	*/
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
	assert(n == sizeof(MAC));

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
	// when a group device created, the interface may be added and removed
	// in a very short time, not found other convenient method to get the ifname
	// of the created group, now watch the event and maintain the path to ifname
	// map for later reference in wpas_get_obj_path()

	// if get any new device alreay in the map, remove it
	if (wpas->go_info.path_to_ifname.contains(path))
		wpas->go_info.path_to_ifname.erase(path);

	// check to add only p2p device to the map
	std::regex re(IFNAME_REGEX_P2P.data());
	if (std::regex_match(ifname, re))
		wpas->go_info.path_to_ifname[path] = ifname;
}

static void on_interface_removed(GVariant * parameters, WPASupplicant * wpas) {
	// data: (objectpath '/fi/w1/wpa_supplicant1/Interfaces/16',)
	char * path = nullptr;
	g_variant_get(parameters, "(&o)", &path);

	auto logger = wpas->logger;
	logger->trace("interface removed: {}", path);

	if (wpas->go_info.path_to_ifname.contains(path))
		wpas->go_info.path_to_ifname.erase(path);
}

static void on_wps_event(GVariant * parameters, WPASupplicant * wpas) {}

static void on_wps_credentials(GVariant * parameters, WPASupplicant * wpas) {}

static void on_peer_joined(GVariant * parameters, WPASupplicant * wpas) {
	// data: (objectpath '/fi/w1/wpa_supplicant1/Interfaces/186/Peers/7ab462cbc250',)
	char * path = nullptr;
	g_variant_get(parameters, "(&o)", &path);

	// TODO: support for multiple peer at the same time?
	if (wpas->go_info.path_peer != path)
		wpas->logger->warn("another peer joined the Group");

	// queue the rtsp connect operation
	g_idle_add(
		[](void * data) {
			auto wpas = (WPASupplicant *)data;

			// connect rtsp
			if (wpas->go_info.path_peer.size() > 0) {
				std::string addr;
				int         port = 0;
				auto ret = wpas->get_peer_rtsp_conn_info(wpas->go_info.path_peer, addr, port);
				if (ret)
					wpas->wfd_p2p->connect(addr, port);
				else
					wpas->logger->warn("failed to get peer rtsp connection info");

			} else
				wpas->logger->warn("find no peer on nego");
			return G_SOURCE_REMOVE;
		},
		wpas);
}

static void on_peer_disconnected(GVariant * parameters, WPASupplicant * wpas) {
	// data: (objectpath '/fi/w1/wpa_supplicant1/Interfaces/186/Peers/7ab462cbc250',)
	// TODO: assume only 1 peer is allowed to join the Group, once peer leave, destroy GO
	// 	It would be better to just keep the GO, and invite/connect peer with the GO if peer
	// 	connect latter. However both invite/connect does not work
	wpas->p2p_remove_GO();
}

static void on_wpas_p2p_signal(GDBusProxy * proxy, gchar * sender_name, gchar * signal_name,
                               GVariant * parameters, gpointer user_data) {
	auto wpas   = (WPASupplicant *)user_data;
	auto logger = wpas->logger;

	g_autofree gchar * parameters_str = g_variant_print(parameters, true);
	logger->trace("** [p2p] {}: {}", signal_name, parameters_str);

	std::unordered_map<SView, std::function<void(GVariant *, WPASupplicant *)>> map = {
		{"DeviceFound",                  on_device_found        },
		{"DeviceLost",                   on_device_lost         },
		{"GroupStarted",                 on_group_started       },
		{"GroupFinished",                on_group_finished      },
		{"InvitationReceived",           on_invitation          },
		{"GONegotiationRequest",         on_go_neg_request      },
		{"GONegotiationSuccess",         on_go_neg_success      },
		{"GONegotiationFailure",         on_go_neg_failure      },
		{"GroupFormationFailure",        on_go_formation_failure},
		{"WpsFailed",                    on_wps_failed          },
		{"FindStopped",                  on_find_stopped        },

		{"ProvisionDiscoveryPBCRequest", on_provision_req_pbc   }, // clang-format off
		{"ProvisionDiscoveryRequestDisplayPin", on_provision_req_pin   },  // clang-format on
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
	// logger->trace("** [main] {}: {}", signal_name, parameters_str);

	std::unordered_map<SView, std::function<void(GVariant *, WPASupplicant *)>> map = {
		{"InterfaceAdded",   on_interface_added  },
		{"InterfaceRemoved", on_interface_removed},
	};

	if (map.find(signal_name) != map.end())
		map[signal_name](parameters, wpas);
}

static void on_wpas_wps_signal(GDBusProxy * proxy, gchar * sender_name, gchar * signal_name,
                               GVariant * parameters, gpointer user_data) {
	auto wpas   = (WPASupplicant *)user_data;
	auto logger = wpas->logger;

	g_autofree gchar * parameters_str = g_variant_print(parameters, true);
	logger->trace("** [wps] {}: {}", signal_name, parameters_str);

	std::unordered_map<SView, std::function<void(GVariant *, WPASupplicant *)>> map = {
		{"Event",       on_wps_event      },
		{"Credentials", on_wps_credentials},
	};

	if (map.find(signal_name) != map.end())
		map[signal_name](parameters, wpas);
}

static void on_wpas_group_signal(GDBusProxy * proxy, gchar * sender_name, gchar * signal_name,
                                 GVariant * parameters, gpointer user_data) {
	auto wpas   = (WPASupplicant *)user_data;
	auto logger = wpas->logger;

	g_autofree gchar * parameters_str = g_variant_print(parameters, true);
	logger->trace("** [group] {}: {}", signal_name, parameters_str);

	std::unordered_map<SView, std::function<void(GVariant *, WPASupplicant *)>> map = {
		{"PeerJoined",       on_peer_joined      },
		{"PeerDisconnected", on_peer_disconnected},
	};

	if (map.find(signal_name) != map.end())
		map[signal_name](parameters, wpas);
}

void WPASupplicant::attach_signals() {
	logger->debug("- attach signals ..");

	auto proxy_main = get_proxy_by_id(WPAS_PROXY_MAIN);
	g_signal_connect(proxy_main, "g-signal", G_CALLBACK(on_wpas_main_signal), this);

	auto proxy_p2p = get_proxy_by_id(WPAS_PROXY_P2P);
	g_signal_connect(proxy_p2p, "g-signal", G_CALLBACK(on_wpas_p2p_signal), this);

	auto proxy_wps = get_proxy_by_id(WPAS_PROXY_WPS);
	g_signal_connect(proxy_wps, "g-signal", G_CALLBACK(on_wpas_wps_signal), this);
}

void WPASupplicant::attach_GO_signals() {
	logger->debug("- attach GO signals ..");

	if (go_info.path_group.size() == 0) {
		logger->warn("empty group path");
		return;
	}

	// TODO: last proxy_group auto destroyed and released the handler?
	//		disconenct in p2p_remove_GO()

	auto proxy_group = get_proxy_by_id(WPAS_PROXY_GROUP, go_info.path_group);
	g_signal_connect(proxy_group, "g-signal", G_CALLBACK(on_wpas_group_signal), this);
}
