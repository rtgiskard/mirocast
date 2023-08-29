#ifndef INCLUDE_AVAHI_SDEVENT_H
#define INCLUDE_AVAHI_SDEVENT_H

#include <list>
#include <avahi-common/watch.h>
#include <systemd/sd-event.h>
#include <spdlog/spdlog.h>

class AvahiSDEventPoll {
  public:
	sd_event * event;
	AvahiPoll  api;

	std::list<AvahiWatch *>   watches;
	std::list<AvahiTimeout *> timeouts;

	std::shared_ptr<spdlog::logger> logger;

	AvahiSDEventPoll(sd_event * event);
	~AvahiSDEventPoll();
};

#endif
