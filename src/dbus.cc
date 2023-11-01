#include <spdlog/fmt/bin_to_hex.h>

#include "dbus.h"

const uint DBUS_CALL_TIMEOUT_MS = 4 * 1000; // unit: ms

const char * WPAS_DBUS_NAME    = "fi.w1.wpa_supplicant1";
const char * WPAS_DBUS_PATH    = "/fi/w1/wpa_supplicant1";
const char * WPAS_DBUS_IF      = WPAS_DBUS_NAME;
const char * WPAS_DBUS_IF_BASE = "fi.w1.wpa_supplicant1.Interface";
const char * WPAS_DBUS_IF_P2P  = "fi.w1.wpa_supplicant1.Interface.P2PDevice";

static void mfree_v(GVariant * v) {
	if (v)
		g_variant_unref(v);
}

template <typename T>
static inline void m_gobj_unref(T & obj) {
	if (obj) {
		g_object_unref(obj);
		obj = nullptr;
	}
}

template <typename T>
static inline GVariant * g_variant_new_ay(const T * bytes, const uint len) {
	return g_variant_new_fixed_array(G_VARIANT_TYPE_BYTE, bytes, len, sizeof(T));
}

DbusUtils::DbusUtils() {
	// log with sub category
	logger = spdlog::default_logger()->clone("dbus");
}

DbusUtils::~DbusUtils() {
	if (bus)
		detach();
}

bool DbusUtils::init() {
	logger->debug("init ..");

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

	if (proxy_wpas || proxy_if_p2p || proxy_if_base) {
		logger->warn("proxy already loaded");
		return false;
	}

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

	if (!wpas_is_p2p_capable()) {
		logger->warn("p2p capability not found!");
		return false;
	}

	// TODO: get interface path dynamic
	auto if_path = wpas_get_p2p_opath();
	if (!if_path.size()) {
		logger->warn("p2p interface not found!");
		return false;
	}

	proxy_if_base = g_dbus_proxy_new_sync(bus, G_DBUS_PROXY_FLAGS_NONE, NULL, WPAS_DBUS_NAME,
	                                      if_path.c_str(), WPAS_DBUS_IF_BASE, NULL, &err);
	if (err) {
		logger->error("if_base proxy: {}", err->message);
		g_error_free(err);
		return false;
	}

	g_dbus_proxy_set_default_timeout(proxy_if_base, DBUS_CALL_TIMEOUT_MS);

	proxy_if_p2p = g_dbus_proxy_new_sync(bus, G_DBUS_PROXY_FLAGS_NONE, NULL, WPAS_DBUS_NAME,
	                                     if_path.c_str(), WPAS_DBUS_IF_P2P, NULL, &err);
	if (err) {
		logger->error("if_p2p proxy: {}", err->message);
		g_error_free(err);
		return false;
	}

	g_dbus_proxy_set_default_timeout(proxy_if_p2p, DBUS_CALL_TIMEOUT_MS);

	return true;
}

bool DbusUtils::wpas_p2p_setup_GO(IEConfig & conf) {
	assert(proxy_if_p2p);
	bool pass = true;

	GError *   err  = nullptr;
	GVariant * vret = nullptr;

	GVariantBuilder options;
	g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
	g_variant_builder_add(&options, "{sv}", "persistent", g_variant_new_boolean(false));

	vret =
		g_dbus_proxy_call_sync(proxy_if_p2p, "GroupAdd", g_variant_new("(a{sv})", &options),
	                           G_DBUS_CALL_FLAGS_NONE, -1, NULL, &err);
	if (err) {
		logger->error("p2p GroupAdd: {}", err->message);
		g_error_free(err);
		pass = false;
	}

	mfree_v(vret);

	return pass;
}

