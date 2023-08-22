#ifndef INCLUDE_DBUS_H
#define INCLUDE_DBUS_H

#include <systemd/sd-bus.h>
#include <systemd/sd-event.h>

#include "log.h"

class DbusUtils {
  private:
	sd_bus * bus = nullptr;

	std::shared_ptr<spdlog::logger> logger;

  public:
	DbusUtils();
	~DbusUtils();

	bool init_and_attach_event(sd_event * event);
	bool detach_event();

	// common
	char * get_hostname();

	// wpa_supplicant
	bool wpas_is_p2p_capable();
};

#endif
