#ifndef INCLUDE_DBUS_H
#define INCLUDE_DBUS_H

#include <string>
#include <systemd/sd-bus.h>
#include <systemd/sd-event.h>

#include "types.h"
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

	// wrap the dbus call
	int call(SView dest, SView path, SView interface, SView member, sd_bus_message *& reply,
	         SView types, ...);

	// common
	std::string get_hostname();

	// wpa_supplicant
	bool wpas_is_p2p_capable();
	bool wpas_p2p_find(SView mode);
	bool wpas_p2p_config();
};

#endif
