#include "dbus.h"

const uint   DBUS_CALL_TIMEOUT_MS = 4 * 1000; // unit: ms
const char * DBUS_IF_PROPERTIES   = "org.freedesktop.DBus.Properties";

const char * WPAS_DBUS_NAME         = "fi.w1.wpa_supplicant1";
const char * WPAS_DBUS_PATH         = "/fi/w1/wpa_supplicant1";
const char * WPAS_DBUS_IF           = WPAS_DBUS_NAME;
const char * WPAS_DBUS_PATH_DEV_P2P = "/fi/w1/wpa_supplicant1/Interfaces/0";
const char * WPAS_DBUS_IF_DEV_P2P   = "fi.w1.wpa_supplicant1.Interface.P2PDevice";

DbusUtils::DbusUtils() {
	// log with sub category
	logger = spdlog::default_logger()->clone("dbus");
}

DbusUtils::~DbusUtils() {
	if (!bus) {
		detach();

		g_object_unref(bus);
		bus = nullptr;
	}
}

bool DbusUtils::init() {
	logger->debug("init");

	if (bus) {
		logger->warn("already init");
		return false;
	}

	GError * err = nullptr;

	bus = g_bus_get_sync(G_BUS_TYPE_SYSTEM, nullptr, &err);
	if (err) {
		logger->error("failed to get system bus: {}", err->message);
		g_error_free(err);
		return false;
	}

	assert(bus);
	return true;
}

bool DbusUtils::load_proxies() {
	assert(bus);
	GError * err = nullptr;

	proxy_wpas = g_dbus_proxy_new_sync(bus, G_DBUS_PROXY_FLAGS_NONE, NULL, WPAS_DBUS_NAME,
	                                   WPAS_DBUS_PATH, WPAS_DBUS_IF, NULL, &err);
	if (err) {
		logger->error("wpas proxy: {}", err->message);
		g_error_free(err);
		return false;
	}

	g_dbus_proxy_set_default_timeout(proxy_wpas, DBUS_CALL_TIMEOUT_MS);

	// TODO: get interface path dynamic

	proxy_p2p_dev = g_dbus_proxy_new_sync(bus, G_DBUS_PROXY_FLAGS_NONE, NULL, WPAS_DBUS_NAME,
	                                      WPAS_DBUS_PATH, WPAS_DBUS_IF, NULL, &err);
	if (err) {
		logger->error("p2p device proxy: {}", err->message);
		g_error_free(err);
		return false;
	}

	g_dbus_proxy_set_default_timeout(proxy_p2p_dev, DBUS_CALL_TIMEOUT_MS);

	return true;
}

bool DbusUtils::detach() {
	if (!bus)
		return true;

	logger->debug("detach ..");

	GError * err = nullptr;
	g_dbus_connection_close_sync(bus, NULL, &err);
	if (err) {
		logger->error("failed to close connection: {}", err->message);
		g_error_free(err);
	}

	return true;
}

GVariant * DbusUtils::call(SView dest, SView path, SView interface, SView member,
                           GVariant * params, SView types) {
	assert(bus);

	GError *   err  = nullptr;
	GVariant * vret = nullptr;

	auto vtype = g_variant_type_new(types.data());
	assert(vtype);

	vret = g_dbus_connection_call_sync(bus, dest.data(), path.data(), interface.data(),
	                                   member.data(), params, vtype, G_DBUS_CALL_FLAGS_NONE,
	                                   DBUS_CALL_TIMEOUT_MS, nullptr, &err);

	if (err) {
		logger->error("method: {}:{}, {}", path, member, err->message);
		g_error_free(err);
	}

	if (vtype)
		g_variant_type_free(vtype);

	return vret;
}

std::string DbusUtils::get_hostname() {
	GVariant *  vret = nullptr;
	gchar *     name = nullptr;
	std::string s_name;

	vret = call("org.freedesktop.hostname1", "/org/freedesktop/hostname1", DBUS_IF_PROPERTIES,
	            "Get", g_variant_new("(ss)", "org.freedesktop.hostname1", "Hostname"), "(v)");

	if (!vret)
		return "";

	GVariant * tmp = nullptr;
	g_variant_get(vret, "(v)", &tmp);
	g_variant_get(tmp, "s", &name);
	g_variant_unref(tmp);
	g_variant_unref(vret);

	s_name = name;
	g_free(name);

	return s_name;
}

