#ifndef INCLUDE_WFD_P2P_H
#define INCLUDE_WFD_P2P_H

#include <string>
#include <NetworkManager.h>

#include "config.h"
#include "types.h"
#include "log.h"
#include "dbus.h"
#include "wfd_mice.h"
#include "wfd_types.h"

enum WfdP2PState {
	WFD_P2P_NULL,
	WFD_P2P_READY,
	WFD_P2P_CONNECTED,
};

class WfdP2P {
  public:
	std::shared_ptr<spdlog::logger> logger;

	NMClient *  nm_cli = nullptr;
	DbusUtils * dbus   = nullptr;

	// for nm_client_new_async()
	GCancellable * cancellable = nullptr;
	GMainLoop *    wloop       = nullptr;

	WfdP2PState state;

  private:
	P2PDevConfig conf;

	std::vector<NMDeviceWifi *>     dev_wifi;
	std::vector<NMDeviceWifiP2P *>  dev_p2p;
	std::vector<NMDeviceEthernet *> dev_eth;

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
	bool check_p2p_ability();

	void nm_setup_p2p();
	void nm_scan_devices();

	std::string               get_wifi_p2p_device();
	std::vector<std::byte[6]> get_active_wifi_bssids();
	std::vector<std::byte[6]> get_active_wifi_macaddrs();

	bool nm_setup_go();
	bool nm_enable_dhcp_on_device(NMDevice * device);
};

#endif
