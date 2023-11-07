#include <spdlog/fmt/bin_to_hex.h>

#include "wfd_p2p.h"

WfdP2P::WfdP2P() {
	logger = spdlog::default_logger()->clone("wfd_p2p");

	state = WFD_P2P_NULL;
}

WfdP2P::~WfdP2P() {
	if (cancellable) {
		if (!g_cancellable_is_cancelled(cancellable))
			g_cancellable_cancel(cancellable);

		g_object_unref(cancellable);
		cancellable = nullptr;
	}

	// free the scanned mac addrs
	for (auto mac : conf.bssids)
		delete[] mac;
	for (auto mac : conf.macaddrs)
		delete[] mac;

	if (wloop)
		g_object_unref(wloop);

	if (wpas)
		delete wpas;
}

void WfdP2P::load_settings(const ServiceSettings * settings) {
	conf.name = settings->name;

	conf.throughput = 1000;
}

bool WfdP2P::init(const ServiceSettings * settings) {
	logger->debug("init ..");

	// update conf with the service settings
	load_settings(settings);

	if (state != WFD_P2P_NULL) {
		logger->warn("already init");
		return false;
	}

	if (!cancellable)
		cancellable = g_cancellable_new();

	// create a nested mainloop with same context to wait until finished
	wloop = g_main_loop_new(nullptr, false);

	nm_client_new_async(
		cancellable,
		[](GObject * s, GAsyncResult * r, gpointer d) {
			auto wfd_p2p = (WfdP2P *)d;
			auto logger  = wfd_p2p->logger;

			// exit the nested loop
			g_main_loop_quit(wfd_p2p->wloop);

			GError * error  = nullptr;
			wfd_p2p->nm_cli = nm_client_new_finish(r, &error);
			if (error) {
				wfd_p2p->logger->error("failed to init nm client: {}", error->message);
				g_error_free(error);
				return;
			}

			if (!nm_client_get_nm_running(wfd_p2p->nm_cli)) {
				logger->error("nm daemon not running");
				return;
			}

			logger->debug("nm client initialized");
			wfd_p2p->state = WFD_P2P_READY;
		},
		this);

	// wait nm_client_new_async() to be finished
	g_main_loop_run(wloop);

	// cleanup
	g_main_loop_unref(wloop);
	wloop = nullptr;

	// setup wpas after nm client
	if (!wpas)
		wpas = new WPASupplicant();

	return true;
}

void WfdP2P::nm_scan_devices() {
	assert(state != WFD_P2P_NULL);

	dev_wifi.clear();
	dev_p2p.clear();
	dev_eth.clear();

	int ct_misc = 0;

	auto devices = nm_client_get_devices(nm_cli);
	for (uint i = 0; i < devices->len; i++) {
		auto device = (NMDevice *)devices->pdata[i];

		switch (nm_device_get_device_type(device)) {
		case NM_DEVICE_TYPE_ETHERNET:
			dev_eth.push_back((NMDeviceEthernet *)device);
			break;
		case NM_DEVICE_TYPE_WIFI:
			dev_wifi.push_back((NMDeviceWifi *)device);
			break;
		case NM_DEVICE_TYPE_WIFI_P2P:
			dev_p2p.push_back((NMDeviceWifiP2P *)device);
			break;
		default:
			ct_misc++;
			break;
		}
	}

	logger->debug("nm scanned: eth: {}, wifi: {}, p2p: {}, misc: {}", dev_eth.size(),
	              dev_wifi.size(), dev_p2p.size(), ct_misc);
}

bool WfdP2P::scan() {
	wpas->p2p_find();
	return true;
}

bool WfdP2P::connect(SView name) {
	if (state == WFD_P2P_READY && wpas->p2p_connect(name)) {
		state = WFD_P2P_CONNECTED;
		return true;
	}

	return false;
}

bool WfdP2P::disconnect() { return wpas->p2p_disconnect(); }

