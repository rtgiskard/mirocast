#include <string_view>

#include "utils.h"
#include "dbus.h"

using namespace std::literals;

static void on_ignore(GVariant * parameters, DbusUtils * dbus) {}

static void on_device_found(GVariant * parameters, DbusUtils * dbus) {
	// DeviceFound: (objectpath '/fi/w1/wpa_supplicant1/Interfaces/2/Peers/7ab462cbc250',)'
	char * path = nullptr;
	g_variant_get(parameters, "&o", &path);

	auto logger = spdlog::default_logger()->clone("wpas");

	logger->debug("find device: {}", path);
}

static void on_device_lost(GVariant * parameters, DbusUtils * dbus) {
	// DeviceLost: (objectpath '/fi/w1/wpa_supplicant1/Interfaces/2/Peers/7ab462cbc250',)
}

static void on_group_started(GVariant * parameters, DbusUtils * dbus) {
	// GroupStarted: ({
	// 	'interface_object': <objectpath '/fi/w1/wpa_supplicant1/Interfaces/4'>,
	// 	'role': <'GO'>,
	// 	'persistent': <false>,
	// 	'group_object': <objectpath '/fi/w1/wpa_supplicant1/Interfaces/4/Groups/wi'>
	// },)

	auto logger = spdlog::default_logger()->clone("wpas");

	GVariant * v = nullptr;
	g_variant_get(parameters, "(a{sv})", &v);

	return;

	// TODO: un stopped lookup

	char * base_opath = nullptr;
	g_variant_lookup(v, "interface_object", "&o", &base_opath);

	char * group_opath = nullptr;
	g_variant_lookup(v, "group_object", "&o", &group_opath);

	auto ifname_base  = dbus->wpas_get_ifname(base_opath);
	auto ifname_group = dbus->wpas_get_ifname(group_opath);

	dbus->run_dhcp_on_interface(ifname_group);

	logger->debug("group started, ifname: {}, base: {}", ifname_group, ifname_base);

	g_variant_unref(v);
}

static void on_group_finished(GVariant * parameters, DbusUtils * dbus) {
	auto logger = spdlog::default_logger()->clone("wpas");
	logger->debug("GO finished");
}

static void on_go_neg_request(GVariant * parameters, DbusUtils * dbus) {
	// GONegotiationRequest: (
	// 	objectpath '/fi/w1/wpa_supplicant1/Interfaces/2/Peers/7ab462cbc250',
	// 	uint16 1, byte 0x00
	// )
}

static void on_invitation(GVariant * parameters, DbusUtils * dbus) {
	// case: p2p device connect
	// data: InvitationReceived: ({
	// 	'sa': <[byte 0x7a, 0xb4, 0x62, 0xcb, 0xc2, 0x50]>,
	// 	'go_dev_addr': <[byte 0x7a, 0xb4, 0x62, 0xcb, 0xc2, 0x50]>,
	// 	'bssid': <[byte 0x7a, 0xb4, 0x62, 0xcb, 0xc2, 0x50]>, 'op_freq': <2437>
	// },)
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
	logger->trace(">> on signal: {}: {}", signal_name, parameters_str);

	// the handler map
	std::unordered_map<std::string_view, std::function<void(GVariant *, DbusUtils *)>> map = {
		{"FindStopped"sv,              on_ignore        },
		{"DeviceFound"sv,              on_device_found  },
		{"DeviceLost"sv,               on_device_lost   },
		{"GroupStarted"sv,             on_group_started },
		{"GroupFinished"sv,            on_group_finished},
		{"GONegotiationRequest"sv,     on_go_neg_request},
		{"GONegotiationSuccess"sv,     on_ignore        },
		{"GONegotiationFailure"sv,     on_ignore        },
		{"ServiceDiscoveryRequest"sv,  on_ignore        },
		{"ServiceDiscoveryResponse"sv, on_ignore        },
		{"InvitationReceived"sv,       on_invitation    },
		{"WpsFailed"sv,                on_wps_failed    },
	};

	if (map.find(signal_name) != map.end())
		map[signal_name](parameters, dbus);
	else
		logger->debug("** unhandled signal: {}\n"
		              "\t params: {}",
		              signal_name, parameters_str);
}

void DbusUtils::attach_wpas_p2p_signal() {
	auto proxy = wpas_get_proxy_by_id(WPAS_PROXY_P2P);
	g_signal_connect(proxy, "g-signal", G_CALLBACK(on_wpas_p2p_signal), this);
}
