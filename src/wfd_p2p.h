#ifndef INCLUDE_WFD_P2P_H
#define INCLUDE_WFD_P2P_H

#include <string>
#include <NetworkManager.h>

#include "log.h"

class WFD_P2P {
  private:
	NMClient * nm_cli;

	std::shared_ptr<spdlog::logger> logger;

  public:
	WFD_P2P();

	bool set_name(std::string name);
	bool scan();
	bool connect();
	bool disconnect();

	bool         stop();
	bool         init_nm_client();
	const char * get_wifi_device();

	bool is_p2p_supported();

	void wfd_ref_only();
};

#endif
