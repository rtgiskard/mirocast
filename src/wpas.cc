#include <regex>
#include <fmt/core.h>
#include <spdlog/fmt/bin_to_hex.h>

#include "const.h"
#include "utils_gio.h"
#include "wpas.h"

WPASupplicant::WPASupplicant(P2PSettings * conf, SView name, DbusUtils * dbus)
	: name(name), conf(conf), dbus(dbus) {
	logger = spdlog::default_logger()->clone("wpas");

	if (!cancellable)
		cancellable = g_cancellable_new();

	if (!this->dbus) {
		this->dbus = new DbusUtils();
		this->dbus->init();
	}
}

WPASupplicant::~WPASupplicant() {
	peer_mgr.reset();
	p2p_stop_GO();

	if (cancellable) {
		if (!g_cancellable_is_cancelled(cancellable))
			g_cancellable_cancel(cancellable);

		g_object_unref(cancellable);
		cancellable = nullptr;
	}

	delete dbus; // with auto detach
}

bool WPASupplicant::test() {
	auto base_opath = get_obj_path();
	auto ifname     = get_ifname(base_opath);

	logger->info("--------");
	logger->info("wifi present: {}", is_wifi_present());
	logger->info("wifi capability: {}", is_p2p_capable());
	logger->info("wifi object path: {}", base_opath);
	logger->info("wifi interface name: {}", ifname);
	logger->info("wifi freq: {} MHz", get_frequency());
	logger->info("hostname: {}", dbus->get_hostname());
	logger->info("--------");

	return true;
}

GDBusProxy * WPASupplicant::get_proxy_by_id(WpasProxyID id, SView path) {
	std::string obj_path;

	switch (id) {
	case WPAS_PROXY_MAIN:
		// TODO: the main proxy should be stable, cache it
		return dbus->get_proxy(WPAS_DBUS_NAME, WPAS_DBUS_PATH, WPAS_DBUS_IF);

	case WPAS_PROXY_BASE:
		obj_path = path.size() > 0 ? path : get_obj_path();
		return dbus->get_proxy(WPAS_DBUS_NAME, obj_path.c_str(), WPAS_DBUS_IF_BASE);

	case WPAS_PROXY_WPS:
		obj_path = path.size() > 0 ? path : get_obj_path();
		return dbus->get_proxy(WPAS_DBUS_NAME, obj_path.c_str(), WPAS_DBUS_IF_WPS);

	case WPAS_PROXY_P2P:
		obj_path = path.size() > 0 ? path : get_obj_path();
		return dbus->get_proxy(WPAS_DBUS_NAME, obj_path.c_str(), WPAS_DBUS_IF_P2P);

	case WPAS_PROXY_PEER:
		return dbus->get_proxy(WPAS_DBUS_NAME, path.data(), WPAS_DBUS_IF_PEER);

	case WPAS_PROXY_GROUP:
		return dbus->get_proxy(WPAS_DBUS_NAME, path.data(), WPAS_DBUS_IF_GROUP);

	default:
		return nullptr;
	}
}

std::string WPASupplicant::get_obj_path(SView name_regex) {
	auto proxy = get_proxy_by_id(WPAS_PROXY_MAIN);
	auto vprop = dbus->proxy_get_property(proxy, "Interfaces");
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
			ifname = get_ifname(*ptr);

		if (std::regex_match(ifname, re)) {
			path = *ptr;
			break;
		}
	}

	m_gv_free(vprop);
	g_free(interfaces);

	return path;
}

std::string WPASupplicant::get_ifname(SView path) {
	auto proxy = dbus->get_proxy(WPAS_DBUS_NAME, path, WPAS_DBUS_IF_BASE);
	auto vprop = dbus->proxy_get_property(proxy, "Ifname");
	if (!vprop) {
		logger->warn("failed to get ifname of {}", path);
		return "";
	}

	auto ifname = m_gv_get_string(vprop);
	m_gv_free(vprop);

	return ifname;
}

