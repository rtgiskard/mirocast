#ifndef INCLUDE_MDNS_H
#define INCLUDE_MDNS_H

#include <string>
#include <avahi-client/client.h>
#include <avahi-common/error.h>
#include <avahi-client/publish.h>
#include <avahi-common/simple-watch.h>
#include <systemd/sd-event.h>

#include "types.h"
#include "log.h"

class MDnsUtils {
  private:
	std::shared_ptr<spdlog::logger> logger;

  public:
	static const AvahiPoll * poll_api;
	static AvahiSimplePoll * simple_poll;
	static AvahiEntryGroup * group;

	static std::string name;

	// avahi client over dbus
	static AvahiClient * cli;

	MDnsUtils();
	~MDnsUtils();

	static bool setup_avahi_poll_api(sd_event * event);
	static void on_cli_state_change(AvahiClient * cli, AvahiClientState s, void * d);
	static void on_entry_group_cb(AvahiEntryGroup * g, AvahiEntryGroupState s, void * d);

	static bool register_service(MDnsUtils * mdns, AvahiClient * cli);
	static bool setup_browser(MDnsUtils * mdns);

	bool init_with_event(sd_event * event);
	bool free_client();

	bool test();
};

#endif
