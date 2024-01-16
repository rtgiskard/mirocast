#include <regex>
#include <fmt/core.h>
#include <spdlog/fmt/bin_to_hex.h>
#include <string>

#include "const.h"
#include "utils.h"
#include "utils_gio.h"
#include "wpas.h"
#include "wfd_p2p.h"
#include "wfd_peer.h"

WPASupplicant::WPASupplicant(P2PSettings * conf, SView device_name, DbusUtils * dbus)
	: conf(conf), device_name(device_name), dbus(dbus) {
	logger = spdlog::default_logger()->clone("wpas");

	if (!cancellable)
		cancellable = g_cancellable_new();

	if (!this->dbus) {
		this->dbus = new DbusUtils();
		this->dbus->init();
	}
}

WPASupplicant::~WPASupplicant() {
	reset_p2p();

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

	// following test may require the interface be present
	if (!base_opath.size())
		return false;

	logger->info("--------");
	logger->info("wifi p2p interface present: {}", true);
	logger->info("wifi capability: {}", is_p2p_capable());
	logger->info("wifi object path: {}", base_opath);
	logger->info("wifi interface name: {}", get_ifname(base_opath));
	logger->info("wifi freq: {} MHz", get_frequency());
	logger->info("hostname: {}", dbus->get_hostname());
	logger->info("dhcp utils: {}", get_util_path("dhcp_utils.sh"));
	logger->info("--------");

	return true;
}

void WPASupplicant::p2p_setup_routine() {
	logger->debug("- p2p setup routine ..");

	// setup config
	p2p_set_IE();
	p2p_set_config();

	// p2p_find(); // find required by extended listen to make it discoverable

	p2p_listen();
}

bool WPASupplicant::setup_p2p() {
	logger->info("setup p2p ..");

	hack_on_setup();

	p2p_setup_routine();
	attach_signals();

	return true;
}

GDBusProxy * WPASupplicant::get_proxy_by_id(WpasProxyID id, SView path) {
	// TODO: cache the stable proxy?

	std::string obj_path;

	switch (id) {
	case WPAS_PROXY_MAIN:
		return dbus->get_proxy(WPAS_DBUS_NAME, WPAS_DBUS_PATH, WPAS_DBUS_IF);

	case WPAS_PROXY_WIFI:
		obj_path = path.size() > 0 ? path : get_obj_path();
		return dbus->get_proxy(WPAS_DBUS_NAME, obj_path.c_str(), WPAS_DBUS_IF_WIFI);

	case WPAS_PROXY_P2P:
		obj_path = path.size() > 0 ? path : get_obj_path();
		return dbus->get_proxy(WPAS_DBUS_NAME, obj_path.c_str(), WPAS_DBUS_IF_P2P);

	case WPAS_PROXY_WPS:
		obj_path = path.size() > 0 ? path : get_obj_path();
		return dbus->get_proxy(WPAS_DBUS_NAME, obj_path.c_str(), WPAS_DBUS_IF_WPS);

	case WPAS_PROXY_PEER:
		return dbus->get_proxy(WPAS_DBUS_NAME, m_cs(path), WPAS_DBUS_IF_PEER);

	case WPAS_PROXY_GROUP:
		return dbus->get_proxy(WPAS_DBUS_NAME, m_cs(path), WPAS_DBUS_IF_GROUP);

	default:
		return nullptr;
	}
}

