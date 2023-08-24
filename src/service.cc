#include <algorithm>
#include <csignal>
#include <string>
#include <systemd/sd-bus.h>
#include <systemd/sd-event.h>

#include "handler.h"
#include "service.h"

// signals to handle
static const std::vector<int> SIGNALS = {SIGINT, SIGTERM, SIGQUIT, SIGHUP, SIGPIPE};

MrService::MrService() {
	// log with sub category
	logger = spdlog::default_logger()->clone("service");
}

MrService::~MrService() { exit(); }

bool MrService::attach_signal_handler(sd_event * event, std::vector<int> signals) {
	sigset_t          mask;
	sd_event_source * ss;

	for (auto sig : signals) {
		// block signal before attach the handler
		sigemptyset(&mask);
		sigaddset(&mask, sig);
		sigprocmask(SIG_BLOCK, &mask, NULL);

		// register signal handler to event loop
		int r = sd_event_add_signal(event, &ss, sig, service_on_signal, this);
		if (r < 0) {
			logger->warn("register signal {}: {}", strsignal(sig), strerror(-r));
			continue;
		}

		sd_event_source_set_priority(ss, 100);  // low-priority to allow others handle first
		sd_event_source_set_floating(ss, true); // ref dir: event -> source (floating)
		sd_event_source_unref(ss);              // release the temporary ev source
	}

	return true;
}

bool MrService::timeout_add(uint timeout_us, sd_event_time_handler_t handler,
                            void * userdata) {
	// timeout with default accuracy(250ms)
	int r = sd_event_add_time_relative(event, nullptr, CLOCK_MONOTONIC, timeout_us, 0,
	                                   handler, userdata);
	return r < 0;
}

bool MrService::init() {
	logger->debug("init");
	int r;

	r = sd_event_default(&event);
	if (r < 0) {
		logger->error("allocate default evloop: {}", strerror(-r));
		return false;
	}

	r = sd_event_set_watchdog(event, true);
	if (r < 0) {
		logger->error("evloop set watchdog: {}", strerror(-r));
		return false;
	}

	dbus.init_and_attach_event(event);
	attach_signal_handler(event, SIGNALS);

	return true;
}

int MrService::run() {
	logger->debug("run");

	wfd_p2p.init_nm_client();
	wfd_p2p.get_wifi_p2p_device();

	logger->info("hostname: {}", dbus.get_hostname());
	logger->info("wifi p2p: {}", dbus.wpas_is_p2p_capable());

	// exit after 2s
	timeout_add(2e6, service_timeout_exit, this);

	// run the event loop
	return sd_event_loop(event);
}

bool MrService::exit() {
	if (!event)
		return true;

	logger->debug("exit");

	// dbus detach first
	dbus.detach_event();

	// stop the loop
	sd_event_exit(event, 0);
	sd_event_unref(event);
	event = nullptr;

	// free wfd_cli
	if (wfd_cli) {
		g_object_unref(wfd_cli);
		wfd_cli = nullptr;
	}

	// release signal sources
	std::ranges::for_each(ev_pool, sd_event_source_unref);
	ev_pool.clear();

	return true;
}