bool WfdP2P::start() {
	if (state != WFD_P2P_READY) {
		logger->warn("state not ready");
		return false;
	}

	if (!nm_client_wireless_get_enabled(nm_cli)) {
		logger->warn("wireless not enabled");
		return false;
	}

	if (!check_and_update_conf()) {
		logger->warn("failed to check and update p2p dev config");
		return false;
	}

	// scan to get a fresh device list
	nm_scan_devices();

	// TODO: setup wifi p2p with NM or wpas
	nm_setup_p2p();   // this only log info at the time
	wpas_setup_p2p(); // do the real jobs

	return true;
}

bool WfdP2P::stop() {
	if (state == WFD_P2P_CONNECTED)
		disconnect();

	// TODO: reset IE: check proxy first
	wpas->p2p_reset_IE();

	return true;
}

bool WfdP2P::check_wifi_devices() {
	bool p2p_yes = false;

	for (auto wdev : dev_wifi) {
		auto caps = nm_device_wifi_get_capabilities(wdev);
		if (caps & (NM_WIFI_DEVICE_CAP_ADHOC | NM_WIFI_DEVICE_CAP_MESH)) {
			logger->debug("wdev {}: mac: {}, managed: {}",
			              nm_device_get_iface((NMDevice *)wdev),
			              nm_device_get_hw_address((NMDevice *)wdev),
			              nm_device_get_managed((NMDevice *)wdev));

			auto ap = nm_device_wifi_get_active_access_point(wdev);
			if (ap) {
				// get ssid, share of libnm internal object
				GBytes * ssid_bytes = nm_access_point_get_ssid(ap);
				gsize    size       = 0;
				auto     ssid_ptr   = g_bytes_get_data(ssid_bytes, &size);

				g_autofree char * ssid = nm_utils_ssid_to_utf8((const guint8 *)ssid_ptr,
				                                               g_bytes_get_size(ssid_bytes));

				// get kmgmt
				auto aconn = nm_device_get_active_connection((NMDevice *)wdev);
				auto conn  = nm_active_connection_get_connection(aconn);
				auto wsec = nm_connection_get_setting_wireless_security((NMConnection *)conn);
				g_autofree const char * kmgmt =
					nm_setting_wireless_security_get_key_mgmt(wsec);

				logger->debug("connected ap: {}, {}, {}, {} MHz, {} Mbps", ssid,
				              nm_access_point_get_bssid(ap), kmgmt,
				              nm_access_point_get_frequency(ap),
				              nm_access_point_get_max_bitrate(ap) / 1000);
			}

			p2p_yes = true;
		} else {
			logger->warn("wdev caps: {} no support for P2P",
			             nm_device_get_iface((NMDevice *)wdev));
		}
	}

	if (p2p_yes)
		return true;

	if (dev_p2p.size() > 0)
		return true;

	return false;
}

std::vector<std::byte *> WfdP2P::get_active_wifi_bssids() {
	// TODO: the ap macs for MICE
	std::vector<std::byte *> bssids;

	for (auto wdev : dev_wifi) {
		auto ap = nm_device_wifi_get_active_access_point(wdev);
		if (ap) {
			auto bssid = nm_access_point_get_bssid(ap);
			auto buf   = new std::byte[MAC_SIZE];
			nm_utils_hwaddr_aton(bssid, buf, MAC_SIZE);
			bssids.push_back(buf);
		}
	}

	return bssids;
}

std::vector<std::byte *> WfdP2P::get_active_wifi_macaddrs() {
	// TODO: alternative local wifi macs
	std::vector<std::byte *> macaddrs;

	for (auto wdev : dev_wifi) {
		auto aconn = nm_device_get_active_connection((NMDevice *)wdev);
		if (aconn) {
			auto mac = nm_device_get_hw_address((NMDevice *)wdev);
			auto buf = new std::byte[MAC_SIZE];
			nm_utils_hwaddr_aton(mac, buf, MAC_SIZE);
			macaddrs.push_back(buf);
		}
	}

	return macaddrs;
}

