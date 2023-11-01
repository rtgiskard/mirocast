#include <string_view>

#include "dbus.h"

using namespace std::literals;

static const char * v_get_str(GVariant * v, const char * key) {
	auto vdict    = g_variant_dict_new(v);
	auto vobj_pth = g_variant_dict_lookup_value(vdict, key, G_VARIANT_TYPE_STRING);

	size_t       length  = 0;
	const char * obj_pth = g_variant_dup_string(vobj_pth, &length);

	g_variant_dict_unref(vdict);

	// TODO: non-NULL terminated, length povide neccessary info
	return obj_pth;
}

static void on_ignore(GVariant * parameters, DbusUtils * dbus) {}

static void on_device_found(GVariant * parameters, DbusUtils * dbus) {
	// DeviceFound: (objectpath '/fi/w1/wpa_supplicant1/Interfaces/2/Peers/7ab462cbc250',)')
}

static void on_device_lost(GVariant * parameters, DbusUtils * dbus) {
	// DeviceLost: (objectpath '/fi/w1/wpa_supplicant1/Interfaces/2/Peers/7ab462cbc250',)')
}

static void on_group_started(GVariant * parameters, DbusUtils * dbus) {
	// GroupStarted: ({
	// 	'interface_object': <objectpath '/fi/w1/wpa_supplicant1/Interfaces/4'>,
	// 	'role': <'GO'>,
	// 	'persistent': <false>,
	// 	'group_object': <objectpath '/fi/w1/wpa_supplicant1/Interfaces/4/Groups/wi'>
	// },)

	auto logger = dbus->logger;
	logger->warn("WPS failed");

	auto vdict = g_variant_dict_new(parameters);
	auto group_obj =
		g_variant_dict_lookup_value(vdict, "group_object", G_VARIANT_TYPE_OBJECT_PATH);
	auto if_obj =
		g_variant_dict_lookup_value(vdict, "interface_object", G_VARIANT_TYPE_OBJECT_PATH);

	size_t length;

	const char * if_pth = g_variant_get_string(if_obj, &length);
	dbus->GO_interface  = std::string(if_pth, length);

	const char * group_pth = g_variant_get_string(group_obj, &length);
	dbus->GO_obj_pth       = std::string(group_pth, length);

	g_variant_dict_unref(vdict);

	logger->debug("group: {}", )
}

static void on_group_finished(GVariant * parameters, DbusUtils * dbus) {
	dbus->logger->debug("GO finished");

	dbus->GO_interface = "";
	dbus->GO_obj_pth   = "";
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
	auto logger = dbus->logger;
	logger->warn("WPS failed");
}

static void on_wpas_p2p_signal(GDBusProxy * proxy, gchar * sender_name, gchar * signal_name,
                               GVariant * parameters, gpointer user_data) {
	auto dbus   = (DbusUtils *)user_data;
	auto logger = dbus->logger;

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
	g_signal_connect(proxy_if_p2p, "g-signal", G_CALLBACK(on_wpas_p2p_signal), this);
}