bool DbusUtils::wpas_is_p2p_capable() {
	std::vector<std::string> caps;

	GVariant * vret  = nullptr;
	char **    attrs = nullptr;

	vret = call(WPAS_DBUS_NAME, WPAS_DBUS_PATH, DBUS_IF_PROPERTIES, "Get",
	            g_variant_new("(ss)", WPAS_DBUS_IF, "Capabilities"), "(v)");
	if (!vret)
		return false;

	GVariant * tmp = nullptr;
	g_variant_get(vret, "(v)", &tmp);
	g_variant_get(tmp, "^as", &attrs);
	g_variant_unref(tmp);
	g_variant_unref(vret);

	for (char ** attr = attrs; *attr; ++attr)
		caps.emplace_back(*attr);

	g_free(attrs);

	return (std::ranges::find(caps, "p2p") != caps.end());
}

bool DbusUtils::wpas_p2p_find(SView mode) {
	GVariant * vret = nullptr;

	vret = call(WPAS_DBUS_NAME, WPAS_DBUS_PATH_DEV_P2P, WPAS_DBUS_IF_DEV_P2P, "Find",
	            g_variant_new("a{sv}", "DiscoveryType", mode), "s");
	if (!vret)
		return false;

	g_variant_get(vret, "()");
	g_variant_unref(vret);

	return true;
}

std::string DbusUtils::wpas_p2p_get_interface() {
	GVariant *  vret = nullptr;
	std::string ifname;

	// TODO: parse interface name
	vret = call(WPAS_DBUS_NAME, WPAS_DBUS_PATH, DBUS_IF_PROPERTIES, "Get",
	            g_variant_new("sv", WPAS_DBUS_IF, "Interfaces"), "sv");

	if (!vret)
		return "";

	g_variant_get(vret, "()");
	g_variant_unref(vret);

	return ifname;
}

bool DbusUtils::wpas_p2p_set_name(SView name) {
	// TODO: set name via set_config
	return true;
}

bool DbusUtils::wpas_p2p_set_config(P2PDevConfig conf) {
	GVariant * vret = nullptr;

	// TODO: set wfdies, byte
	vret = call(WPAS_DBUS_NAME, WPAS_DBUS_PATH, DBUS_IF_PROPERTIES, "Set",
	            g_variant_new("sv", WPAS_DBUS_IF, "WFDIEs", ""), "sv");
	if (!vret)
		return false;

	return true;
}

bool DbusUtils::wpas_p2p_listen() {
	GVariant * vret = nullptr;

	vret =
		call(WPAS_DBUS_NAME, WPAS_DBUS_PATH_DEV_P2P, WPAS_DBUS_IF_DEV_P2P, "ExtendedListen",
	         g_variant_new("a{sv}", "period", 60000, "interval", 60000), "s");
	if (!vret)
		return false;

	return true;
}

bool DbusUtils::wpas_p2p_connect(SView name) {
	GVariant * vret = nullptr;

	// TODO: find peer by name, test empty pin
	vret = call(WPAS_DBUS_NAME, WPAS_DBUS_PATH_DEV_P2P, WPAS_DBUS_IF_DEV_P2P, "Connect",
	            g_variant_new("a{sv}", "peer", name, "authorize_only", false, "wps_method",
	                          "pin", "pin", ""),
	            "s");
	if (!vret)
		return false;

	return true;
}

bool DbusUtils::wpas_p2p_disconnect() {
	GVariant * vret = nullptr;

	// TODO: find peer by name, test empty pin
	vret = call(WPAS_DBUS_NAME, WPAS_DBUS_PATH_DEV_P2P, WPAS_DBUS_IF_DEV_P2P, "Disconnect",
	            g_variant_new(""), "s");
	if (!vret)
		return false;

	return true;
}

bool DbusUtils::test() {
	auto p2p_capable = wpas_is_p2p_capable(); // wpas requires root privilege

	logger->info("--------");
	logger->info("hostname: {}", get_hostname());
	logger->info("wifi p2p support: {}", p2p_capable);
	logger->info("--------");

	return true;
}
