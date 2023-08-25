#ifndef INCLUDE_WFD_P2P_H
#define INCLUDE_WFD_P2P_H

#include <NetworkManager.h>
#include <systemd/sd-bus.h>

#include "types.h"
#include "log.h"

struct P2PDevConfig {
	std::string name;
};

class WpaS {
  private:
	std::shared_ptr<spdlog::logger> logger;

  public:
	WpaS();
};

class WfdP2P {
  private:
	NMClient * nm_cli  = nullptr;
	WpaS *     wpa_cli = nullptr;

	std::shared_ptr<spdlog::logger> logger;

  public:
	WfdP2P();

	bool set_name(SView name);
	bool scan();
	bool connect();
	bool disconnect();
	bool stop();

	bool         init_nm_client();
	bool         is_p2p_supported();
	const char * get_wifi_p2p_device();
};

#endif
