#ifndef INCLUDE_SERVICE_H
#define INCLUDE_SERVICE_H

#include <string>
#include <NetworkManager.h>

#include "wfd/wfd-client.h"
#include "log.h"

class MrService {
  private:
	WfdClient * wfd_cli;

	std::shared_ptr<spdlog::logger> logger;

  public:
	MrService();

	bool run();
};

#endif
