#ifndef INCLUDE_DBUS_H
#define INCLUDE_DBUS_H

#include <string>
#include <systemd/sd-bus.h>
#include <systemd/sd-event.h>

#include "types.h"
#include "log.h"

struct P2PDevConfig {
	std::string name;
};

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
	bool        wpas_is_p2p_capable();
	std::string wpas_p2p_get_interface();
	bool        wpas_p2p_find(SView mode = "progressive");
	bool        wpas_p2p_set_name(SView name);
	bool        wpas_p2p_set_config(P2PDevConfig conf);
	bool        wpas_p2p_listen();
	bool        wpas_p2p_connect(SView name);
	bool        wpas_p2p_disconnect();
};

#endif