bool DbusUtils::wpas_p2p_stop_GO() {

	// TODO: how to disable and cancel the GO

	// assert(proxy_if_base);
	// proxy_set_property(proxy_if_base, "P2pDisabled", g_variant_new_string("1"));

	assert(proxy_if_p2p);
	bool pass = true;

	GError *   err  = nullptr;
	GVariant * vret = nullptr;

	// TODO: stop GO, cancel not seems to be the case
	vret = g_dbus_proxy_call_sync(proxy_if_p2p, "Flush", g_variant_new("()"),
	                              G_DBUS_CALL_FLAGS_NONE, -1, NULL, &err);
	if (err) {
		logger->error("p2p GroupCancel: {}", err->message);
		g_error_free(err);
		pass = false;
	}

	mfree_v(vret);

	return pass;
}

bool DbusUtils::setup_p2p(IEConfig & conf) {
	logger->info("setup p2p ..");

	// reference:
	//	[Wi-Fi Direct® Specification]::(Figure A1—P2P State Machine)

	// scan
	wpas_p2p_find();

	// config setup
	wpas_p2p_set_IE(conf);
	wpas_p2p_set_config(conf);

	// extended listen
	wpas_p2p_listen();

	// attach the signal handler of p2p device
	attach_wpas_p2p_signal();

	// setup GO, no GO negotiate
	wpas_p2p_setup_GO(conf);

	return true;
}