bool WPASupplicant::wpas_dbus_call(SView cmd, GVariant * v, WpasProxyID id) {
	// clang-format off
	auto msg = std::unordered_map<WpasProxyID, SView>{
		{WPAS_PROXY_MAIN,  "main" },
		{WPAS_PROXY_WIFI,  "wifi" },
		{WPAS_PROXY_P2P,   "p2p"  },
		{WPAS_PROXY_WPS,   "wps"  },
		{WPAS_PROXY_PEER,  "peer" },
		{WPAS_PROXY_GROUP, "group"},
		// clang-format on
	}[id];

	logger->info("> {}: {} ..", msg, cmd);
	auto proxy = get_proxy_by_id(id);

	GError *   err  = nullptr;
	GVariant * vret = nullptr;

	vret = g_dbus_proxy_call_sync(proxy, m_cs(cmd), v ?: g_variant_new("()"),
	                              G_DBUS_CALL_FLAGS_NONE, -1, cancellable, &err);
	if (err) {
		logger->error("{}: {}: {}", msg, cmd, err->message);
		g_error_free(err);
		return false;
	}

	m_gv_free(vret);
	return true;
}

bool WPASupplicant::wpas_cli_run(SView cmd) {
	// TODO: try to avoid this, use dbus api if possible
	logger->debug("> cli: {}", cmd);
	return m_gsub_call(fmt::format("sudo wpa_cli {}", cmd));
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

	// NOTE: when group is on, the returned path may not be present

	std::string path, ifname;
	std::regex  re(m_cs(name_regex));

	// use provided p2p.ifname, with default as fallback
	if (conf->ifname.size())
		re = conf->ifname;

	for (auto ptr = interfaces; *ptr; ptr++) {
		// check in p2p map first, for p2p GO interface
		if (go_info.path_to_ifname.contains(*ptr))
			ifname = go_info.path_to_ifname[*ptr];
		else
			ifname = get_ifname(*ptr);

		// TODO: use the first match
		if (std::regex_match(ifname, re)) {
			path = *ptr;
			break;
		}
	}

	m_gv_free(vprop);
	g_free(interfaces);

	return path;
}

bool WPASupplicant::hack_on_setup() {
	if (!conf->enable_hack)
		return false;

	logger->debug("- hack on setup ..");

	// detach p2p interface from NM, manage it via dbus
	manage_p2p_from_NM();

	// this seem to be auto set by the driver: ax200
	wpas_cli_run("set wifi_display 1");

	// avoid invitation request from windows
	wpas_cli_run("set update_config 1");
	wpas_cli_run("set p2p_cli_probe 1");
	wpas_cli_run("set persistent_reconnect 1");

	return true;
}

bool WPASupplicant::hack_on_reset() {
	if (!conf->enable_hack)
		return false;

	logger->debug("- hack on reset ..");

	wpas_cli_run("set wifi_display 0");
	wpas_cli_run("set persistent_reconnect 0");
	wpas_cli_run("set p2p_cli_probe 0");
	wpas_cli_run("set update_config 0");

	// TODO: found no way to remove GO directly, hack:
	// . p2p_group_remove (may work)
	// . do it by toggle NM managed flag (may work)
	// . restart wpa_supplicant service (may work)
	// . rfkill block-unblock wifi, may trigger wifi reset

	// TODO: reset wifi with rfkill:
	//	1. trigger reset of the driver for ath10k_pci(QCA9377 802.11ac),
	//		which resolve the issue of listen state
	// m_gsub_call("rfkill block wifi");
	// m_gloop_wait(500);
	// m_gsub_call("rfkill unblock wifi");

	// recover the p2p interface managed state
	if (p2p_nm_managed_toggled)
		manage_p2p_with_NM();

	return true;
}

bool WPASupplicant::manage_p2p_from_NM() {
	if (!conf->ifname.size())
		return false;

	logger->info("manage wifi from NM ..");

	if (wfd_p2p->is_nm_wifi_managed(conf->ifname)) {
		wfd_p2p->nm_set_wifi_managed(conf->ifname, false);

		// record the toggled state
		p2p_nm_managed_toggled = !p2p_nm_managed_toggled;

		// TODO: delay 1s after set unmanaged
		m_gloop_wait(1000);

		// create the dbus interface on fresh unmanaged
		return create_interface(conf->ifname);
	}

	return true;
}

