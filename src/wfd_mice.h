#ifndef INCLUDE_WFD_MICE_H
#define INCLUDE_WFD_MICE_H

#include <gio/gio.h>
#include "wfd/wfd-client.h"

#include "types.h"
#include "log.h"

class WfdMICE {
  private:
	WfdClient *       wfd_cli = nullptr;
	GSocketListener * server  = nullptr;

	std::shared_ptr<spdlog::logger> logger;

  public:
	WfdMICE();
	~WfdMICE();

	bool attach(SView addr = "0.0.0.0", int port = 7250);
	void detach();
};

#endif
