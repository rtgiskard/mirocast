#include "wfd_mice.h"

WfdMICE::WfdMICE() {
	// log with sub category
	logger = spdlog::default_logger()->clone("wfd_mice");

	// init gstreamer for gstreamer rtsp
	gst_init(nullptr, nullptr);
}

WfdMICE::~WfdMICE() { detach(); }

bool WfdMICE::attach(SView addr, int port) {

	if (server) {
		logger->warn("already attached!");
		return false;
	}

	server = g_socket_listener_new();

	// TODO: listen on all interface
	GError * error = nullptr;
	g_socket_listener_add_inet_port(server, port, nullptr, &error);
	if (error) {
		logger->error("failed to init nm client: {}", error->message);
		g_error_free(error);

		g_object_unref(server);
		server = nullptr;

		return false;
	}

	logger->info("mice on: {}:{}", addr, port);

	// TODO: init client on p2p connect
	// . how to free it
	// . work with glib mainloop only
	wfd_cli = wfd_client_new();

	return true;
}

void WfdMICE::detach() {
	if (wfd_cli) {
		g_object_unref(wfd_cli);
		wfd_cli = nullptr;
	}

	if (server) {
		g_socket_listener_close(server);
		g_object_unref(server);
		server = nullptr;
	}
}
