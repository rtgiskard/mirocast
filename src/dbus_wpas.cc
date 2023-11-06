#include <regex>
#include <fmt/core.h>
#include <spdlog/fmt/bin_to_hex.h>

#include "const.h"
#include "utils.h"
#include "dbus.h"

GDBusProxy * DbusUtils::wpas_get_proxy_by_id(WpasProxyID id, SView path) {
	std::string obj_path;

	switch (id) {
	case WPAS_PROXY_MAIN:
		// TODO: the main proxy should be stable, cache it
		return wpas_get_proxy(WPAS_DBUS_PATH, WPAS_DBUS_IF);

	case WPAS_PROXY_BASE:
		obj_path = path.size() > 0 ? path : wpas_get_obj_path();
		return wpas_get_proxy(obj_path.c_str(), WPAS_DBUS_IF_BASE);

	case WPAS_PROXY_P2P:
		obj_path = path.size() > 0 ? path : wpas_get_obj_path();
		return wpas_get_proxy(obj_path.c_str(), WPAS_DBUS_IF_P2P);

	case WPAS_PROXY_PEER:
		return wpas_get_proxy(path.data(), WPAS_DBUS_IF_PEER);

	case WPAS_PROXY_GROUP:
		return wpas_get_proxy(path.data(), WPAS_DBUS_IF_GROUP);

	default:
		return nullptr;
	}
}

GDBusProxy * DbusUtils::wpas_get_proxy(SView path, SView interface) {
	assert(bus_system);
	GError * err = nullptr;

	auto proxy =
		g_dbus_proxy_new_sync(bus_system, G_DBUS_PROXY_FLAGS_NONE, nullptr, WPAS_DBUS_NAME,
	                          path.data(), interface.data(), cancellable, &err);
	if (err) {
		logger->error("wpas proxy: {}", err->message);
		g_error_free(err);
		return nullptr;
	}

	g_dbus_proxy_set_default_timeout(proxy, DBUS_CALL_TIMEOUT_MS);

	return proxy;
}

std::string DbusUtils::wpas_get_ifname(SView path) {
	auto proxy = wpas_get_proxy(path, WPAS_DBUS_IF_BASE);

	auto vprop = proxy_get_property(proxy, "Ifname");
	if (!vprop) {
		logger->warn("failed to get ifname of {}", path);
		return "";
	}

	auto ifname = m_gv_get_string(vprop);
	m_gv_free(vprop);

	return ifname;
}

std::string DbusUtils::wpas_get_obj_path(SView name_regex) {
	auto proxy = wpas_get_proxy_by_id(WPAS_PROXY_MAIN);

	auto vprop = proxy_get_property(proxy, "Interfaces");
	if (!vprop) {
		logger->warn("failed to get all interfaces");
		return "";
	}

	const char ** interfaces = nullptr;
	g_variant_get(vprop, "^a&o", &interfaces);

	// TODO: use the first match
	// NOTE: when group is on, the returned path may not be present

	std::string path, ifname;
	std::regex  re(name_regex.data());

	for (auto ptr = interfaces; *ptr; ptr++) {
		// check in p2p map first
		if (GO_path_to_name_map.contains(*ptr))
			ifname = GO_path_to_name_map[*ptr];
		else
			ifname = wpas_get_ifname(*ptr);

		if (std::regex_match(ifname, re)) {
			path = *ptr;
			break;
		}
	}

	m_gv_free(vprop);
	g_free(interfaces);

	return path;
}

bool DbusUtils::wpas_p2p_setup_GO() {
	auto proxy = wpas_get_proxy_by_id(WPAS_PROXY_P2P);
	bool pass  = true;

	GError *   err  = nullptr;
	GVariant * vret = nullptr;

	GVariantBuilder options;
	g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
	g_variant_builder_add(&options, "{sv}", "persistent", g_variant_new_boolean(false));

	vret = g_dbus_proxy_call_sync(proxy, "GroupAdd", g_variant_new("(a{sv})", &options),
	                              G_DBUS_CALL_FLAGS_NONE, -1, cancellable, &err);
	if (err) {
		logger->error("p2p GroupAdd: {}", err->message);
		g_error_free(err);
		pass = false;
	}

	m_gv_free(vret);

	return pass;
}

