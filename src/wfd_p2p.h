#ifndef INCLUDE_WFD_P2P_H
#define INCLUDE_WFD_P2P_H

#include <string>
#include <NetworkManager.h>

#include "wfd/wfd-client.h"

#include "config.h"
#include "types.h"
#include "log.h"
#include "dbus.h"
#include "wfd_types.h"

enum WfdP2PState {
	WFD_P2P_INIT,
	WFD_P2P_READY,
	WFD_P2P_CONNECTED,
};

class WfdP2P {
  private:
	WfdClient * wfd_cli = nullptr;
	NMClient *  nm_cli  = nullptr;
	DbusUtils * dbus    = nullptr;

	std::shared_ptr<spdlog::logger> logger;

	P2PDevConfig conf;
	WfdP2PState  state;

  public:
	WfdP2P(DbusUtils * dbus);

	void load_settings(const ServiceSettings & settings);

	bool init(const ServiceSettings & settings);
	bool test();

	bool scan();
	bool start();
	bool connect(SView name);
	bool disconnect();
	bool stop();

	bool                     check_and_update_conf();
	std::string              get_wifi_p2p_device();
	std::vector<std::byte[6]> get_active_wifi_bssids();
	std::vector<std::byte[6]> get_active_wifi_macaddrs();
};

#endif
