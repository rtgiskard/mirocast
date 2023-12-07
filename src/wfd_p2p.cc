#include <spdlog/fmt/bin_to_hex.h>

#include "utils_gio.h"
#include "wfd_p2p.h"

const uint TIMEOUT_DBUS_NM_MS = 2000;
const uint RTSP_RETRY_CT      = 3;

WfdP2P::WfdP2P() {
	logger = spdlog::default_logger()->clone("wfd_p2p");

	state = WFD_P2P_NULL;
}

WfdP2P::~WfdP2P() {
	stop();

	if (cancellable) {
		if (!g_cancellable_is_cancelled(cancellable))
			g_cancellable_cancel(cancellable);

		g_object_unref(cancellable);
		cancellable = nullptr;
	}

	if (wloop)
		g_object_unref(wloop);

	if (rtsp_client) {
		delete rtsp_client;
		rtsp_client = nullptr;
	}

	if (wpas)
		delete wpas;
}

bool WfdP2P::init(ServiceSettings * s) {
	logger->debug("init ..");

	if (state != WFD_P2P_NULL) {
		logger->warn("already init");
		return false;
	}

	if (!cancellable)
		cancellable = g_cancellable_new();

	if (!s) {
		logger->warn("get null settings");
		return false;
	}

	settings = s;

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
	if (!wpas) {
		wpas          = new WPASupplicant(&settings->p2p, settings->name);
		wpas->wfd_p2p = this;
	}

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

// TODO: dedup
bool WfdP2P::launch_rtsp_connection(SView addr, int port) {
	logger->info("launch rtsp connection");

	if (!rtsp_client)
		rtsp_client = new WfdRTSP(settings);

	return rtsp_client->connect(addr, port);
}

bool WfdP2P::connect(std::string addr, int port) {
	if (state == WFD_P2P_NULL)
		return false;

	// connect with retry
	for (uint i = 0; i < RTSP_RETRY_CT; i++) {
		if (launch_rtsp_connection(addr, port)) {
			state = WFD_P2P_CONNECTED;
			return true;
		} else {
			logger->warn("retry rtsp connection: {}", i);
			m_gloop_wait(1000);
		}
	}

	return false;
}

bool WfdP2P::disconnect() {
	state = WFD_P2P_READY;

	if (rtsp_client)
		rtsp_client->disconnect();

	// TODO: reset p2p on disconnect ??
	wpas->reset_p2p();

	return true;
}

bool WfdP2P::start() {
	if (state != WFD_P2P_READY) {
		logger->warn("state not ready");
		return false;
	}

	if (!nm_client_wireless_get_enabled(nm_cli)) {
		logger->warn("wireless not enabled");
		return false;
	}

	// TODO: p2p work with dynamic conf

	// scan to get a fresh device list
	nm_scan_devices();

	if (!conf_sync_from_scan()) {
		logger->warn("failed to check and update p2p dev config");
		return false;
	}

	// TODO: setup wifi p2p with NM or wpas
	nm_setup_p2p();   // unable to setup p2p with nm only
	wpas_setup_p2p(); // setup p2p with wpas dbus api

	return true;
}

bool WfdP2P::stop() {
	if (state == WFD_P2P_CONNECTED)
		disconnect();

	return true;
}

bool WfdP2P::nm_wifi_p2p_yes() {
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

std::vector<MAC> WfdP2P::get_active_wifi_bssids() {
	std::vector<MAC> bssids;

	for (auto wdev : dev_wifi) {
		auto ap = nm_device_wifi_get_active_access_point(wdev);
		if (ap) {
			auto bssid = nm_access_point_get_bssid(ap);
			MAC  buf;
			nm_utils_hwaddr_aton(bssid, buf.begin(), sizeof(MAC));
			bssids.push_back(buf);
		}
	}

	return bssids;
}

std::vector<MAC> WfdP2P::get_active_wifi_macs() {
	std::vector<MAC> macs;

	for (auto wdev : dev_wifi) {
		auto aconn = nm_device_get_active_connection((NMDevice *)wdev);
		if (aconn) {
			auto mac = nm_device_get_hw_address((NMDevice *)wdev);
			MAC  buf;
			nm_utils_hwaddr_aton(mac, buf.begin(), sizeof(MAC));
			macs.push_back(buf);
		}
	}

	return macs;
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

std::vector<const char *> WfdP2P::get_device_addrs_ip6(NMDevice * dev) {
	std::vector<const char *> addrs;

	auto ip6conf    = nm_device_get_ip6_config(dev);
	auto gptr_addrs = nm_ip_config_get_addresses(ip6conf);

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
	if (!nm_wifi_p2p_yes())
		return;
}

void WfdP2P::wpas_setup_p2p() {

	// check p2p capability
	if (!wpas->is_p2p_capable()) {
		logger->warn("p2p capability not found!");
		return;
	}

	wpas->setup_p2p();
}

std::string WfdP2P::nm_get_wifi_ifname() {
	if (dev_wifi.size() == 0)
		return "";

	auto dev = (NMDevice *)dev_wifi.front();
	return nm_device_get_iface(dev);
}

bool WfdP2P::is_nm_wifi_managed(SView ifname) {
	for (auto dev : dev_wifi) {
		auto name = nm_device_get_iface((NMDevice *)dev);
		if (name == ifname)
			return nm_device_get_managed((NMDevice *)dev);
	}
	return false;
}

void WfdP2P::nm_set_wifi_managed(SView ifname, bool state) {
	// with nmcli
	// m_gsub_call(fmt::format("nmcli device set {} managed false", ifname), true);

	// with dbus call
	for (auto dev : dev_wifi) {
		auto name = nm_device_get_iface((NMDevice *)dev);
		if (name == ifname) {
			nm_client_dbus_set_property(nm_cli, nm_object_get_path((NMObject *)dev),
			                            NM_DBUS_INTERFACE_DEVICE, "Managed",
			                            g_variant_new_boolean(state), TIMEOUT_DBUS_NM_MS,
			                            nullptr, nullptr, nullptr);
			break;
		}
	}

	// TODO: wait 1s after set unmanaged
	m_gloop_wait(1000);
}

void WfdP2P::nm_reset_wifi() {
	logger->info("reset wifi ..");

	// NOTE: this does not necessary reset the GO device

	// in case wifi not present
	auto ifname = nm_get_wifi_ifname();
	if (ifname.size() == 0)
		return;

	// set wifi managed on reset
	if (!is_nm_wifi_managed(ifname)) {
		logger->debug("set managed: {} ..", ifname);
		nm_set_wifi_managed(ifname, true);
	}

	// deprecated since version 1.22
	// nm_device_set_managed(dev, false);
	// nm_device_set_managed(dev, true);

	// set with nm_cli, delay 1s between the switch
	// m_gsub_call(fmt::format("nmcli device set {} managed false", name), true);
	// m_gloop_wait(1000);
	// m_gsub_call(fmt::format("nmcli device set {} managed true", name), true);

	// maybe just restart wpa_supplicant service, may require privilege
	// m_gsub_call("systemctl restart wpa_supplicant.service", false);
}

bool WfdP2P::conf_sync_from_scan() {
	auto conf = &settings->p2p;

	// fill conf from wifi device info
	auto bssids   = get_active_wifi_bssids();
	auto macs     = get_active_wifi_macs();
	auto ip_addrs = std::vector<std::string>();

	// select only 1 ip: wifi > eth > p2p
	std::vector<NMDevice *> devices;
	if (dev_wifi.size() > 0)
		devices.push_back((NMDevice *)dev_wifi.front());
	if (dev_eth.size() > 0)
		devices.push_back((NMDevice *)dev_eth.front());
	if (dev_p2p.size() > 0)
		devices.push_back((NMDevice *)dev_p2p.front());

	// TODO: consider using ipv6 link address: fe80::
	/*
	if (devices.size() > 0) {
	    auto addrs = get_device_addrs_ip4(devices.front());
	    if (addrs.size() > 0)
	        ip_addrs.push_back(addrs.front());
	}
	*/

	// TODO: only use the first active wifi connection
	if (bssids.size() > 0)
		conf->bssids.push_back(bssids.front());
	if (macs.size() > 0)
		conf->macs.push_back(macs.front());
	if (ip_addrs.size() > 0)
		conf->addrs.push_back(ip_addrs.front());

	return true;
}

bool WfdP2P::test() {
	// run wpas test
	wpas->test();

	auto conf = &settings->p2p;

	auto        ie     = WfdIE(conf);
	std::byte * buf_ie = nullptr;
	uint32_t    len_ie = ie.to_bytes(buf_ie, true);

	auto        ve     = VendorExtention(conf, settings->name);
	std::byte * buf_ve = nullptr;
	uint32_t    len_ve = ve.to_bytes(buf_ve, true);

	logger->info("--------");
	logger->info("ie bytes[{}]: {}", len_ie, spdlog::to_hex(buf_ie, buf_ie + len_ie));
	logger->info("VendorEA bytes[{}]: {}", len_ve, spdlog::to_hex(buf_ve, buf_ve + len_ve));

	delete[] buf_ie;
	delete[] buf_ve;

	for (auto dev : dev_p2p)
		logger->info("wifi p2p device: {}", nm_device_get_iface((NMDevice *)dev));

	// convert, log and free
	for (auto bytes : conf->bssids) {
		g_autofree char * mac = nm_utils_hwaddr_ntoa(bytes.begin(), sizeof(MAC));
		logger->info("bssid: {}", mac);
	}
	for (auto bytes : conf->macs) {
		g_autofree char * mac = nm_utils_hwaddr_ntoa(bytes.begin(), sizeof(MAC));
		logger->info("mac: {}", mac);
	}
	for (auto addr : conf->addrs) {
		logger->info("addr: {}", addr);
	}
	logger->info("--------");

	return true;
}
