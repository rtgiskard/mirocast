#ifndef INCLUDE_MDNS_H
#define INCLUDE_MDNS_H

#include <string>
#include <avahi-glib/glib-watch.h>
#include <avahi-client/client.h>
#include <avahi-client/publish.h>
#include <avahi-client/lookup.h>

#include "types.h"
#include "log.h"
#include "config.h"

class MDnsUtils {
  public:
	MDnsUtils();
	~MDnsUtils();

	std::shared_ptr<spdlog::logger> logger;

	ServiceSettings * settings = nullptr;
	std::string       name; // local name init from settings

	// avahi client over dbus
	AvahiClient *         client  = nullptr;
	AvahiGLibPoll *       gpoll   = nullptr;
	AvahiEntryGroup *     group   = nullptr;
	AvahiServiceBrowser * browser = nullptr;

	bool register_service(AvahiClient * client);
	bool setup_browser(AvahiClient * client);

	bool init(ServiceSettings * s);
	bool reset();

	bool test();
};

#endif
