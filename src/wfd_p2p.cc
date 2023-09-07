#include <spdlog/fmt/bin_to_hex.h>

#include "wfd_p2p.h"
#include "wfd_types.h"

WfdP2P::WfdP2P(DbusUtils * dbus) : dbus(dbus) {
	// log with sub category
	logger = spdlog::default_logger()->clone("wfd_p2p");

	assert(dbus);

	state = WFD_P2P_INIT;
}

bool WfdP2P::init() {
	logger->debug("init nm client");

	if (state != WFD_P2P_INIT) {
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

	// TODO: init client on p2p connect
	// . how to free it
	// . work with glib mainloop only
	wfd_cli = wfd_client_new();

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

bool WfdP2P::scan() {
	dbus->wpas_p2p_find();
	return true;
}

bool WfdP2P::set_name(SView name) {
	//
	return dbus->wpas_p2p_set_name(name);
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

	P2PDevConfig conf;
	dbus->wpas_p2p_set_config(conf);
	dbus->wpas_p2p_listen();
	return true;
}

bool WfdP2P::stop() {
	if (state == WFD_P2P_CONNECTED)
		disconnect();

	if (wfd_cli) {
		g_object_unref(wfd_cli);
		wfd_cli = nullptr;
	}

	return true;
}

bool WfdP2P::test() {

	auto conf = P2PDevConfig{
		.name       = "abcd.dcba",
		.port       = 7236,
		.throughput = 1000,
		.cp_state   = CS_NONE,
	};

	WfdIE * ie = gen_wfd_info_element(&conf);
	assert(ie);

	std::byte * bytes = nullptr;
	if (!info_element_to_bytes(ie, bytes)) {
		logger->warn("ie to bytes failed");
		if (bytes) {
			delete[] bytes;
			bytes = nullptr;
			return false;
		}
	}

	logger->info("--------");
	logger->info("ie length: {}", (int)ie->len);
	logger->info("ie bytes: {}", spdlog::to_hex(bytes, bytes + get_bytes_length_ie(ie)));

	logger->info("wifi p2p device: {}", get_wifi_p2p_device());
	logger->info("--------");

	free_info_element(ie);
	if (bytes)
		delete[] bytes;

	return true;
}
