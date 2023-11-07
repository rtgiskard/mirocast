#ifndef INCLUDE_WFD_P2P_H
#define INCLUDE_WFD_P2P_H

#include <string>
#include <NetworkManager.h>

#include "config.h"
#include "types.h"
#include "log.h"
#include "wpas.h"
#include "wfd_mice.h"
#include "wfd_ie.h"

constexpr int MAC_SIZE = 6;

enum WfdP2PState {
	WFD_P2P_NULL,
	WFD_P2P_READY,
	WFD_P2P_CONNECTED,
};

class WfdP2P {
  public:
	std::shared_ptr<spdlog::logger> logger;

	WPASupplicant * wpas   = nullptr;
	NMClient *      nm_cli = nullptr;

	WfdP2PState state;

  private:
	// for nm_client_new_async()
	GCancellable * cancellable = nullptr;
	GMainLoop *    wloop       = nullptr;

	std::vector<NMDeviceWifi *>     dev_wifi;
	std::vector<NMDeviceWifiP2P *>  dev_p2p;
	std::vector<NMDeviceEthernet *> dev_eth;

	IEConfig conf;

  public:
	WfdP2P();
	~WfdP2P();

	void load_settings(const ServiceSettings * settings);

	bool init(const ServiceSettings * settings);
	bool test();

	bool scan();
	bool start();
	bool connect(SView name);
	bool disconnect();
	bool stop();

	bool check_and_update_conf();
	bool check_wifi_devices();

	void wpas_setup_p2p();

	void nm_setup_p2p();
	void nm_scan_devices();
	bool nm_setup_go();
	bool nm_enable_dhcp_on_device(NMDevice * device);

	// the returned mac bytes need to be freed manually
	std::vector<std::byte *> get_active_wifi_bssids();
	std::vector<std::byte *> get_active_wifi_macaddrs();

	// internal reference of libnm, no need to free
	std::vector<const char *> get_device_addrs_ip4(NMDevice * dev);
};

#endif
