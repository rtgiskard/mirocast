#ifndef INCLUDE_SERVICE_H
#define INCLUDE_SERVICE_H

#include <vector>

#include "wfd/wfd-client.h"

#include "config.h"
#include "log.h"
#include "dbus.h"
#include "mdns.h"
#include "wfd_p2p.h"

class MrService {
  private:
	ServiceSettings conf;

	DbusUtils dbus;
	MDnsUtils mdns;
	WfdP2P    wfd_p2p;

	WfdClient * wfd_cli = nullptr;
	GMainLoop * loop    = nullptr;

	std::vector<GSource *> sources;

  public:
	std::shared_ptr<spdlog::logger> logger;

	MrService(ServiceSettings conf);
	~MrService();

	bool init();
	int  run();
	int  test();
	bool exit();

	bool is_running();

	bool attach_signal_handler(std::vector<int> signals);
};

#endif
