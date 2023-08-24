#include <algorithm>
#include <csignal>
#include <string>
#include <systemd/sd-bus.h>
#include <systemd/sd-event.h>

#include "service.h"

// signals to handle
static const std::vector<int> SIGNALS = {SIGINT, SIGTERM, SIGQUIT, SIGHUP, SIGPIPE};

int signal_handler(sd_event_source * s, const struct signalfd_siginfo * si, void * ud) {
	// TODO: not triggered
	MrService * service = static_cast<MrService *>(ud);
	spdlog::info("get signal: {}({})", strsignal(si->ssi_signo), si->ssi_signo);
	service->exit();
	return 0;
}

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
		int r = sd_event_add_signal(event, &ss, sig, signal_handler, this);
		if (r < 0) {
			logger->warn("failed to register signal handler: {}({})", strsignal(sig), sig);
			continue;
		}

		sd_event_source_set_priority(ss, 100);
		sd_event_source_set_floating(ss, true); // ref dir: event -> source (floating)
		sd_event_source_unref(ss);              // release the temporary ev source
	}

	return true;
}

bool MrService::init() {
	logger->debug("init");
	int r;

	r = sd_event_default(&event);
	if (r < 0) {
		logger->error("failed to set default event loop");
		return false;
	}

	r = sd_event_set_watchdog(event, true);
	if (r < 0) {
		logger->error("failed to set service watchdog");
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

	// release ref
	sd_event_unref(event);
	if (wfd_cli)
		g_object_unref(wfd_cli);

	// release signal sources
	std::ranges::for_each(signal_sources, sd_event_source_unref);
	signal_sources.clear();

	// reset
	event   = nullptr;
	wfd_cli = nullptr;

	return true;
}