bool DbusUtils::wpas_p2p_set_WPSVendorExtension() {
	logger->debug("set wps vendor extensions");

	// TODO: generate wps vendor extensions
	auto attrs = WPSVendorExtention(ie_conf);

	GVariantBuilder builder;
	g_variant_builder_init(&builder, G_VARIANT_TYPE("aay"));
	for (auto v : attrs.subs) {
		std::byte * bytes = nullptr;
		uint32_t    size  = v->to_bytes(bytes);
		g_variant_builder_add(&builder, "@ay", m_gv_new_ay(bytes, size));
	}

	auto v_attrs = g_variant_builder_end(&builder);

	// log
	g_autofree gchar * attrs_str = g_variant_print(v_attrs, true);
	logger->debug("** WPSVendorExtensions: {}: ", attrs_str);

	// set via dbus
	auto proxy = wpas_get_proxy_by_id(WPAS_PROXY_GROUP, GO_path);
	proxy_set_property(proxy, "WPSVendorExtensions", v_attrs);

	return true;
}

bool DbusUtils::wpas_p2p_stop_GO() {
	// TODO: find a way to remove the unused GO interface
	wpas_p2p_flush();
	wpas_p2p_remove_all_GO_interfaces();

	GO_path = "";
	return true;
}

bool DbusUtils::wpas_p2p_flush() {
	auto proxy = wpas_get_proxy_by_id(WPAS_PROXY_P2P);
	bool pass  = true;

	GError *   err  = nullptr;
	GVariant * vret = nullptr;

	vret = g_dbus_proxy_call_sync(proxy, "Flush", g_variant_new("()"), G_DBUS_CALL_FLAGS_NONE,
	                              -1, cancellable, &err);
	if (err) {
		logger->error("p2p flush: {}", err->message);
		g_error_free(err);
		pass = false;
	}

	m_gv_free(vret);

	return pass;
}

bool DbusUtils::wpas_p2p_remove_all_GO_interfaces() {
	auto proxy = wpas_get_proxy_by_id(WPAS_PROXY_MAIN);

	auto vprop = proxy_get_property(proxy, "Interfaces");
	if (!vprop) {
		logger->warn("failed to get interfaces");
		return "";
	}

	const char ** interfaces = nullptr;
	g_variant_get(vprop, "^a&o", &interfaces);

	std::string path;
	std::regex  re(IFNAME_REGEX_P2P.data());

	for (auto ptr = interfaces; *ptr; ptr++) {
		auto ifname = wpas_get_ifname(*ptr);
		if (std::regex_match(ifname, re)) {
			logger->debug("removing GO interface: {} ..", ifname);
			wpas_remove_interface(*ptr);
		}
	}

	m_gv_free(vprop);
	g_free(interfaces);

	return true;
}

bool DbusUtils::wpas_remove_interface(SView path) {
	auto proxy = wpas_get_proxy_by_id(WPAS_PROXY_MAIN);

	GError *   err  = nullptr;
	GVariant * vret = nullptr;

	vret = g_dbus_proxy_call_sync(proxy, "RemoveInterface", g_variant_new("(o)", path.data()),
	                              G_DBUS_CALL_FLAGS_NONE, -1, cancellable, &err);
	if (err) {
		logger->error("remove interface: {}", err->message);
		return false;
	}

	m_gv_free(vret);

	return true;
}

bool DbusUtils::wpas_is_p2p_capable() {
	auto proxy = wpas_get_proxy_by_id(WPAS_PROXY_MAIN);

	auto vprop = proxy_get_property(proxy, "Capabilities");
	if (!vprop) {
		logger->warn("failed to get capabilities");
		return false;
	}

	char ** attrs = nullptr;
	g_variant_get(vprop, "^a&s", &attrs);

	bool p2p_yes = false;
	for (char ** attr = attrs; *attr; ++attr)
		if (std::strcmp(*attr, "p2p") == 0) {
			p2p_yes = true;
			break;
		}

	m_gv_free(vprop);
	g_free(attrs);

	return p2p_yes;
}

