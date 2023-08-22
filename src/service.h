#ifndef INCLUDE_SERVICE_H
#define INCLUDE_SERVICE_H

#include <vector>
#include <systemd/sd-event.h>

#include "wfd/wfd-client.h"

#include "log.h"
#include "dbus.h"
#include "wfd_p2p.h"

class MrService {
  private:
	WfdP2P    wfd_p2p;
	WpaS      wpas;
	DbusUtils dbus;

	WfdClient * wfd_cli = nullptr;
	sd_event *  event   = nullptr;

	// attached signal handler event sources
	std::vector<sd_event_source *> signal_sources;

	std::shared_ptr<spdlog::logger> logger;

  public:
	MrService();
	~MrService();

	bool init();
	int  run();
	bool exit();

	bool attach_signal_handler(sd_event * event, std::vector<int> signals);
};

#endif