std::string WPASupplicant::get_peer_name(SView path) {
	auto proxy = get_proxy_by_id(WPAS_PROXY_PEER, path);
	auto vprop = dbus->proxy_get_property(proxy, "DeviceName");
	if (!vprop) {
		logger->warn("failed to get peer name: {}", path);
		return "<>";
	}

	auto name = m_gv_get_string(vprop);
	m_gv_free(vprop);

	return name;
}

guint32 WPASupplicant::get_frequency() {
	auto proxy = get_proxy_by_id(WPAS_PROXY_BASE);

	GError *   err  = nullptr;
	GVariant * vret = nullptr;

	vret = g_dbus_proxy_call_sync(proxy, "SignalPoll", g_variant_new("()"),
	                              G_DBUS_CALL_FLAGS_NONE, -1, cancellable, &err);
	if (err) {
		logger->error("get frequency: {}", err->message);
		g_error_free(err);
	}

	GVariant * v = nullptr;
	g_variant_get(vret, "(v)", &v);

	guint32 freq = 0;
	g_variant_lookup(v, "frequency", "u", &freq);

	g_variant_unref(v);
	g_variant_unref(vret);

	return freq;
}

bool WPASupplicant::p2p_start_WPS(SView info, WPSMode mode) {
	logger->info("p2p start WPS ..");
	auto proxy = get_proxy_by_id(WPAS_PROXY_WPS);
	bool pass  = true;

	GError *   err  = nullptr;
	GVariant * vret = nullptr;

	GVariantBuilder options;
	g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
	g_variant_builder_add(&options, "{sv}", "Role", g_variant_new_string("registrar"));

	auto type = (mode == WPS_MODE_PIN) ? "pin" : "pbc";
	g_variant_builder_add(&options, "{sv}", "Type", g_variant_new_string(type));

	if (mode == WPS_MODE_PIN)
		g_variant_builder_add(&options, "{sv}", "Pin", g_variant_new_string(info.data()));

	vret = g_dbus_proxy_call_sync(proxy, "Start", g_variant_new("(a{sv})", &options),
	                              G_DBUS_CALL_FLAGS_NONE, -1, cancellable, &err);
	if (err) {
		logger->error("p2p start WPS: {}", err->message);
		g_error_free(err);
		pass = false;
	}

	// TODO: cancel WPS seems to reset the interface
	if (false) {
		// TODO: verify start on started WPS
		if (wps_provision_source)
			g_source_remove(wps_provision_source);

		wps_provision_source = g_timeout_add_seconds(
			conf->wps_timeout,
			[](void * data) {
				auto wpas = (WPASupplicant *)data;
				wpas->logger->debug("cancel WPS provision on timeout");
				wpas->p2p_cancel_WPS();
				wpas->wps_provision_source = 0;
				return G_SOURCE_REMOVE;
			},
			this);
	}

	m_gv_free(vret);
	return pass;
}

bool WPASupplicant::p2p_cancel_WPS() {
	logger->info("p2p cancel WPS ..");
	auto proxy = get_proxy_by_id(WPAS_PROXY_WPS);
	bool pass  = true;

	GError *   err  = nullptr;
	GVariant * vret = nullptr;

	vret = g_dbus_proxy_call_sync(proxy, "Cancel", g_variant_new("()"),
	                              G_DBUS_CALL_FLAGS_NONE, -1, cancellable, &err);
	if (err) {
		logger->error("p2p cancel WPS: {}", err->message);
		g_error_free(err);
		pass = false;
	}

	m_gv_free(vret);
	return pass;
}

