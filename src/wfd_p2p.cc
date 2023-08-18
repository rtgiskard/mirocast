#include <glib.h>

#include "log.h"
#include "wfd_p2p.h"

WFD_P2P::WFD_P2P() {
	client = NULL;
	logger = spdlog::default_logger()->clone("wfd_p2p");
}

bool WFD_P2P::init_nm_client() {
	logger->debug("init nm client ..");

	GError * error = NULL;
	client         = nm_client_new(NULL, &error);
	if (!client) {
		logger->warn("failed to connect to NetworkManager: {}", error->message);
		g_error_free(error);
		client = NULL;
		return false;
	}
	return true;
}

const char * WFD_P2P::get_wifi_device() {
	if (!client) {
		logger->warn("nm client not ready!");
		return NULL;
	}

	auto devices = nm_client_get_devices(client);
	for (uint i = 0; i < devices->len; i++) {
		auto device = (NMDevice *)devices->pdata[i];

		switch (nm_device_get_device_type(device)) {
		case NM_DEVICE_TYPE_WIFI:
			return nm_device_get_iface(device);
		default:
			continue;
		}
	}
	return NULL;
}

bool WFD_P2P::is_p2p_supported() {

}

void WFD_P2P::wfd_ref_only() {}
