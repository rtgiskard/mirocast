#ifndef INCLUDE_WFD_P2P_H
#define INCLUDE_WFD_P2P_H

#include <NetworkManager.h>
#include <systemd/sd-bus.h>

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

	bool set_name(SView name);
	bool scan();
	bool start();
	bool connect(SView name);
	bool disconnect();
	bool stop();

	bool         init_nm_client();
	bool         is_p2p_supported();
	const char * get_wifi_p2p_device();
};

#endif
