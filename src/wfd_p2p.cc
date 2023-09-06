#include "wfd_p2p.h"

WfdP2P::WfdP2P(DbusUtils * dbus) : dbus(dbus) {
	// log with sub category
	logger = spdlog::default_logger()->clone("wfd_p2p");
}

bool WfdP2P::init() {
	logger->debug("init nm client");

	if (nm_cli) {
		logger->warn("already init");
		return false;
	}

	GError * error = nullptr;
	nm_cli         = nm_client_new(nullptr, &error);
	if (!nm_cli) {
		logger->warn("failed to connect to NetworkManager: {}", error->message);
		g_error_free(error);
		nm_cli = nullptr;
		return false;
	}
	return true;
}

std::string WfdP2P::get_wifi_p2p_device() {
	// TODO: DBG: nullptr as string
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
		case NM_DEVICE_TYPE_WIFI:
			break;
		default:
			continue;
		}
	}
	return "";
}

bool WfdP2P::scan() {
	assert(dbus);
	dbus->wpas_p2p_find();
	return true;
}

bool WfdP2P::set_name(SView name) {
	assert(dbus);
	return dbus->wpas_p2p_set_name(name);
}

bool WfdP2P::connect(SView name) {
	assert(dbus);
	return dbus->wpas_p2p_connect(name);
}

bool WfdP2P::disconnect() {
	assert(dbus);
	return dbus->wpas_p2p_disconnect();
}

bool WfdP2P::start() {
	assert(dbus);
	return dbus->wpas_p2p_listen();
}

bool WfdP2P::stop() {
	// TODO: handle stop
	return true;
}

bool WfdP2P::test() {
	logger->info("--------");
	logger->info("wifi p2p device: {}", get_wifi_p2p_device());
	logger->info("--------");

	return true;
}
