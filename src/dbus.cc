#include <regex>
#include <spdlog/fmt/bin_to_hex.h>

#include "utils.h"
#include "dbus.h"

DbusUtils::DbusUtils() {
	// log with sub category
	logger = spdlog::default_logger()->clone("dbus");
}

DbusUtils::~DbusUtils() {
	if (bus_system)
		detach();
}

bool DbusUtils::init() {
	logger->debug("init ..");

	if (bus_system) {
		logger->warn("already init");
		return false;
	}

	if (!cancellable)
		cancellable = g_cancellable_new();

	GError * err = nullptr;

	bus_system = g_bus_get_sync(G_BUS_TYPE_SYSTEM, cancellable, &err);
	if (err) {
		logger->error("failed to get system bus: {}", err->message);
		g_error_free(err);
		return false;
	}

	bus_session = g_bus_get_sync(G_BUS_TYPE_SESSION, cancellable, &err);
	if (err) {
		logger->error("failed to get session bus: {}", err->message);
		g_error_free(err);
		return false;
	}

	assert(bus_system);
	assert(bus_session);
	return true;
}

bool DbusUtils::setup_p2p(IEConfig & conf) {
	logger->info("setup p2p ..");

	// scan
	wpas_p2p_find();

	// config setup
	wpas_p2p_set_IE(conf);
	wpas_p2p_set_config(conf);

	// extended listen
	wpas_p2p_listen();

	// attach the signal handler of p2p device
	attach_wpas_p2p_signal();

	return true;
}

bool DbusUtils::detach() {
	if (!bus_system)
		return true;

	logger->debug("detach ..");

	peer_mgr.reset();

	if (cancellable) {
		if (!g_cancellable_is_cancelled(cancellable))
			g_cancellable_cancel(cancellable);

		g_object_unref(cancellable);
		cancellable = nullptr;
	}

	wpas_p2p_stop_GO();

	// NOTE: dbus proxy should not be freed manually:
	// . malloc_consolidate(): invalid chunk size
	// . corrupted size vs. prev_size in fastbins

	GError * err = nullptr;
	for (auto bus : std::vector{bus_system, bus_session}) {
		g_dbus_connection_close_sync(bus, NULL, &err);
		if (err) {
			logger->error("failed to close connection: {}", err->message);
			g_error_free(err);
			err = nullptr;
		}

		m_gobj_unref(bus);
	}

	bus_system  = nullptr;
	bus_session = nullptr;

	return true;
}

GVariant * DbusUtils::call(SView dest, SView path, SView interface, SView member,
                           GVariant * params, SView rtype, GBusType bus_type) {
	auto bus = bus_type == G_BUS_TYPE_SYSTEM ? bus_system : bus_session;
	assert(bus);

	GError *   err  = nullptr;
	GVariant * vret = nullptr;

	vret = g_dbus_connection_call_sync(bus, dest.data(), path.data(), interface.data(),
	                                   member.data(), params, G_VARIANT_TYPE(rtype.data()),
	                                   G_DBUS_CALL_FLAGS_NONE, DBUS_CALL_TIMEOUT_MS,
	                                   cancellable, &err);

	if (err) {
		logger->error("method: {}:{}, {}", path, member, err->message);
		g_error_free(err);
	}

	return vret;
}

bool DbusUtils::proxy_set_property(GDBusProxy * proxy, SView prop, GVariant * value) {
	auto name = g_dbus_proxy_get_interface_name(proxy);

	GError *   err  = nullptr;
	GVariant * vret = nullptr;

	vret = g_dbus_proxy_call_sync(proxy, "org.freedesktop.DBus.Properties.Set",
	                              g_variant_new("(ssv)", name, prop.data(), value),
	                              G_DBUS_CALL_FLAGS_NONE, -1, cancellable, &err);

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
	                              G_DBUS_CALL_FLAGS_NONE, -1, cancellable, &err);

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
	GVariant * vret = nullptr;

	// get property with underlying dbus connection call
	vret = call("org.freedesktop.hostname1", "/org/freedesktop/hostname1",
	            "org.freedesktop.DBus.Properties", "Get",
	            g_variant_new("(ss)", "org.freedesktop.hostname1", "Hostname"));

	if (!vret) {
		logger->warn("failed to get hostname via dbus");
		return "";
	}

	GVariant * tmp = nullptr;
	g_variant_get(vret, "(v)", &tmp);

	std::string hostname = m_gv_get_string(tmp);

	m_gv_free(tmp);
	m_gv_free(vret);

	return hostname;
}

guint32 DbusUtils::notify(SView body, SView summary, SView app_name, SView app_icon,
                          guint32 replaces_id, std::vector<SView> actions,
                          std::map<SView, GVariant *> hints, gint32 timeout) {

	GVariantBuilder params;
	g_variant_builder_init(&params, G_VARIANT_TYPE("(susssasa{sv}i)"));
	g_variant_builder_add(&params, "s", app_name.data());
	g_variant_builder_add(&params, "u", replaces_id);
	g_variant_builder_add(&params, "s", app_icon.data());
	g_variant_builder_add(&params, "s", summary.data());
	g_variant_builder_add(&params, "s", body.data());

	g_variant_builder_open(&params, G_VARIANT_TYPE("as"));
	for (auto s : actions)
		g_variant_builder_add(&params, "s", s.data());
	g_variant_builder_close(&params);

	g_variant_builder_open(&params, G_VARIANT_TYPE_VARDICT);
	for (const auto & [key, value] : hints)
		g_variant_builder_add(&params, "{sv}", key.data(), value);
	g_variant_builder_close(&params);

	g_variant_builder_add(&params, "i", 0);

	GVariant * vret = nullptr;

	vret = call(NOTIFY_DBUS_NAME, NOTIFY_DBUS_PATH, NOTIFY_DBUS_IF, "Notify",
	            g_variant_builder_end(&params), "(u)", G_BUS_TYPE_SESSION);
	if (!vret) {
		logger->warn("failed to notify via dbus");
		return 0;
	}

	guint32 ret = 0;
	g_variant_get(vret, "(u)", &ret);
	g_variant_unref(vret);

	return ret;
}

bool DbusUtils::notify_close(guint32 id) {
	GVariant * vret = nullptr;

	vret = call(NOTIFY_DBUS_NAME, NOTIFY_DBUS_PATH, NOTIFY_DBUS_IF, "CloseNotification",
	            g_variant_new("(u)", id), "()", G_BUS_TYPE_SESSION);
	if (!vret) {
		logger->warn("failed to close notification via dbus");
		return false;
	}
	g_variant_unref(vret);
	return true;
}

bool DbusUtils::run_dhcp_on_interface(SView ifname) {
	logger->info("run dhcp server on: {}", ifname);
	// TODO: run dhcp server
	return true;
}

bool DbusUtils::test() {
	auto base_opath = wpas_get_obj_path();
	auto ifname     = wpas_get_ifname(base_opath);

	logger->info("--------");
	logger->info("wifi capability: {}", wpas_is_p2p_capable());
	logger->info("wifi object path: {}", base_opath);
	logger->info("wifi interface name: {}", ifname);
	logger->info("hostname: {}", get_hostname());
	logger->info("--------");

	return true;
}
