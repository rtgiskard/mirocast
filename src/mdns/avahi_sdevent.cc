#include <systemd/sd-event.h>

#include "avahi_api_func.h"
#include "avahi_sdevent.h"

AvahiSDEventPoll::AvahiSDEventPoll(sd_event * event) : event(event) {

	api.userdata = this;

	api.watch_new        = watch_new;
	api.watch_free       = watch_free;
	api.watch_update     = watch_update;
	api.watch_get_events = watch_get_events;
	api.timeout_new      = timeout_new;
	api.timeout_free     = timeout_free;
	api.timeout_update   = timeout_update;

	logger = spdlog::default_logger()->clone("avahi");
}

AvahiSDEventPoll::~AvahiSDEventPoll() {
	logger->debug("remain watches: {}", watches.size());
	for (auto w : watches) {
		if (w->ev_source)
			sd_event_source_unref(w->ev_source);

		delete w;
	}

	logger->debug("remain timeouts: {}", timeouts.size());
	for (auto t : timeouts) {
		if (t->ev_source)
			sd_event_source_unref(t->ev_source);
		delete t;
	}

	watches.clear();
	timeouts.clear();
}