bool WPASupplicant::manage_p2p_with_NM() {
	if (!conf->ifname.size())
		return false;

	logger->info("manage wifi with NM ..");

	// set wifi managed on reset
	if (!wfd_p2p->is_nm_wifi_managed(conf->ifname)) {
		logger->debug("set managed: {} ..", conf->ifname);
		wfd_p2p->nm_set_wifi_managed(conf->ifname, true);
		p2p_nm_managed_toggled = !p2p_nm_managed_toggled;
	}

	return true;
}

std::string WPASupplicant::get_ifname(SView path) {
	auto proxy = get_proxy_by_id(WPAS_PROXY_WIFI, path);
	auto vprop = dbus->proxy_get_property(proxy, "Ifname");
	if (!vprop) {
		logger->warn("failed to get ifname of '{}'", path);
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
		logger->warn("failed to get peer name: '{}'", path);
		return "<>";
	}

	auto name = m_gv_get_string(vprop);
	m_gv_free(vprop);

	return name;
}

guint32 WPASupplicant::get_peer_port(SView path) {

	auto proxy = get_proxy_by_id(WPAS_PROXY_PEER, path);
	auto vprop = dbus->proxy_get_property(proxy, "IEs");
	if (!vprop) {
		logger->warn("failed to get peer IEs: {}", path);
		return 0;
	}

	gsize len = 0;
	auto  IEs = (guint8 *)g_variant_get_fixed_array(vprop, &len, 1);

	if (len == 0) {
		logger->warn("peer has empty IEs: {}", path);
		return 0;
	}

	// in case error on read size
	if (len < 3) {
		logger->warn("get invalid IEs: {}", path);
		return 0;
	}

	// parse rtsp tcp port from IEs
	for (gsize i = 0; i < len;) {
		uint16_t size = 0;
		buf_read_num_from_BE((std::byte *)IEs + 1, &size);

		if (i + 3 + size > len)
			break;

		// return on WFD Device Information Subelement
		if (IEs[i] == 0x00) {
			if (size != 6)
				break;

			// parse port
			return (IEs[i + 5] << 8) | IEs[i + 6];
		}

		// skip other subelement if present
		i += 3 + size;
	}

	logger->warn("get invalid IEs: {}", path);

	return 0;
}

guint32 WPASupplicant::get_frequency() {
	auto proxy = get_proxy_by_id(WPAS_PROXY_WIFI);

	GError *   err  = nullptr;
	GVariant * vret = nullptr;

	vret = g_dbus_proxy_call_sync(proxy, "SignalPoll", g_variant_new("()"),
	                              G_DBUS_CALL_FLAGS_NONE, -1, cancellable, &err);
	if (err) {
		logger->error("get frequency: {}", err->message);
		g_error_free(err);
		return 0;
	}

	GVariant * v = nullptr;
	g_variant_get(vret, "(v)", &v);

	guint32 freq = 0;
	g_variant_lookup(v, "frequency", "u", &freq);

	m_gv_free(v);
	m_gv_free(vret);

	return freq;
}

