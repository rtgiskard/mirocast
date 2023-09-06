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
  private:
	std::shared_ptr<spdlog::logger> logger;

  public:
	MDnsUtils();
	~MDnsUtils();

	// avahi client over dbus
	static AvahiClient *     cli;
	static AvahiGLibPoll *   gpoll;
	static AvahiEntryGroup * group;

	static std::string name;
	static int         port;

	static void on_cli_state_change(AvahiClient * cli, AvahiClientState s, void * d);
	static void on_entry_group_cb(AvahiEntryGroup * g, AvahiEntryGroupState s, void * d);

	static bool register_service(MDnsUtils * mdns, AvahiClient * cli);
	static bool setup_browser(MDnsUtils * mdns);

	bool init(ServiceSettings conf);
	bool free_client();

	bool test();
};

#endif
