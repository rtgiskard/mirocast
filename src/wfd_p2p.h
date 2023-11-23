#ifndef INCLUDE_WFD_P2P_H
#define INCLUDE_WFD_P2P_H

#include <string>
#include <NetworkManager.h>

#include "types.h"
#include "log.h"
#include "config.h"
#include "wpas.h"
#include "wfd_ie.h"
#include "wfd_rtsp.h"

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

	// TODO: what if there be two client for both p2p and mice
	WfdRTSP * rtsp_client = nullptr; // rtsp client, which can be reused

	WfdP2PState state;

  private:
	// for nm_client_new_async()
	GCancellable * cancellable = nullptr;
	GMainLoop *    wloop       = nullptr;

	std::vector<NMDeviceWifi *>     dev_wifi;
	std::vector<NMDeviceWifiP2P *>  dev_p2p;
	std::vector<NMDeviceEthernet *> dev_eth;

	ServiceSettings * settings = nullptr;

  public:
	WfdP2P();
	~WfdP2P();

	bool init(ServiceSettings * s);
	bool test();

	bool scan();
	bool start();
	bool connect(std::string addr, int port);
	bool disconnect();
	bool stop();

	bool conf_sync_from_scan();
	bool nm_wifi_p2p_yes();

	void wpas_setup_p2p();

	void nm_setup_p2p();
	void nm_scan_devices();
	void nm_reset_wifi();

	std::string nm_get_wifi_ifname();
	void        nm_set_wifi_managed(SView ifname, bool state = true);
	bool        is_nm_wifi_managed(SView ifname);

	bool launch_rtsp_connection(SView addr, int port);

	// TODO: not implement
	bool nm_setup_go();
	bool nm_enable_dhcp_on_device(NMDevice * device);

	// the returned mac bytes need to be free manually
	std::vector<MAC> get_active_wifi_bssids();
	std::vector<MAC> get_active_wifi_macs();

	// internal reference of libnm, no need to free
	std::vector<const char *> get_device_addrs_ip4(NMDevice * dev);
	std::vector<const char *> get_device_addrs_ip6(NMDevice * dev);
};

#endif