bool DbusUtils::wpas_p2p_set_IE(IEConfig & conf) {
	logger->info("wpas p2p set ie ..");
	auto proxy = wpas_get_proxy_by_id(WPAS_PROXY_MAIN);

	ie_conf = &conf;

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
	proxy_set_property(proxy, "WFDIEs", m_gv_new_ay(bytes, size));

	if (bytes)
		delete[] bytes;

	return true;
}

void DbusUtils::wpas_p2p_reset_IE() {
	logger->info("wpas p2p reset ie ..");
	auto proxy = wpas_get_proxy_by_id(WPAS_PROXY_MAIN);
	proxy_set_property(proxy, "WFDIEs", m_gv_new_ay((std::byte *){}, 0));
}

bool DbusUtils::wpas_p2p_set_config(IEConfig & conf) {
	logger->info("wpas p2p set config ..");
	auto proxy = wpas_get_proxy_by_id(WPAS_PROXY_P2P);

	// NOTE: the dev type, ref: hostapd.conf
	uint8_t dev_type[] = {0x00, 0x01, 0x00, 0x50, 0xF2, 0x04, 0x00, 0x01};
	logger->trace("dev type: {}", spdlog::to_hex(dev_type, dev_type + sizeof(dev_type)));

	GVariantBuilder options;
	g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
	g_variant_builder_add(&options, "{sv}", "DeviceName",
	                      g_variant_new_string(conf.name.c_str()));
	g_variant_builder_add(&options, "{sv}", "PrimaryDeviceType",
	                      m_gv_new_ay(dev_type, sizeof(dev_type)));

	// set_property wants "a{sv}" rather than "(a{sv})"
	proxy_set_property(proxy, "P2PDeviceConfig", g_variant_builder_end(&options));

	auto proxy_base = wpas_get_proxy_by_id(WPAS_PROXY_BASE);
	proxy_set_property(proxy_base, "P2pGoHe", g_variant_new_string("1"));
	proxy_set_property(proxy_base, "P2pGoHt40", g_variant_new_string("1"));
	proxy_set_property(proxy_base, "P2pGoVht", g_variant_new_string("1"));
	proxy_set_property(proxy_base, "P2pDisabled", g_variant_new_string("0"));

	return true;
}

bool DbusUtils::wpas_p2p_find(SView mode) {
	logger->info("wpas p2p find ..");
	auto proxy = wpas_get_proxy_by_id(WPAS_PROXY_P2P);

	GError *   err  = nullptr;
	GVariant * vret = nullptr;

	GVariantBuilder options;
	g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
	g_variant_builder_add(&options, "{sv}", "DiscoveryType",
	                      g_variant_new_string(mode.data()));

	vret = g_dbus_proxy_call_sync(proxy, "Find", g_variant_new("(a{sv})", &options),
	                              G_DBUS_CALL_FLAGS_NONE, -1, cancellable, &err);
	if (err) {
		logger->error("p2p find: {}", err->message);
		return false;
	}

	m_gv_free(vret);

	return true;
}

bool DbusUtils::wpas_p2p_listen() {
	logger->info("wpas p2p listen ..");
	auto proxy = wpas_get_proxy_by_id(WPAS_PROXY_P2P);
	bool pass  = true;

	GError *   err  = nullptr;
	GVariant * vret = nullptr;

	GVariantBuilder options;
	g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
	g_variant_builder_add(&options, "{sv}", "period", g_variant_new_int32(60000));
	g_variant_builder_add(&options, "{sv}", "interval", g_variant_new_int32(60000));

	vret = g_dbus_proxy_call_sync(proxy, "ExtendedListen", g_variant_new("(a{sv})", &options),
	                              G_DBUS_CALL_FLAGS_NONE, -1, cancellable, &err);
	if (err) {
		logger->error("p2p listen: {}", err->message);
		pass = false;
		g_error_free(err);
	}

	m_gv_free(vret);

	return pass;
}

