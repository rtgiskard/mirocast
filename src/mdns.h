#ifndef INCLUDE_MDNS_H
#define INCLUDE_MDNS_H

#include <string>
#include <avahi-glib/glib-watch.h>
#include <avahi-client/client.h>
#include <avahi-client/publish.h>

#include "types.h"
#include "log.h"
#include "config.h"

class MDnsUtils {
  public:
	MDnsUtils();
	~MDnsUtils();

	std::shared_ptr<spdlog::logger> logger;

	ServiceSettings * settings = nullptr;

	// avahi client over dbus
	AvahiClient *     cli   = nullptr;
	AvahiGLibPoll *   gpoll = nullptr;
	AvahiEntryGroup * group = nullptr;

	bool register_service(AvahiClient * cli);
	bool setup_browser();

	bool init(ServiceSettings * s);
	bool free_client();

	bool test();
};

#endif
