#ifndef INCLUDE_WFD_P2P_H
#define INCLUDE_WFD_P2P_H

#include <string>
#include <NetworkManager.h>

#include "wfd/wfd-client.h"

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

	WfdP2PState state;

  public:
	WfdP2P(DbusUtils * dbus);

	bool init();
	bool test();

	bool set_name(SView name);
	bool scan();
	bool start();
	bool connect(SView name);
	bool disconnect();
	bool stop();

	std::string get_wifi_p2p_device();
};

#endif
