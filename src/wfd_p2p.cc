#include <spdlog/fmt/bin_to_hex.h>

#include "wfd_p2p.h"
#include "wfd_types.h"

WfdP2P::WfdP2P(DbusUtils * dbus) : dbus(dbus) {
	// log with sub category
	logger = spdlog::default_logger()->clone("wfd_p2p");

	assert(dbus);

	state = WFD_P2P_INIT;
}

WfdP2P::~WfdP2P() {
	if (mice)
		delete mice;

	if (nm_cli)
		g_object_unref(nm_cli);
}

void WfdP2P::load_settings(const ServiceSettings & settings) {
	conf.name = settings.name;
	conf.port = settings.port;

	conf.throughput = 1000;
}

bool WfdP2P::init(const ServiceSettings & settings) {
	// update conf with the service settings
	load_settings(settings);

	if (state != WFD_P2P_INIT) {
		logger->warn("already init");
		return false;
	}

	logger->debug("init nm client");
	GError * error = nullptr;
	nm_cli         = nm_client_new(nullptr, &error);
	if (!nm_cli) {
		logger->warn("failed to init nm client: {}", error->message);
		g_error_free(error);
		return false;
	}

	if (!nm_client_get_nm_running(nm_cli)) {
		logger->error("nm daemon not running");
		return false;
	}

	mice = new WfdMICE();
	assert(mice);

	state = WFD_P2P_READY;

	return true;
}

std::string WfdP2P::get_wifi_p2p_device() {
	if (!nm_cli) {
		logger->warn("nm client not ready!");
		return "";
	}

	auto devices = nm_client_get_devices(nm_cli);
	for (uint i = 0; i < devices->len; i++) {
		auto device = (NMDevice *)devices->pdata[i];

		switch (nm_device_get_device_type(device)) {
		case NM_DEVICE_TYPE_WIFI_P2P:
			return nm_device_get_iface(device);
		default:
			continue;
		}
	}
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
		logger->warn("failed to check update p2p dev config");
		return false;
	}

	dbus->setup_p2p(conf);

	// TODO: mice listen bind
	mice->attach();

	return true;
}

bool WfdP2P::stop() {
	if (state == WFD_P2P_CONNECTED)
		disconnect();

	dbus->wpas_p2p_reset_IE();

	if (mice)
		mice->detach();

	return true;
}

bool WfdP2P::check_and_update_conf() {
	// TODO: scan conf
	conf.throughput = 1000;
	conf.cp_state   = CS_NONE;

	return true;
}

bool WfdP2P::test() {
	check_and_update_conf();

	WfdIE * ie = gen_wfd_info_element(&conf);
	assert(ie);

	std::byte * bytes = nullptr;
	uint32_t    size  = info_element_to_bytes(ie, bytes, true);
	if (!size) {
		logger->warn("ie to bytes failed");
		if (bytes) {
			delete[] bytes;
			bytes = nullptr;
			return false;
		}
	}

	logger->info("--------");
	logger->info("ie length: {}", (int)ie->len);
	logger->info("ie bytes: {}", spdlog::to_hex(bytes, bytes + size));

	logger->info("wifi p2p device: {}", get_wifi_p2p_device());
	logger->info("--------");

	free_info_element(ie);
	if (bytes)
		delete[] bytes;

	return true;
}
