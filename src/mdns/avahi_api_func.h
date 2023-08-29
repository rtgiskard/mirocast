#ifndef INCLUDE_AVAHI_API_FUNC_H
#define INCLUDE_AVAHI_API_FUNC_H

#include <avahi-common/watch.h>

#include "avahi_sdevent.h"

struct AvahiWatch {
	AvahiSDEventPoll * ep;
	sd_event_source *  ev_source;

	struct pollfd pollfd;

	AvahiWatchCallback callback;
	void *             userdata;
};

struct AvahiTimeout {
	AvahiSDEventPoll * ep;
	sd_event_source *  ev_source;

	AvahiTimeoutCallback callback;
	void *               userdata;
};

AvahiWatch *    watch_new(const AvahiPoll * api, int fd, AvahiWatchEvent events,
                          AvahiWatchCallback callback, void * userdata);
void            watch_free(AvahiWatch * w);
void            watch_update(AvahiWatch * w, AvahiWatchEvent events);
AvahiWatchEvent watch_get_events(AvahiWatch * w);

AvahiTimeout * timeout_new(const AvahiPoll * api, const struct timeval * tv,
                           AvahiTimeoutCallback callback, void * userdata);
void           timeout_update(AvahiTimeout * t, const struct timeval * tv);
void           timeout_free(AvahiTimeout * t);

#endif
