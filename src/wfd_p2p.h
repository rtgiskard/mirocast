#ifndef INCLUDE_WFD_P2P_H
#define INCLUDE_WFD_P2P_H

#include <string>
#include <NetworkManager.h>

#include "types.h"
#include "log.h"
#include "dbus.h"

class WfdP2P {
  private:
	NMClient *  nm_cli = nullptr;
	DbusUtils * dbus   = nullptr;

	std::shared_ptr<spdlog::logger> logger;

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

	bool        is_p2p_supported();
	std::string get_wifi_p2p_device();
};

#endif
