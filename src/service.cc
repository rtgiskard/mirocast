#include <glib-unix.h>
#include <errno.h>

#include "service.h"

// signals to handle
static const std::vector<int> SIGNALS = {SIGINT, SIGTERM, SIGHUP};

MrService::MrService(ServiceSettings * s) : settings(s) {
	logger = spdlog::default_logger()->clone("service");
}

MrService::~MrService() {
	if (is_running())
		exit();
}

bool MrService::is_running() {
	if (!loop)
		return false;

	return g_main_loop_is_running(loop);
}

bool MrService::check_settings() {
	if (settings->mice_port != 7250)
		logger->warn("settings: mice control port is not the standard 7250/tcp, cur: {}",
		             settings->mice_port);

	if (settings->name.length() == 0) {
		logger->info("service name empty, trying to get hostname");

		char buffer[28];
		int  ret = gethostname(buffer, sizeof(buffer));
		if (ret == -1)
			switch (errno) {
			case ENAMETOOLONG:
				logger->warn("hostname too long, truncated");
				break;
			default:
				logger->error("failed to get hostname");
				return false;
			}

		// anyway, the buffer must be null-terminated(in case it's too long)
		buffer[sizeof(buffer) - 1] = 0;
		settings->name             = buffer;
	}

	return true;
}

bool MrService::init() {
	logger->debug(">> init ..");

	if (loop) {
		logger->warn("already init");
		return false;
	}

	if (!check_settings()) {
		logger->error("abort on invalid settings");
		return false;
	}

	// create the default loop before sub module init
	loop = g_main_loop_new(nullptr, false);

	attach_signal_handler(SIGNALS);

	// create and init sub module
	mdns = new MDnsUtils();
	mdns->init(settings);

	mice = new WfdMICE(settings);

	if (!settings->no_p2p) {
		dbus = new DbusUtils();
		dbus->init();

		wfd_p2p = new WfdP2P(dbus);
		wfd_p2p->init(settings);
	}

	return true;
}

int MrService::run() {
	logger->debug(">> run ..");

	if (!loop)
		return 1;

	if (is_running())
		return 2;

	if (!settings->no_p2p) {
		// load dbus proxies
		dbus->load_proxies();

		// setup wifi p2p related
		wfd_p2p->start();
	}

	// mice listen bind
	mice->attach("0.0.0.0", settings->mice_port);

	// run the event loop
	g_main_loop_run(loop);
	return 0;
}

int MrService::test() {
	logger->debug(">> test ..");

	// prepare
	if (dbus)
		dbus->load_proxies();
	if (wfd_p2p)
		wfd_p2p->start();

	// test
	if (dbus)
		dbus->test();
	if (mdns)
		mdns->test();
	if (wfd_p2p)
		wfd_p2p->test();

	// the timeout callback handler
	auto on_timeout_exit = [](void * data) {
		assert(data != nullptr);
		auto service = static_cast<MrService *>(data);

		service->logger->info("on service timeout exit");
		service->exit();
		return G_SOURCE_REMOVE;
	};

	// exit after 2s
	g_timeout_add(2000, on_timeout_exit, this);

	// run event loop once, wait ev with timeout 2s
	g_main_loop_run(loop);
	return true;
}

bool MrService::exit() {
	logger->debug(">> exit ..");

	if (!loop)
		return true;

	if (mice) {
		// detach mice service
		mice->detach();
		delete mice;
		mice = nullptr;
	}

	if (mdns) {
		// free mdns before evpoll/loop
		mdns->free_client();
		delete mdns;
		mdns = nullptr;
	}

	if (wfd_p2p) {
		// reset wfd p2p related
		wfd_p2p->stop();
		delete wfd_p2p;
		wfd_p2p = nullptr;
	}

	if (dbus) {
		// dbus detach first
		dbus->detach();
		delete dbus;
		dbus = nullptr;
	}

	// stop the loop
	g_main_loop_quit(loop);
	g_main_loop_unref(loop);
	loop = nullptr;

	// release signal sources
	for (auto source : sources) {
		auto sid = g_source_get_id(source);
		g_source_remove(sid);
		g_source_unref(source);
	}
	sources.clear();

	return true;
}

bool MrService::attach_signal_handler(std::vector<int> signals) {
	// data wrapper for cb
	struct SignalData {
		int         sig;
		MrService * service;
	};

	// the cb handler
	auto on_signal_cb = [](void * data) {
		assert(data != nullptr);
		auto sd = static_cast<SignalData *>(data);

		if (sd->service->is_running()) {
			sd->service->logger->info("get signal: {}({})", strsignal(sd->sig), sd->sig);
			sd->service->exit();
		}

		delete sd;
		return G_SOURCE_REMOVE;
	};

	// attach handler
	for (auto sig : signals) {
		auto data = new SignalData{.sig = sig, .service = this};
		g_unix_signal_add(sig, on_signal_cb, data);
	}

	return true;
}