bool WPASupplicant::p2p_setup_GO() {
	logger->info("p2p setup GO ..");
	auto proxy = get_proxy_by_id(WPAS_PROXY_P2P);
	bool pass  = true;

	GError *   err  = nullptr;
	GVariant * vret = nullptr;

	auto freq = get_frequency();

	GVariantBuilder options;
	g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
	g_variant_builder_add(&options, "{sv}", "persistent", g_variant_new_boolean(false));
	if (freq)
		g_variant_builder_add(&options, "{sv}", "frequency", g_variant_new_int32(freq));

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

GVariant * WPASupplicant::gvariant_from_VE(VendorExtention & ve) {
	std::byte * bytes = nullptr;
	uint32_t    size  = ve.to_bytes(bytes, true);
	assert(bytes);

	// TODO:At maximum, 10 separate vendor extension byte arrays can be configured

	GVariantBuilder builder;
	g_variant_builder_init(&builder, G_VARIANT_TYPE("aay"));

	// the cursor
	const std::byte * ptr = ve.oui.begin();

	// write oui bytes
	g_variant_builder_add(&builder, "@ay", m_gv_new_ay(ptr, ve.oui.size()));

	// write sub bytes
	for (ptr = bytes; auto v : ve.subs) {
		g_variant_builder_add(&builder, "@ay", m_gv_new_ay(ptr, v->nbytes()));
		ptr += v->nbytes();
	}

	// release the buf
	assert(bytes + size == ptr);
	delete[] bytes;

	return g_variant_new("aay", &builder);
}

bool WPASupplicant::p2p_set_GO_VendorExtension() {
	logger->debug("set vendor extensions");

	auto ve   = VendorExtention(conf, name);
	auto v_ve = gvariant_from_VE(ve);

	// set via dbus
	auto proxy = get_proxy_by_id(WPAS_PROXY_GROUP, GO_path);
	dbus->proxy_set_property(proxy, "WPSVendorExtensions", v_ve);

	return true;
}

bool WPASupplicant::p2p_stop_GO() {
	// in case wifi is closed at the time
	if (!is_wifi_present()) {
		logger->warn("wifi not present");
		return false;
	}

	// TODO: find a way to remove the unused GO interface
	p2p_flush();
	p2p_remove_all_GO_interfaces();

	GO_path = "";
	return true;
}

bool WPASupplicant::p2p_remove_all_GO_interfaces() {
	auto proxy = get_proxy_by_id(WPAS_PROXY_MAIN);

	auto vprop = dbus->proxy_get_property(proxy, "Interfaces");
	if (!vprop) {
		logger->warn("failed to get interfaces");
		return "";
	}

	const char ** interfaces = nullptr;
	g_variant_get(vprop, "^a&o", &interfaces);

	std::string path;
	std::regex  re(IFNAME_REGEX_P2P.data());

	for (auto ptr = interfaces; *ptr; ptr++) {
		auto ifname = get_ifname(*ptr);
		if (std::regex_match(ifname, re)) {
			logger->debug("removing GO interface: {} ..", ifname);
			remove_interface(*ptr);
		}
	}

	m_gv_free(vprop);
	g_free(interfaces);

	return true;
}

bool WPASupplicant::remove_interface(SView path) {
	auto proxy = get_proxy_by_id(WPAS_PROXY_MAIN);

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

bool WPASupplicant::is_wifi_present() {
	auto path = get_obj_path();
	return path.size() > 0;
}

bool WPASupplicant::is_p2p_capable() {
	auto proxy = get_proxy_by_id(WPAS_PROXY_MAIN);

	auto vprop = dbus->proxy_get_property(proxy, "Capabilities");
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

bool WPASupplicant::p2p_set_IE() {
	logger->info("p2p set ie ..");
	auto proxy = get_proxy_by_id(WPAS_PROXY_MAIN);

	auto ie = WfdIE(conf);

	// NOTE: looks like the property want only sub element bytes
	std::byte * bytes = nullptr;
	uint32_t    size  = ie.to_bytes(bytes, true);
	if (!size) {
		logger->warn("ie to bytes failed");
		return false;
	}

	assert(bytes);
	logger->trace("ie bytes[{}]: {}", size, spdlog::to_hex(bytes, bytes + size));
	dbus->proxy_set_property(proxy, "WFDIEs", m_gv_new_ay(bytes, size));

	if (bytes)
		delete[] bytes;

	return true;
}

void WPASupplicant::p2p_reset_IE() {
	logger->info("p2p reset ie ..");
	auto proxy = get_proxy_by_id(WPAS_PROXY_MAIN);
	if (!proxy) {
		logger->warn("failed to get proxy");
		return;
	}
	dbus->proxy_set_property(proxy, "WFDIEs", m_gv_new_ay((std::byte *){}, 0));
}

bool WPASupplicant::p2p_set_config() {
	logger->info("p2p set config ..");
	auto proxy = get_proxy_by_id(WPAS_PROXY_P2P);

	// NOTE: the dev type, ref: hostapd.conf
	uint8_t dev_type[] = {0x00, 0x01, 0x00, 0x50, 0xF2, 0x04, 0x00, 0x01};
	logger->trace("dev type: {}", spdlog::to_hex(dev_type, dev_type + sizeof(dev_type)));

	auto ve   = VendorExtention(conf, name);
	auto v_ve = gvariant_from_VE(ve);

	g_autofree gchar * ve_str = g_variant_print(v_ve, true);
	logger->trace("vendor extension:\n{}: ", ve_str);

	// TODO: conf: + go_intent, ssid prefix

	GVariantBuilder options;
	g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
	g_variant_builder_add(&options, "{sv}", "DeviceName", g_variant_new_string(name.c_str()));
	g_variant_builder_add(&options, "{sv}", "PrimaryDeviceType",
	                      m_gv_new_ay(dev_type, sizeof(dev_type)));
	g_variant_builder_add(&options, "{sv}", "VendorExtension", v_ve);
	g_variant_builder_add(&options, "{sv}", "GOIntent",
	                      g_variant_new_uint32(conf->go_intent));

	if (conf->go_postfix.size())
		g_variant_builder_add(&options, "{sv}", "SsidPostfix",
		                      g_variant_new_string(conf->go_postfix.c_str()));

	// set_property wants "a{sv}" rather than "(a{sv})"
	dbus->proxy_set_property(proxy, "P2PDeviceConfig", g_variant_builder_end(&options));

	auto proxy_base = get_proxy_by_id(WPAS_PROXY_BASE);
	dbus->proxy_set_property(proxy_base, "P2pGoHe", g_variant_new_string("1"));
	dbus->proxy_set_property(proxy_base, "P2pGoHt40", g_variant_new_string("1"));
	dbus->proxy_set_property(proxy_base, "P2pGoVht", g_variant_new_string("1"));
	dbus->proxy_set_property(proxy_base, "P2pDisabled", g_variant_new_string("0"));

	return true;
}

bool WPASupplicant::p2p_find(SView mode) {
	logger->info("> p2p find ..");
	auto proxy = get_proxy_by_id(WPAS_PROXY_P2P);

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

bool WPASupplicant::p2p_listen() {
	logger->info("> p2p listen ..");
	auto proxy = get_proxy_by_id(WPAS_PROXY_P2P);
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

bool WPASupplicant::p2p_invite(SView peer_path) {
	logger->info("> p2p invite ..");
	auto proxy = get_proxy_by_id(WPAS_PROXY_P2P);
	bool pass  = true;

	GError *   err  = nullptr;
	GVariant * vret = nullptr;

	GVariantBuilder options;
	g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
	g_variant_builder_add(&options, "{sv}", "peer", g_variant_new_string(peer_path.data()));

	vret = g_dbus_proxy_call_sync(proxy, "Connect", g_variant_new("(a{sv})", &options),
	                              G_DBUS_CALL_FLAGS_NONE, -1, cancellable, &err);
	if (err) {
		logger->error("p2p invite {}: {}", peer_path, err->message);
		pass = false;
		g_error_free(err);
	}

	m_gv_free(vret);

	return pass;
}

bool WPASupplicant::p2p_connect(SView peer_path) {
	logger->info("> p2p connect ..");
	auto proxy = get_proxy_by_id(WPAS_PROXY_P2P);
	bool pass  = true;

	GError *   err  = nullptr;
	GVariant * vret = nullptr;

	// TODO: find peer by name, test empty pin
	GVariantBuilder options;
	g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
	g_variant_builder_add(&options, "{sv}", "peer",
	                      g_variant_new_object_path(peer_path.data()));
	g_variant_builder_add(&options, "{sv}", "go_intent",
	                      g_variant_new_int32(conf->go_intent));
	g_variant_builder_add(&options, "{sv}", "wps_method",
	                      g_variant_new_string(conf->wps_method.c_str()));

	// PIN: wps_pin_request > conf->wps_pin > random
	if (wps_pin_request.size() == 0 && conf->wps_pin.size() > 0)
		wps_pin_request = conf->wps_pin;
	if (wps_pin_request.size() > 0)
		g_variant_builder_add(&options, "{sv}", "pin",
		                      g_variant_new_string(wps_pin_request.c_str()));

	vret = g_dbus_proxy_call_sync(proxy, "Connect", g_variant_new("(a{sv})", &options),
	                              G_DBUS_CALL_FLAGS_NONE, -1, cancellable, &err);
	if (err) {
		logger->error("p2p connect {}: {}", peer_path, err->message);
		pass = false;
		g_error_free(err);
	}

	if (vret) {
		char * pin = nullptr;
		g_variant_get(vret, "(&s)", &pin);
		if (wps_pin_request.size() == 0) {
			logger->info("connect: generated pin: {}", pin);
			wps_pin_request = pin;
		}

		p2p_start_WPS(wps_pin_request, WPS_MODE_PIN);

		// wps_pin_request only comes from PD, reset to avoid interference
		wps_pin_request = "";
	}

	m_gv_free(vret);

	return pass;
}

bool WPASupplicant::p2p_disconnect() {
	logger->info("> p2p disconnect ..");
	auto proxy = get_proxy_by_id(WPAS_PROXY_P2P);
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

bool WPASupplicant::p2p_flush() {
	auto proxy = get_proxy_by_id(WPAS_PROXY_P2P);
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

bool WPASupplicant::notify_pin(SView pin, SView peer) {
	auto summary = "Mirocast PIN:";
	auto body    = fmt::format("PIN code: <b>{}</b>", pin);
	if (peer.size() > 0)
		body += fmt::format("\nPeer: {}", peer);

	std::vector<SView>          actions;
	std::map<SView, GVariant *> hints = {
		{"urgency",  g_variant_new_byte(0x02)      }, // Critical, no auto hide
		{"category", g_variant_new_string("device")},
	};

	if (notification_id) {
		logger->debug("remove exist notification ..");
		g_source_remove(notification_source);
		notification_source = 0;

		dbus->notify_close(notification_id);
		notification_id = 0;
	}

	// the notification comes from PD, set wps_pin_request for p2p_connect on go_neg_request
	wps_pin_request = pin;

	// save the notification id
	notification_id =
		dbus->notify(body, summary, PRJ_NAME, PRJ_NOTIFY_ICON, 0, actions, hints, 0);

	notification_source = g_timeout_add_seconds(
		TIMEOUT_NOTIFY_PIN_MS / 1000,
		[](void * data) {
			auto wpas = (WPASupplicant *)data;
			wpas->logger->debug("close PIN notification on timeout");
			if (wpas->notification_id) {
				wpas->dbus->notify_close(wpas->notification_id);
				wpas->notification_id = 0;
			}
			wpas->notification_source = 0;
			return G_SOURCE_REMOVE;
		},
		this);

	return true;
}

bool WPASupplicant::notify_connected(SView peer) {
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
	dbus->notify(body, summary, PRJ_NAME, PRJ_NOTIFY_ICON, notification_id, actions, hints,
	             TIMEOUT_NOTIFY_MSG_MS);

	g_source_remove(notification_source);
	notification_source = 0;
	notification_id     = 0;

	return true;
}

bool WPASupplicant::notify_closed(SView peer) { return true; }

bool WPASupplicant::run_dhcp_on_interface(SView ifname) {
	logger->info("run dhcp server on: {}", ifname);
	// TODO: run dhcp server
	return true;
}
