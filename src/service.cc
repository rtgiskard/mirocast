#include <algorithm>
#include <glib-unix.h>

#include "handler.h"
#include "service.h"
#include "wfd_p2p.h"

// signals to handle
static const std::vector<int> SIGNALS = {SIGINT, SIGTERM, SIGHUP};

MrService::MrService(ServiceSettings conf) : conf(conf), wfd_p2p{&dbus} {
	// log with sub category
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

bool MrService::attach_signal_handler(std::vector<int> signals) {
	for (auto sig : signals) {
		auto ud = new SigData{.sig = sig, .service = this};
		g_unix_signal_add(sig, service_on_signal, ud);
	}

	return true;
}

bool MrService::init() {
	logger->debug(">> init ..");

	if (loop) {
		logger->warn("already init");
		return false;
	}

	loop = g_main_loop_new(nullptr, false);

	attach_signal_handler(SIGNALS);

	dbus.init();
	mdns.init(conf);
	wfd_p2p.init();

	return true;
}

int MrService::run() {
	logger->debug(">> run ..");

	if (is_running())
		return 0;

	// TODO: init client on p2p connect
	// . how to free it
	// . work with glib mainloop only
	wfd_cli = wfd_client_new();

	// run the event loop
	g_main_loop_run(loop);
	return 0;
}

int MrService::test() {
	logger->debug(">> test ..");

	dbus.test();
	mdns.test();
	wfd_p2p.test();

	// exit after 4s
	g_timeout_add(4000, service_timeout_exit, this);

	// run event loop once, wait ev with timeout 2s
	g_main_loop_run(loop);
	return true;
}

bool MrService::exit() {
	logger->debug(">> exit ..");

	if (!loop)
		return true;

	// free mdns before event
	mdns.free_client();

	// dbus detach first
	dbus.detach();

	// stop the loop
	g_main_loop_quit(loop);
	g_main_loop_unref(loop);
	loop = nullptr;

	// free wfd_cli
	if (wfd_cli) {
		g_object_unref(wfd_cli);
		wfd_cli = nullptr;
	}

	// release signal sources
	for (auto source : sources) {
		auto sid = g_source_get_id(source);
		g_source_remove(sid);
		g_source_unref(source);
	}
	sources.clear();

	return true;
}
