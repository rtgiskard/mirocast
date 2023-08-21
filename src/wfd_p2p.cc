#include <systemd/sd-bus.h>
#include <systemd/sd-event.h>

#include "log.h"
#include "wfd_p2p.h"

WpaS::WpaS() {
	// log with sub category
	logger = spdlog::default_logger()->clone("wpas");
}

WfdP2P::WfdP2P() {
	// log with sub category
	logger = spdlog::default_logger()->clone("wfd_p2p");
}

bool WfdP2P::init_nm_client() {
	logger->debug("init nm client ..");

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

const char * WfdP2P::get_wifi_p2p_device() {
	if (!nm_cli) {
		logger->warn("nm client not ready!");
		return nullptr;
	}

	auto devices = nm_client_get_devices(nm_cli);
	for (uint i = 0; i < devices->len; i++) {
		auto device = (NMDevice *)devices->pdata[i];

		switch (nm_device_get_device_type(device)) {
		case NM_DEVICE_TYPE_WIFI_P2P:
			logger->debug("get wifi p2p device");
			return nm_device_get_iface(device);
		case NM_DEVICE_TYPE_WIFI:
			logger->debug("get wifi device");
			break;
		default:
			continue;
		}
	}
	return nullptr;
}