bool DbusUtils::detach() {
	if (!bus)
		return true;

	logger->debug("detach ..");

	if (proxy_if_base)
		wpas_p2p_stop_GO();

	/** TODO: enable this to debug the issue:
	 * . malloc_consolidate(): invalid chunk size
	 * . corrupted size vs. prev_size in fastbins
	 */
	// m_gobj_unref(proxy_if_p2p);
	// m_gobj_unref(proxy_wpas);

	GError * err = nullptr;
	g_dbus_connection_close_sync(bus, NULL, &err);
	if (err) {
		logger->error("failed to close connection: {}", err->message);
		g_error_free(err);
	}

	m_gobj_unref(bus);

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

bool DbusUtils::proxy_set_property(GDBusProxy * proxy, SView prop, GVariant * value) {
	auto name = g_dbus_proxy_get_interface_name(proxy);

	GError *   err  = nullptr;
	GVariant * vret = nullptr;

	vret = g_dbus_proxy_call_sync(proxy, "org.freedesktop.DBus.Properties.Set",
	                              g_variant_new("(ssv)", name, prop.data(), value),
	                              G_DBUS_CALL_FLAGS_NONE, -1, nullptr, &err);

	if (err) {
		logger->error("failed to set property {}: {}", prop, err->message);
		g_error_free(err);
		return false;
	}

	g_variant_unref(vret);

	return true;
}

GVariant * DbusUtils::proxy_get_property(GDBusProxy * proxy, SView prop) {

	auto name = g_dbus_proxy_get_interface_name(proxy);

	GError *   err  = nullptr;
	GVariant * vret = nullptr;

	vret = g_dbus_proxy_call_sync(proxy, "org.freedesktop.DBus.Properties.Get",
	                              g_variant_new("(ss)", name, prop.data()),
	                              G_DBUS_CALL_FLAGS_NONE, -1, nullptr, &err);

	if (err) {
		logger->error("failed to get property {}: {}", prop, err->message);
		g_error_free(err);
	}

	GVariant * v = nullptr;
	g_variant_get(vret, "(v)", &v);
	g_variant_unref(vret);

	return v;
}

std::string DbusUtils::get_hostname() {
	GVariant *  vret = nullptr;
	std::string s_name;

	// get property with underlying dbus connection call
	vret = call("org.freedesktop.hostname1", "/org/freedesktop/hostname1",
	            "org.freedesktop.DBus.Properties", "Get",
	            g_variant_new("(ss)", "org.freedesktop.hostname1", "Hostname"));

	if (!vret)
		return "";

	GVariant * tmp = nullptr;
	g_variant_get(vret, "(v)", &tmp);
	s_name = g_variant_get_string(tmp, NULL);
	mfree_v(tmp);
	mfree_v(vret);

	return s_name;
}

bool DbusUtils::wpas_is_p2p_capable() {
	assert(proxy_wpas);

	GVariant * vprop = nullptr;

	vprop = proxy_get_property(proxy_wpas, "Capabilities");
	if (!vprop) {
		logger->warn("failed to get capabilities");
		return false;
	}

	char ** attrs = nullptr;
	g_variant_get(vprop, "^a&s", &attrs);

	bool got = false;
	for (char ** attr = attrs; *attr; ++attr)
		// TODO: Invalid read of size 1
		if (std::strcmp(*attr, "p2p") == 0) {
			got = true;
			break;
		}

	mfree_v(vprop);
	g_free(attrs);

	return got;
}

std::string DbusUtils::wpas_get_ifname(std::string path) {
	std::string ifname;

}

std::string DbusUtils::wpas_get_p2p_opath() {
	assert(proxy_wpas);

	GVariant * vprop = nullptr;

	vprop = proxy_get_property(proxy_wpas, "Interfaces");
	if (!vprop) {
		logger->warn("failed to get interfaces");
		return "";
	}

	const char ** interfaces = nullptr;
	g_variant_get(vprop, "^a&o", &interfaces);

	// TODO: use the first p2p interface
	std::string ifname;
	if (*interfaces)
		ifname = *interfaces;

	mfree_v(vprop);
	g_free(interfaces);

	return ifname;
}

bool DbusUtils::wpas_p2p_find(SView mode) {
	logger->info("wpas p2p find ..");
	assert(proxy_if_p2p);

	GError *   err  = nullptr;
	GVariant * vret = nullptr;

	GVariantBuilder options;
	g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
	g_variant_builder_add(&options, "{sv}", "DiscoveryType",
	                      g_variant_new_string(mode.data()));

	vret = g_dbus_proxy_call_sync(proxy_if_p2p, "Find", g_variant_new("(a{sv})", &options),
	                              G_DBUS_CALL_FLAGS_NONE, -1, NULL, &err);
	if (err) {
		logger->error("p2p find: {}", err->message);
		return false;
	}

	mfree_v(vret);

	return true;
}

bool DbusUtils::wpas_p2p_set_IE(IEConfig & conf) {
	logger->info("wpas p2p set ie ..");
	assert(proxy_wpas);

	auto ie = WfdIE(&conf);

	// NOTE: looks like the property want only sub element bytes
	std::byte * bytes = nullptr;
	uint32_t    size  = ie.to_bytes(bytes, true);
	if (!size) {
		logger->warn("ie to bytes failed");
		return false;
	}

	assert(bytes);
	logger->trace("ie bytes[{}]: {}", size, spdlog::to_hex(bytes, bytes + size));
	proxy_set_property(proxy_wpas, "WFDIEs", g_variant_new_ay(bytes, size));

	if (bytes)
		delete[] bytes;

	return true;
}

void DbusUtils::wpas_p2p_reset_IE() {
	logger->info("wpas p2p reset ie ..");
	proxy_set_property(proxy_wpas, "WFDIEs", g_variant_new_ay((std::byte *){}, 0));
}

bool DbusUtils::wpas_p2p_set_config(IEConfig & conf) {
	logger->info("wpas p2p set config ..");
	assert(proxy_if_p2p);

	// NOTE: the dev type, ref: hostapd.conf
	uint8_t dev_type[] = {0x00, 0x01, 0x00, 0x50, 0xF2, 0x04, 0x00, 0x01};
	logger->trace("dev type: {}", spdlog::to_hex(dev_type, dev_type + sizeof(dev_type)));

	GVariantBuilder options;
	g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
	g_variant_builder_add(&options, "{sv}", "DeviceName",
	                      g_variant_new_string(conf.name.c_str()));
	g_variant_builder_add(&options, "{sv}", "PrimaryDeviceType",
	                      g_variant_new_ay(dev_type, sizeof(dev_type)));

	// set_property wants "a{sv}" rather than "(a{sv})"
	proxy_set_property(proxy_if_p2p, "P2PDeviceConfig", g_variant_builder_end(&options));

	assert(proxy_if_base);
	proxy_set_property(proxy_if_base, "P2pGoHe", g_variant_new_string("1"));
	proxy_set_property(proxy_if_base, "P2pGoHt40", g_variant_new_string("1"));
	proxy_set_property(proxy_if_base, "P2pGoVht", g_variant_new_string("1"));
	proxy_set_property(proxy_if_base, "P2pDisabled", g_variant_new_string("0"));

	return true;
}

bool DbusUtils::wpas_p2p_listen() {
	logger->info("wpas p2p listen ..");
	assert(proxy_if_p2p);
	bool pass = true;

	GError *   err  = nullptr;
	GVariant * vret = nullptr;

	GVariantBuilder options;
	g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
	g_variant_builder_add(&options, "{sv}", "period", g_variant_new_int32(60000));
	g_variant_builder_add(&options, "{sv}", "interval", g_variant_new_int32(60000));

	vret = g_dbus_proxy_call_sync(proxy_if_p2p, "ExtendedListen",
	                              g_variant_new("(a{sv})", &options), G_DBUS_CALL_FLAGS_NONE,
	                              -1, NULL, &err);
	if (err) {
		logger->error("p2p listen: {}", err->message);
		pass = false;
		g_error_free(err);
	}

	mfree_v(vret);

	return pass;
}

bool DbusUtils::wpas_p2p_connect(SView name) {
	logger->info("wpas p2p connect ..");
	assert(proxy_if_p2p);
	bool pass = true;

	GError *   err  = nullptr;
	GVariant * vret = nullptr;

	// TODO: find peer by name, test empty pin
	GVariantBuilder options;
	g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
	g_variant_builder_add(&options, "{sv}", "peer", g_variant_new_string(name.data()));
	g_variant_builder_add(&options, "{sv}", "authorize_only", g_variant_new_boolean(false));
	g_variant_builder_add(&options, "{sv}", "wps_method", g_variant_new_string("pin"));
	g_variant_builder_add(&options, "{sv}", "pin", g_variant_new_string(""));

	vret = g_dbus_proxy_call_sync(proxy_if_p2p, "Connect", g_variant_new("(a{sv})", &options),
	                              G_DBUS_CALL_FLAGS_NONE, -1, NULL, &err);
	if (err) {
		logger->error("p2p connect {}: {}", name, err->message);
		pass = false;
		g_error_free(err);
	}

	if (vret) {
		char * _gpin = nullptr;
		g_variant_get(vret, "s", &_gpin);
		logger->info("connect: generated pin: {}", _gpin);
		g_free(_gpin);
	}

	mfree_v(vret);

	return pass;
}

bool DbusUtils::wpas_p2p_disconnect() {
	logger->info("wpas p2p disconnect ..");
	assert(proxy_if_p2p);
	bool pass = true;

	GError *   err  = nullptr;
	GVariant * vret = nullptr;

	vret = g_dbus_proxy_call_sync(proxy_if_p2p, "Disconnect", g_variant_new("()"),
	                              G_DBUS_CALL_FLAGS_NONE, -1, NULL, &err);
	if (err) {
		logger->error("p2p disconnect: {}", err->message);
		g_error_free(err);
		pass = false;
	}

	mfree_v(vret);

	return pass;
}

bool DbusUtils::test() {
	if (!proxy_wpas || !proxy_if_base || !proxy_if_p2p) {
		logger->warn("dbus proxy not load");
		return false;
	}

	logger->info("--------");
	logger->info("p2p capability: {}", wpas_is_p2p_capable());
	logger->info("p2p opath: {}", wpas_get_p2p_opath());
	logger->info("hostname: {}", get_hostname());
	logger->info("--------");

	return true;
}
