#define DOCTEST_CONFIG_IMPLEMENTATION_IN_DLL
#include <doctest.h>

#include <assert.h>
#include <gio/gio.h>

#include <spdlog/spdlog.h>

#include "utils_gio.h"

auto logger = spdlog::default_logger();

bool proxy_set_prop(GDBusProxy * proxy, const char * prop, GVariant * value) {

	auto name = g_dbus_proxy_get_interface_name(proxy);

	GError * err = nullptr;
	g_dbus_proxy_call_sync(proxy, "org.freedesktop.DBus.Properties.Set",
	                       g_variant_new("(ssv)", name, prop, value), G_DBUS_CALL_FLAGS_NONE,
	                       -1, nullptr, &err);

	if (err) {
		logger->error("failed to set property: {}", err->message);
		g_error_free(err);
		return false;
	}

	return true;
}

TEST_CASE("gio_dbus") {
	GError * err = nullptr;

	GDBusConnection * bus_session = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, &err);
	if (err) {
		logger->error("failed to get session bus: {}", err->message);
		g_error_free(err);
		err = nullptr;
		return;
	}

	GDBusConnection * bus_system = g_bus_get_sync(G_BUS_TYPE_SYSTEM, nullptr, &err);
	if (err) {
		logger->error("failed to get system bus: {}", err->message);
		g_error_free(err);
		err = nullptr;
		return;
	}

	assert(bus_session);
	assert(bus_system);

	GVariant * vprop = nullptr;

	logger->info(">> test session proxy with gnome shell extension");
	GDBusProxy * proxy_session = g_dbus_proxy_new_sync(
		bus_session, G_DBUS_PROXY_FLAGS_NONE, NULL, "org.gnome.Shell.Extensions",
		"/org/gnome/Shell/Extensions", "org.gnome.Shell.Extensions", NULL, &err);
	assert(!err);

	vprop = g_dbus_proxy_get_cached_property(proxy_session, "UserExtensionsEnabled");
	assert(vprop);
	logger->info("session: get ue: {}", (bool)g_variant_get_boolean(vprop));
	g_variant_unref(vprop);
	vprop = nullptr;

	logger->info("session: set ue false  ..");
	g_dbus_proxy_set_cached_property(proxy_session, "UserExtensionsEnabled",
	                                 g_variant_new_boolean(false));
	// proxy_set_prop(proxy_session, "UserExtensionsEnabled", g_variant_new_boolean(false));

	vprop = g_dbus_proxy_get_cached_property(proxy_session, "UserExtensionsEnabled");
	assert(vprop);
	logger->info("session: get ue (set): {}", (bool)g_variant_get_boolean(vprop));
	g_variant_unref(vprop);
	vprop = nullptr;

	logger->info(">> test sys proxy with wpa_supplicant");
	GDBusProxy * proxy_system = g_dbus_proxy_new_sync(
		bus_system, G_DBUS_PROXY_FLAGS_NONE, NULL, "fi.w1.wpa_supplicant1",
		"/fi/w1/wpa_supplicant1", "fi.w1.wpa_supplicant1", NULL, &err);
	assert(!err);

	vprop = g_dbus_proxy_get_cached_property(proxy_system, "DebugLevel");
	assert(vprop);
	logger->info("sys: get debug level: {}", m_gv_get_string(vprop));
	g_variant_unref(vprop);
	vprop = nullptr;

	logger->info("sys: set debug level ..");
	g_dbus_proxy_set_cached_property(proxy_system, "DebugLevel",
	                                 g_variant_new_string("debug"));
	// proxy_set_prop(proxy_system, "DebugLevel", g_variant_new_string("debug"));

	vprop = g_dbus_proxy_get_cached_property(proxy_system, "DebugLevel");
	assert(vprop);
	logger->info("sys: get debug level (set): {}", m_gv_get_string(vprop));
	g_variant_unref(vprop);
	vprop = nullptr;
}
