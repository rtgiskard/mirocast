#include <cassert>
#include <concepts>
#include <sys/epoll.h>
#include <systemd/sd-event.h>

#include "avahi_sdevent.h"
#include "avahi_api_func.h"

static uint32_t map_events_to_epoll(uint32_t events) {
	return (events & AVAHI_WATCH_IN ? EPOLLIN : 0) |
	       (events & AVAHI_WATCH_OUT ? EPOLLOUT : 0) |
	       (events & AVAHI_WATCH_ERR ? EPOLLERR : 0) |
	       (events & AVAHI_WATCH_HUP ? EPOLLHUP : 0);
}

static uint32_t map_events_from_epoll(uint32_t events) {
	return (events & EPOLLIN ? AVAHI_WATCH_IN : 0) |
	       (events & EPOLLOUT ? AVAHI_WATCH_OUT : 0) |
	       (events & EPOLLERR ? AVAHI_WATCH_ERR : 0) |
	       (events & EPOLLHUP ? AVAHI_WATCH_HUP : 0);
}

// callback wrapper

static int watch_cb(sd_event_source * s, int fd, uint32_t revents, void * awatch) {
	auto w     = (AvahiWatch *)awatch;
	auto event = (AvahiWatchEvent)map_events_from_epoll(revents);
	w->callback(w, fd, event, w->userdata);
	return 0;
}

static int timeout_cb(sd_event_source * s, uint64_t usec, void * atimeout) {
	auto t = (AvahiTimeout *)atimeout;
	t->callback(t, t->userdata);
	return 0;
}

// api interface

AvahiWatch * watch_new(const AvahiPoll * api, int fd, AvahiWatchEvent events,
                       AvahiWatchCallback callback, void * userdata) {
	auto ep = (AvahiSDEventPoll *)api->userdata;
	assert(ep);

	auto w = new AvahiWatch;
	assert(w);

	w->ep             = ep;
	w->pollfd.fd      = fd;
	w->pollfd.events  = map_events_to_epoll(events);
	w->pollfd.revents = 0;
	w->callback       = callback;
	w->userdata       = userdata;
	w->ev_source      = nullptr;

	ep->watches.push_back(w);

	// watch with sd_event
	int r = sd_event_add_io(ep->event, &w->ev_source, fd, w->pollfd.events, watch_cb, w);
	if (r < 0) {
		ep->logger->error("watch io event: {}", strerror(-r));
		watch_free(w);
		return nullptr;
	}

	return w;
}

void watch_free(AvahiWatch * w) {
	// release sd event source
	if (w->ev_source) {
		sd_event_source_unref(w->ev_source);
		w->ev_source = nullptr;
	}

	// remove from the watch list
	w->ep->watches.remove(w);

	// free the watch
	delete w;
}

void watch_update(AvahiWatch * w, AvahiWatchEvent events) {
	// release the old event source
	sd_event_source_unref(w->ev_source);
	w->ev_source = nullptr;

	// update events to watch
	w->pollfd.events = map_events_to_epoll(events);

	// update the event source
	int r = sd_event_source_set_io_events(w->ev_source, w->pollfd.events);
	if (r < 0) {
		w->ep->logger->error("update io event: {}", strerror(-r));
		watch_free(w);
	}
}

AvahiWatchEvent watch_get_events(AvahiWatch * w) {
	return (AvahiWatchEvent)map_events_from_epoll(w->pollfd.events);
}

AvahiTimeout * timeout_new(const AvahiPoll * api, const struct timeval * tv,
                           AvahiTimeoutCallback callback, void * userdata) {
	auto ep = (AvahiSDEventPoll *)api->userdata;
	assert(ep);

	auto t = new AvahiTimeout;
	assert(t);

	t->ep        = ep;
	t->callback  = callback;
	t->userdata  = userdata;
	t->ev_source = nullptr;

	ep->timeouts.push_back(t);

	uint64_t accuracy = 500; // with max delay to 500us
	uint64_t usec     = 0;   // the tv provide a specific ts

	if (tv)
		usec = tv->tv_sec * 1e6 + tv->tv_usec;

	int r = sd_event_add_time(ep->event, &t->ev_source, CLOCK_MONOTONIC, usec, accuracy,
	                          timeout_cb, t);
	if (r < 0) {
		ep->logger->error("add timeout event: {}", strerror(-r));
		timeout_free(t);
		return nullptr;
	}

	return t;
}

void timeout_update(AvahiTimeout * t, const struct timeval * tv) {
	if (!tv)
		return;

	uint64_t usec = tv->tv_sec * 1e6 + tv->tv_usec; // the tv provide a specific ts
	int      r    = sd_event_source_set_time(t->ev_source, usec);
	if (r < 0) {
		t->ep->logger->error("add timeout event: {}", strerror(-r));
		timeout_free(t);
	}
}

void timeout_free(AvahiTimeout * t) {
	// release sd event source
	if (t->ev_source) {
		sd_event_source_unref(t->ev_source);
		t->ev_source = nullptr;
	}

	// remove from the watch list
	t->ep->timeouts.remove(t);

	// free the watch
	delete t;
}