bool DbusUtils::wpas_p2p_connect(SView name) {
	logger->info("wpas p2p connect ..");
	auto proxy = wpas_get_proxy_by_id(WPAS_PROXY_P2P);
	bool pass  = true;

	GError *   err  = nullptr;
	GVariant * vret = nullptr;

	// TODO: find peer by name, test empty pin
	GVariantBuilder options;
	g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
	g_variant_builder_add(&options, "{sv}", "peer", g_variant_new_string(name.data()));
	g_variant_builder_add(&options, "{sv}", "authorize_only", g_variant_new_boolean(false));
	g_variant_builder_add(&options, "{sv}", "wps_method", g_variant_new_string("pin"));
	g_variant_builder_add(&options, "{sv}", "pin", g_variant_new_string(""));

	vret = g_dbus_proxy_call_sync(proxy, "Connect", g_variant_new("(a{sv})", &options),
	                              G_DBUS_CALL_FLAGS_NONE, -1, cancellable, &err);
	if (err) {
		logger->error("p2p connect {}: {}", name, err->message);
		pass = false;
		g_error_free(err);
	}

	if (vret) {
		char * _gpin = nullptr;
		g_variant_get(vret, "&s", &_gpin);
		logger->info("connect: generated pin: {}", _gpin);
	}

	m_gv_free(vret);

	return pass;
}

bool DbusUtils::wpas_p2p_disconnect() {
	logger->info("wpas p2p disconnect ..");
	auto proxy = wpas_get_proxy_by_id(WPAS_PROXY_P2P);
	bool pass  = true;

	GError *   err  = nullptr;
	GVariant * vret = nullptr;

	vret = g_dbus_proxy_call_sync(proxy, "Disconnect", g_variant_new("()"),
	                              G_DBUS_CALL_FLAGS_NONE, -1, cancellable, &err);
	if (err) {
		logger->error("p2p disconnect: {}", err->message);
		g_error_free(err);
		pass = false;
	}

	m_gv_free(vret);

	return pass;
}

bool DbusUtils::wpas_notify_pin(SView pin) {
	auto summary = "Mirocast PIN:";
	auto body    = fmt::format("PIN code: <b>{}</b>", pin);

	std::vector<SView>          actions;
	std::map<SView, GVariant *> hints = {
		{"urgency",  g_variant_new_byte(0x02)      }, // Critical, no auto hide
		{"category", g_variant_new_string("device")},
	};

	if (notification_id) {
		logger->debug("remove exist notification ..");
		g_source_remove(notification_source);
		notification_source = 0;

		notify_close(notification_id);
		notification_id = 0;
	}

	// save the notification id
	notification_id = notify(body, summary, PRJ_NAME, PRJ_NOTIFY_ICON, 0, actions, hints, 0);

	notification_source =
		g_timeout_add_seconds(NOTIFY_PIN_TIMEOUT / 1000, GSourceFunc([](void * data) {
								  auto dbus = (DbusUtils *)data;
								  dbus->logger->debug("close PIN notification on timeout");
								  if (dbus->notification_id) {
									  dbus->notify_close(dbus->notification_id);
									  dbus->notification_id = 0;
								  }
								  dbus->notification_source = 0;
								  return G_SOURCE_REMOVE;
							  }),
	                          this);

	return true;
}

bool DbusUtils::wpas_notify_connected(SView peer) {
	if (!notification_id)
		return false;

	auto summary = "Mirocast:";
	auto body    = fmt::format("device connected: {}", peer);

	std::vector<SView>          actions;
	std::map<SView, GVariant *> hints = {
		{"urgency",   g_variant_new_byte(0x01)      },
		{"category",  g_variant_new_string("device")},
		{"transient", g_variant_new_boolean(true)   },
	};

	logger->debug("{} {}", summary, body);
	notify(body, summary, PRJ_NAME, PRJ_NOTIFY_ICON, notification_id, actions, hints,
	       NOTIFY_MSG_TIMEOUT);

	g_source_remove(notification_source);
	notification_source = 0;
	notification_id     = 0;

	return true;
}

bool DbusUtils::wpas_notify_closed(SView peer) { return true; }
