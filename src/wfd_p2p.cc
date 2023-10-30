#include <spdlog/fmt/bin_to_hex.h>

#include "wfd_p2p.h"
#include "wfd_types.h"

WfdP2P::WfdP2P() {
	logger = spdlog::default_logger()->clone("wfd_p2p");

	dbus  = new DbusUtils();
	state = WFD_P2P_NULL;
}

WfdP2P::~WfdP2P() {
	if (cancellable) {
		if (!g_cancellable_is_cancelled(cancellable))
			g_cancellable_cancel(cancellable);

		g_object_unref(cancellable);
		cancellable = nullptr;
	}

	if (wloop)
		g_object_unref(wloop);

	if (nm_cli)
		g_object_unref(nm_cli);

	if (dbus)
		delete dbus;
}

void WfdP2P::load_settings(const ServiceSettings * settings) {
	conf.name = settings->name;

	conf.throughput = 1000;
}

bool WfdP2P::init(const ServiceSettings * settings) {
	logger->debug("init ..");

	dbus->init();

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

	return true;
}

void WfdP2P::nm_scan_devices() {
	assert(state != WFD_P2P_NULL);

	dev_wifi.clear();
	dev_p2p.clear();
	dev_eth.clear();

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
			break;
		}
	}
}

std::string WfdP2P::get_wifi_p2p_device() {
	assert(state != WFD_P2P_NULL);

	if (!nm_client_wireless_get_enabled(nm_cli)) {
		logger->warn("wireless not enabled");
	}

	// update the devices
	nm_scan_devices();

	// TODO: use first wifi p2p device
	if (dev_p2p.size() > 0)
		return nm_device_get_iface((NMDevice *)dev_p2p.front());
	else
		return "";
}

std::vector<std::byte[6]> WfdP2P::get_active_wifi_bssids() {
	// TODO: the ap macs for MICE
	std::vector<std::byte[6]> bssids;

	return bssids;
}

std::vector<std::byte[6]> WfdP2P::get_active_wifi_macaddrs() {
	// TODO: alternative local wifi macs
	std::vector<std::byte[6]> macaddrs;

	return macaddrs;
}

bool WfdP2P::scan() {
	dbus->wpas_p2p_find();
	return true;
}

bool WfdP2P::connect(SView name) {
	if (state == WFD_P2P_READY && dbus->wpas_p2p_connect(name)) {
		state = WFD_P2P_CONNECTED;
		return true;
	}

	return false;
}

bool WfdP2P::disconnect() { return dbus->wpas_p2p_disconnect(); }

bool WfdP2P::start() {
	if (state != WFD_P2P_READY)
		return false;

	if (!check_and_update_conf()) {
		logger->warn("failed to check and update p2p dev config");
		return false;
	}

	dbus->load_proxies();
	dbus->setup_p2p(conf);

	return true;
}

bool WfdP2P::stop() {
	if (state == WFD_P2P_CONNECTED)
		disconnect();

	dbus->wpas_p2p_reset_IE();
	dbus->detach();

	return true;
}

bool WfdP2P::check_and_update_conf() {
	// TODO: p2p scan and update config info
	conf.throughput = 1000;
	conf.cp_state   = CS_NONE;

	return true;
}

bool WfdP2P::test() {
	// run dbus test first
	dbus->test();

	check_and_update_conf();
	auto ie = WfdIE(&conf);

	std::byte * bytes = nullptr;
	uint32_t    size  = ie.to_bytes(bytes, true);
	if (!size) {
		logger->warn("ie to bytes failed");
		if (bytes) {
			delete[] bytes;
			return false;
		}
	}

	logger->info("--------");
	logger->info("ie bytes[{}]: {}", size, spdlog::to_hex(bytes, bytes + size));
	logger->info("wifi p2p device: {}", get_wifi_p2p_device());
	logger->info("--------");

	if (bytes)
		delete[] bytes;

	return true;
}