bool WPASupplicant::p2p_start_WPS(WPSMode mode, SView info) {

	// NOTE: does not seems to be necessary, handled by the state machine?

	GVariantBuilder options;
	g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
	g_variant_builder_add(&options, "{sv}", "Role", g_variant_new_string("registrar"));

	if (mode == WPS_MODE_PIN) {
		g_variant_builder_add(&options, "{sv}", "Type", g_variant_new_string("pin"));
		g_variant_builder_add(&options, "{sv}", "Pin", g_variant_new_string(m_cs(info)));
	} else if (mode == WPS_MODE_PBC) {
		g_variant_builder_add(&options, "{sv}", "Type", g_variant_new_string("pbc"));

		// convert info back to mac
		if (info.size() > 0) {
			MAC mac;
			WfdPeerManager::mac_from_hex(info, mac);
			g_variant_builder_add(&options, "{sv}", "P2PDeviceAddress",
			                      m_gv_new_ay(mac.cbegin(), mac.size()));
		}

		// so long as it's registrar, Pin is required
		g_variant_builder_add(&options, "{sv}", "Pin", g_variant_new_string(""));

	} else {
		logger->error("unsupport WPS type: {}", (int)mode);
		return false;
	}

	auto ret = wpas_dbus_call("Start", g_variant_new("(a{sv})", &options), WPAS_PROXY_WPS);
	if (!ret)
		return false;

	// TODO: WPS operation logic
	// . cancel WPS seems to reset the interface
	// . verify start on started WPS
	if (false) {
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

	return true;
}

bool WPASupplicant::p2p_cancel_WPS() {
	return wpas_dbus_call("Cancel", nullptr, WPAS_PROXY_WPS);
}

bool WPASupplicant::p2p_setup_GO() {
	logger->info("p2p setup GO ..");

	// NOTE: create GO device manually. not found any stable way to remove the GO
	// created by this. `p2p_group_remove` is not likely to work for this.

	// use current wifi channel
	auto freq = get_frequency();

	GVariantBuilder options;
	g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
	g_variant_builder_add(&options, "{sv}", "persistent", g_variant_new_boolean(false));
	if (freq)
		g_variant_builder_add(&options, "{sv}", "frequency", g_variant_new_int32(freq));

	return wpas_dbus_call("GroupAdd", g_variant_new("(a{sv})", &options), WPAS_PROXY_P2P);
}

GVariant * WPASupplicant::gvariant_from_VE(VendorExtention & ve) {
	std::byte * bytes = nullptr;
	uint32_t    size  = ve.to_bytes(bytes, true);
	assert(bytes);

	// TODO: At maximum 10 separate vendor extensions can be configured
	// what is a valid VE variant? oui and sub attrs as independent 'ay'?

	GVariantBuilder builder;
	g_variant_builder_init(&builder, G_VARIANT_TYPE("aay"));

	// write oui bytes
	g_variant_builder_add(&builder, "@ay", m_gv_new_ay(ve.oui.cbegin(), ve.oui.size()));

	// the cursor
	const std::byte * ptr = bytes;

	// write sub bytes
	for (auto v : ve.subs) {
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

	auto ve   = VendorExtention(conf, device_name);
	auto v_ve = gvariant_from_VE(ve);

	// set via dbus
	auto proxy = get_proxy_by_id(WPAS_PROXY_GROUP, go_info.path_group);
	dbus->proxy_set_property(proxy, "WPSVendorExtensions", v_ve);

	return true;
}

bool WPASupplicant::reset_p2p() {
	// clear peers info
	peer_mgr.reset();

	// in case wifi is closed at the time
	if (!is_p2p_interface_present()) {
		logger->warn("p2p interface not present");
		return false;
	}

	p2p_reset_IE();
	p2p_reset_config();

	p2p_flush();
	p2p_remove_GO();

	hack_on_reset();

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

bool WPASupplicant::create_interface(SView ifname) {
	// create wifi interface for wpas dbus api

	GVariantBuilder options;
	g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
	g_variant_builder_add(&options, "{sv}", "Ifname", g_variant_new_string(m_cs(ifname)));

	return wpas_dbus_call("CreateInterface", g_variant_new("(a{sv})", &options),
	                      WPAS_PROXY_MAIN);
}

bool WPASupplicant::remove_interface(SView path) {
	return wpas_dbus_call("RemoveInterface", g_variant_new("(o)", m_cs(path)),
	                      WPAS_PROXY_MAIN);
}

bool WPASupplicant::is_p2p_interface_present() {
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

void WPASupplicant::p2p_reset_config() {
	logger->info("p2p reset P2PDeviceConfig ..");
	auto proxy = get_proxy_by_id(WPAS_PROXY_P2P);
	if (!proxy) {
		logger->warn("failed to get proxy");
		return;
	}

	std::array<uint8_t, 8> dev_type = {0};

	// empty ve
	GVariantBuilder builder;
	g_variant_builder_init(&builder, G_VARIANT_TYPE("aay"));

	GVariantBuilder options;
	g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
	g_variant_builder_add(&options, "{sv}", "DeviceName", g_variant_new_string(""));
	g_variant_builder_add(&options, "{sv}", "PrimaryDeviceType",
	                      m_gv_new_ay(dev_type.cbegin(), dev_type.size()));
	g_variant_builder_add(&options, "{sv}", "VendorExtension",
	                      g_variant_new("aay", &builder));
	g_variant_builder_add(&options, "{sv}", "SsidPostfix", g_variant_new_string(""));

	dbus->proxy_set_property(proxy, "P2PDeviceConfig", g_variant_builder_end(&options));
}

bool WPASupplicant::p2p_set_config() {
	logger->info("p2p set config ..");
	auto proxy = get_proxy_by_id(WPAS_PROXY_P2P);

	// NOTE: the dev type, ref: hostapd.conf
	uint8_t dev_type[] = {0x00, 0x01, 0x00, 0x50, 0xF2, 0x04, 0x00, 0x01};
	logger->trace("dev type: {}", spdlog::to_hex(dev_type, dev_type + sizeof(dev_type)));

	auto ve   = VendorExtention(conf, device_name);
	auto v_ve = gvariant_from_VE(ve);

	g_autofree gchar * ve_str = g_variant_print(v_ve, true);
	logger->trace("vendor extension:\n{}: ", ve_str);

	GVariantBuilder options;
	g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
	g_variant_builder_add(&options, "{sv}", "DeviceName",
	                      g_variant_new_string(device_name.c_str()));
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

	auto proxy_base = get_proxy_by_id(WPAS_PROXY_WIFI);
	dbus->proxy_set_property(proxy_base, "P2pGoHe", g_variant_new_string("1"));
	dbus->proxy_set_property(proxy_base, "P2pGoHt40", g_variant_new_string("1"));
	dbus->proxy_set_property(proxy_base, "P2pGoVht", g_variant_new_string("1"));
	dbus->proxy_set_property(proxy_base, "P2pDisabled", g_variant_new_string("0"));

	// TODO: independent of P2PDeviceConfig?
	dbus->proxy_set_property(proxy_base, "P2pGoIntent",
	                         g_variant_new_string(std::to_string(conf->go_intent).c_str()));

	auto proxy_wps = get_proxy_by_id(WPAS_PROXY_WPS);
	auto config_method =
		conf->wps_method == "pin" ? "virtual_display" : "virtual_push_button";
	dbus->proxy_set_property(proxy_wps, "ConfigMethods", g_variant_new_string(config_method));
	dbus->proxy_set_property(proxy_wps, "ProcessCredentials", g_variant_new_boolean(true));

	return true;
}

bool WPASupplicant::p2p_find(SView mode) {

	GVariantBuilder options;
	g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
	g_variant_builder_add(&options, "{sv}", "DiscoveryType",
	                      g_variant_new_string(m_cs(mode)));

	return wpas_dbus_call("Find", g_variant_new("(a{sv})", &options), WPAS_PROXY_P2P);
}

bool WPASupplicant::p2p_listen() {

	// listen without timeout
	return wpas_dbus_call("Listen", g_variant_new("(i)", 0), WPAS_PROXY_P2P);

	// NOTE: extended listen seems to rely on p2p_find for it to be discoverable
	// once FindStopped, it might not be available
	/*
	GVariantBuilder options;
	g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
	g_variant_builder_add(&options, "{sv}", "period", g_variant_new_int32(30000));
	g_variant_builder_add(&options, "{sv}", "interval", g_variant_new_int32(40000));

	return wpas_dbus_call("ExtendedListen", g_variant_new("(a{sv})", &options),
	                      WPAS_PROXY_P2P);
	*/
}

bool WPASupplicant::p2p_invite(SView peer_path) {

	GVariantBuilder options;
	g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
	g_variant_builder_add(&options, "{sv}", "peer",
	                      g_variant_new_object_path(m_cs(peer_path)));

	// TODO: Invite: GDBus.Error:fi.w1.wpa_supplicant1.UnknownError:
	// Failed to join to an active group

	return wpas_dbus_call("Invite", g_variant_new("(a{sv})", &options), WPAS_PROXY_P2P);
}

bool WPASupplicant::p2p_connect(SView peer_path) {
	logger->info("> p2p connect ..");
	auto proxy = get_proxy_by_id(WPAS_PROXY_P2P);

	GError *   err  = nullptr;
	GVariant * vret = nullptr;

	// TODO: find peer by name, test empty pin
	GVariantBuilder options;
	g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
	g_variant_builder_add(&options, "{sv}", "peer",
	                      g_variant_new_object_path(m_cs(peer_path)));
	g_variant_builder_add(&options, "{sv}", "go_intent",
	                      g_variant_new_int32(conf->go_intent));
	g_variant_builder_add(&options, "{sv}", "wps_method",
	                      g_variant_new_string(conf->wps_method.c_str()));

	// join existing Group if possible
	if (go_info.role != GroupRole_NULL)
		g_variant_builder_add(&options, "{sv}", "join", g_variant_new_boolean(true));
	else if (conf->go_freq) // provide freq if present
		g_variant_builder_add(&options, "{sv}", "frequency",
		                      g_variant_new_int32(conf->go_freq));

	// default to PBC
	auto wps_mode = WPS_MODE_PBC;
	if (conf->wps_method == "pin")
		wps_mode = WPS_MODE_PIN;

	if (wps_mode == WPS_MODE_PIN) {
		// PIN: wps_pin_request > conf->wps_pin > random
		if (wps_pin_request.size() == 0 && conf->wps_pin.size() > 0)
			wps_pin_request = conf->wps_pin;
		if (wps_pin_request.size() > 0)
			g_variant_builder_add(&options, "{sv}", "pin",
			                      g_variant_new_string(wps_pin_request.c_str()));
	}

	vret = g_dbus_proxy_call_sync(proxy, "Connect", g_variant_new("(a{sv})", &options),
	                              G_DBUS_CALL_FLAGS_NONE, -1, cancellable, &err);
	if (err) {
		logger->error("p2p connect {}: {}", peer_path, err->message);
		g_error_free(err);
		return false;
	}

	// TODO: does not seems to require WPS, maybe handled by the State Machine

	if (vret) {
		if (wps_mode == WPS_MODE_PIN) {
			char * pin = nullptr;
			g_variant_get(vret, "(&s)", &pin);
			if (wps_pin_request.size() == 0) {
				logger->info("connect: generated pin: {}", pin);
				wps_pin_request = pin;
			}

			// p2p_start_WPS(wps_mode, wps_pin_request);
		} else if (wps_mode == WPS_MODE_PBC) {
			MAC mac;
			WfdPeerManager::parse_obj_path(peer_path, mac);
			// p2p_start_WPS(wps_mode, WfdPeerManager::hex_of_mac(mac));
		}

		// wps_pin_request only comes from PD, reset to avoid interference
		wps_pin_request.clear();
	}

	m_gv_free(vret);

	return true;
}

bool WPASupplicant::p2p_stop_find() {
	return wpas_dbus_call("StopFind", nullptr, WPAS_PROXY_P2P);
}

bool WPASupplicant::p2p_disconnect() {
	return wpas_dbus_call("Disconnect", nullptr, WPAS_PROXY_P2P);
}

bool WPASupplicant::p2p_flush() {
	return wpas_dbus_call("Flush", nullptr, WPAS_PROXY_P2P);
}

bool WPASupplicant::notify_pin(SView pin, SView peer) {
	auto summary = "Mirocast PIN:";
	auto body    = fmt::format("PIN code: <b>{}</b>", pin);
	if (peer.size() > 0)
		body += fmt::format("\nPeer: {}", peer);

	std::vector<SView>                    actions;
	std::unordered_map<SView, GVariant *> hints = {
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

	std::vector<SView>                    actions;
	std::unordered_map<SView, GVariant *> hints = {
		{"urgency",   g_variant_new_byte(0x01)      },
		{"category",  g_variant_new_string("device")},
		{"transient", g_variant_new_boolean(true)   },
	};

	logger->debug("notify: {} {}", summary, body);
	dbus->notify(body, summary, PRJ_NAME, PRJ_NOTIFY_ICON, notification_id, actions, hints,
	             TIMEOUT_NOTIFY_MSG_MS);

	g_source_remove(notification_source);
	notification_source = 0;
	notification_id     = 0;

	return true;
}

bool WPASupplicant::notify_closed(SView peer) {
	return true;
}

bool WPASupplicant::run_dhcp_on_interface(SView ifname) {
	logger->info("run dhcp server on: {}", ifname);

	// TODO: run dhcp server with random subnet
	auto script = get_util_path("dhcp_utils.sh");
	m_gsub_call(fmt::format("sudo {} run {}", script, ifname));

	return true;
}

bool WPASupplicant::p2p_remove_GO() {

	if (go_info.role != GroupRole_NULL) {
		if (go_info.path_to_ifname.contains(go_info.path_if)) {
			auto ifname = go_info.path_to_ifname[go_info.path_if];
			logger->info("remove group: {}", ifname);

			// TODO: this may fail for manually created Group,
			// but seems to be ok for the auto created Group by p2p_connect
			wpas_cli_run(fmt::format("p2p_group_remove {}", ifname));
		} else {
			logger->info("reset group: {}", conf->ifname);
			// TODO: reset the GO stage for usb wifi adaptor interface
			p2p_disconnect(); // does not work for internal PCI wifi adaptor
		}

		if (go_info.role == GroupRole_GO) {
			stop_dhcp_server();

			// TODO: is this enough? or do I need to disconnect?
			auto proxy_group = get_proxy_by_id(WPAS_PROXY_GROUP, go_info.path_group);
			g_signal_handlers_disconnect_by_data(proxy_group, this);
		}
	}

	if (go_info.watchdog_id) {
		g_source_remove(go_info.watchdog_id);
		go_info.watchdog_id = 0;
	}

	go_info.nego_lock = false;
	go_info.role      = GroupRole_NULL;
	go_info.path_if.clear();
	go_info.path_group.clear();
	go_info.path_peer.clear();

	return true;
}

bool WPASupplicant::stop_dhcp_server() {
	logger->info("stop dhcp server ..");

	auto script = get_util_path("dhcp_utils.sh");
	m_gsub_call(fmt::format("sudo {} stop", script));

	return true;
}

bool WPASupplicant::get_peer_rtsp_conn_info(std::string peer_path, std::string & addr,
                                            int & port) {
	logger->info("get peer rtsp conn info");

	// get tcp port from WFD IE
	port = get_peer_port(peer_path);

	// get peer ip by mac addr
	for (uint i = 0; i < IP_CHECK_DHCP_TIMEOUT_SECOND; i++) {
		m_gloop_wait(1000);

		// get peer ifaddr from peer_mgr
		MAC mac;
		WfdPeerManager::parse_obj_path(peer_path, mac);
		auto p = peer_mgr.get(mac);
		if (!p) {
			logger->error("peer not find in manager");
			return false;
		}

		// use ifaddr with addr as fallback
		if (WfdPeerManager::is_mac_null(p->ifaddr))
			logger->warn("peer has invalid ifaddr, fallback to addr");
		else
			mac = p->ifaddr;

		auto mac_str = WfdPeerManager::hex_of_mac(mac, true);

		// TODO: what if peer disconnect during the check
		logger->debug("check ip for mac: {}, ({})", mac_str, i);
		addr = get_ip_with_mac_from_leasefile(mac_str, DHCP_LEASE);

		if (addr.size() > 0)
			return true;
	}

	return false;
}
