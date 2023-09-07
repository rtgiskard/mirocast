#include <cassert>
#include <concepts>
#include <sys/time.h>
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

static uint64_t abs_timeval_to_rel_us(const timeval * tv) {
	if (!tv || ((tv->tv_sec == 0) && (tv->tv_usec == 0)))
		return 0;

	timeval now;
	gettimeofday(&now, NULL);

	if ((tv->tv_sec < now.tv_sec) || (tv->tv_sec == now.tv_sec && tv->tv_usec <= now.tv_usec))
		return 0;

	return (tv->tv_sec - now.tv_sec) * 1e6 + (tv->tv_usec - now.tv_usec);
}

template <typename T>
concept WT = std::same_as<T, AvahiWatch> || std::same_as<T, AvahiTimeout>;

template <WT T>
static void free_list_node(T * node, std::list<T *> & nodes) {
	// release sd event source
	if (node->ev_source) {
		sd_event_source_set_enabled(node->ev_source, SD_EVENT_OFF);
		sd_event_source_unref(node->ev_source);
		node->ev_source = nullptr;
	}

	// remove from the watch list
	nodes.remove(node);

	// free the watch
	delete node;
}

// callback wrapper

static int watch_cb(sd_event_source * s, int fd, uint32_t revents, void * awatch) {
	auto w     = (AvahiWatch *)awatch;
	auto event = (AvahiWatchEvent)map_events_from_epoll(revents);
	w->ep->logger->trace("on watch_cb: fd({}), rev: {:x}", fd, (uint)event);
	w->callback(w, fd, event, w->userdata);
	return 0;
}

static int timeout_cb(sd_event_source * s, uint64_t usec, void * atimeout) {
	auto t = (AvahiTimeout *)atimeout;
	t->ep->logger->trace("on timeout_cb");
	t->callback(t, t->userdata);
	return 0;
}

// api interface

void watch_free(AvahiWatch * w) {
	w->ep->logger->trace("on watch free");
	free_list_node(w, w->ep->watches);
}

void timeout_free(AvahiTimeout * t) {
	t->ep->logger->trace("on timeout free");
	free_list_node(t, t->ep->timeouts);
}

AvahiWatch * watch_new(const AvahiPoll * api, int fd, AvahiWatchEvent events,
                       AvahiWatchCallback callback, void * userdata) {
	auto ep = (AvahiSDEventPoll *)api->userdata;
	assert(ep);

	auto ev = map_events_to_epoll(events);
	ep->logger->trace("on watch new: fd({}), events: {:x}", fd, ev);

	auto w = new AvahiWatch;
	assert(w);

	w->ep        = ep;
	w->callback  = callback;
	w->userdata  = userdata;
	w->ev_source = nullptr;

	ep->watches.push_back(w);

	// watch with sd_event
	int r = sd_event_add_io(ep->event, &w->ev_source, fd, ev, watch_cb, w);
	if (r < 0) {
		ep->logger->error("watch io event: {}", strerror(-r));
		watch_free(w);
		return nullptr;
	}

	return w;
}

void watch_update(AvahiWatch * w, AvahiWatchEvent events) {
	w->ep->logger->trace("on watch update");

	// release the old event source
	sd_event_source_unref(w->ev_source);
	w->ev_source = nullptr;

	// update the event source
	int r = sd_event_source_set_io_events(w->ev_source, map_events_to_epoll(events));
	if (r < 0) {
		w->ep->logger->error("update io event: {}", strerror(-r));
		watch_free(w);
	}
}

AvahiWatchEvent watch_get_events(AvahiWatch * w) {
	w->ep->logger->trace("watch get io events");
	uint32_t revents;
	sd_event_source_get_io_revents(w->ev_source, &revents);
	return (AvahiWatchEvent)map_events_from_epoll(revents);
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

	// the tv provide a specific ts
	ep->logger->trace("on timeout new: {}us", abs_timeval_to_rel_us(tv));

	// with max delay to 50us
	int r = sd_event_add_time_relative(ep->event, &t->ev_source, CLOCK_MONOTONIC,
	                                   abs_timeval_to_rel_us(tv), 50, timeout_cb, t);
	if (r < 0) {
		ep->logger->error("add timeout event: {}", strerror(-r));
		timeout_free(t);
		return nullptr;
	}

	return t;
}

void timeout_update(AvahiTimeout * t, const struct timeval * tv) {
	t->ep->logger->trace("on timeout update");

	if (!tv) {
		t->ep->logger->warn("timeout update with timeval=null!");
		return;
	}

	int r = sd_event_source_set_time_relative(t->ev_source, abs_timeval_to_rel_us(tv));
	if (r < 0) {
		t->ep->logger->error("add timeout event: {}", strerror(-r));
		timeout_free(t);
	}
}
