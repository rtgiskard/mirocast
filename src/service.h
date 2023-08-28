#ifndef INCLUDE_SERVICE_H
#define INCLUDE_SERVICE_H

#include <vector>
#include <systemd/sd-event.h>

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
	sd_event *  event   = nullptr;

	// attached signal handler event sources
	std::vector<sd_event_source *> ev_pool;

  public:
	std::shared_ptr<spdlog::logger> logger;

	MrService();
	~MrService();

	bool init();
	int  run();
	int  test();
	bool exit();

	bool is_running();

	bool timeout_add(uint timeout_us, sd_event_time_handler_t handler, void * userdata);
	bool attach_signal_handler(sd_event * event, std::vector<int> signals);
};

#endif