std::vector<const char *> WfdP2P::get_device_addrs_ip4(NMDevice * dev) {
	std::vector<const char *> addrs;

	auto ip4conf    = nm_device_get_ip4_config(dev);
	auto gptr_addrs = nm_ip_config_get_addresses(ip4conf);

	for (guint i = 0; i < gptr_addrs->len; i++) {
		auto ipaddr = (NMIPAddress *)g_ptr_array_index(gptr_addrs, i);
		auto addr   = nm_ip_address_get_address(ipaddr);
		addrs.push_back(addr);
	}

	return addrs;
}

void WfdP2P::nm_setup_p2p() {
	// TODO: setup p2p with networkmanager
	// no full support for p2p with NM at the time

	// check p2p support with NM, log some wifi info
	if (!check_wifi_devices())
		return;
}

void WfdP2P::wpas_setup_p2p() {

	// check p2p capability
	if (!wpas->is_p2p_capable()) {
		logger->warn("p2p capability not found!");
		return;
	}

	// fill the IEConfig from wifi device info
	auto bssids   = get_active_wifi_bssids();
	auto macaddrs = get_active_wifi_macaddrs();
	auto ip_addrs = std::vector<std::string>();

	// select only 1 ip: wifi > eth > p2p
	std::vector<NMDevice *> devices;
	if (dev_wifi.size() > 0)
		devices.push_back((NMDevice *)dev_wifi.front());
	if (dev_eth.size() > 0)
		devices.push_back((NMDevice *)dev_eth.front());
	if (dev_p2p.size() > 0)
		devices.push_back((NMDevice *)dev_p2p.front());

	if (devices.size() > 0) {
		auto addrs = get_device_addrs_ip4(devices.front());
		if (addrs.size() > 0)
			ip_addrs.push_back(addrs.front());
	}

	// use the first active wifi connection
	if (bssids.size() > 0)
		conf.bssids.push_back(bssids.front());
	if (macaddrs.size() > 0)
		conf.macaddrs.push_back(macaddrs.front());
	if (ip_addrs.size() > 0)
		conf.addrs.push_back(ip_addrs.front());

	wpas->setup_p2p(conf);
}

bool WfdP2P::check_and_update_conf() {
	// TODO: p2p scan and update config info
	conf.throughput = 1000;
	conf.cp_state   = CS_NONE;

	return true;
}

bool WfdP2P::test() {
	// run wpas test
	wpas->test();

	check_and_update_conf();

	// update the devices
	nm_scan_devices();

	auto bssids   = get_active_wifi_bssids();
	auto macaddrs = get_active_wifi_macaddrs();

	std::vector<std::string> ip4addrs;
	for (auto wdev : dev_wifi) {
		auto new_addrs = get_device_addrs_ip4((NMDevice *)wdev);
		ip4addrs.insert(ip4addrs.end(), new_addrs.begin(), new_addrs.end());
	}

	conf.bssids   = bssids;
	conf.macaddrs = macaddrs;
	conf.addrs    = ip4addrs;

	auto        ie    = WfdIE(&conf);
	std::byte * bytes = nullptr;
	uint32_t    size  = ie.to_bytes(bytes, true);

	auto        attrs  = WPSVendorExtention(&conf);
	std::byte * bytes2 = nullptr;
	uint32_t    size2  = attrs.to_bytes(bytes2, true);

	logger->info("--------");
	logger->info("ie bytes[{}]: {}", size, spdlog::to_hex(bytes, bytes + size));
	logger->info("VendorEA bytes[{}]: {}", size, spdlog::to_hex(bytes2, bytes2 + size2));

	for (auto dev : dev_p2p)
		logger->info("wifi p2p device: {}", nm_device_get_iface((NMDevice *)dev));

	// convert, log and free
	for (auto bytes : bssids) {
		g_autofree char * mac = nm_utils_hwaddr_ntoa(bytes, MAC_SIZE);
		logger->info("bssid: {}", mac);
		delete[] bytes;
	}
	for (auto bytes : macaddrs) {
		g_autofree char * mac = nm_utils_hwaddr_ntoa(bytes, MAC_SIZE);
		logger->info("mac: {}", mac);
		delete[] bytes;
	}
	for (auto addr : ip4addrs) {
		logger->info("addr: {}", addr);
	}
	logger->info("--------");

	if (bytes)
		delete[] bytes;

	return true;
}
