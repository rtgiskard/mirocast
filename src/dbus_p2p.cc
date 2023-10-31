#include "dbus.h"

static void on_wpas_p2p_signal(GDBusProxy * proxy, gchar * sender_name, gchar * signal_name,
                               GVariant * parameters, gpointer user_data) {
	auto dbus   = (DbusUtils *)user_data;
	auto logger = dbus->logger;

	g_autofree gchar * parameters_str = g_variant_print(parameters, TRUE);

	logger->debug("*** Received Signal: {}: {}", signal_name, parameters_str);
}

void DbusUtils::attach_wpas_p2p_signal() {
	g_signal_connect(proxy_p2p_dev, "g-signal", G_CALLBACK(on_wpas_p2p_signal), this);
}
