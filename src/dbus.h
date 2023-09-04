#ifndef INCLUDE_DBUS_H
#define INCLUDE_DBUS_H

#include <string>
#include <gio/gio.h>

#include "types.h"
#include "log.h"

struct P2PDevConfig {
	std::string name;
};

class DbusUtils {
  private:
	GDBusConnection * bus = nullptr;

	GDBusProxy * proxy_wpas    = nullptr;
	GDBusProxy * proxy_p2p_dev = nullptr;

	std::shared_ptr<spdlog::logger> logger;

  public:
	DbusUtils();
	~DbusUtils();

	bool init();
	bool load_proxies();
	bool detach();

	// the callback
	static void on_dbus_get_cb(GObject * src, GAsyncResult * res, gpointer userdata);

	// wrap the dbus call
	GVariant * call(SView dest, SView path, SView interface, SView member, GVariant * params,
	                SView types);

	// common
	std::string get_hostname();

	// wpa_supplicant
	bool        wpas_is_p2p_capable();
	std::string wpas_p2p_get_interface();
	bool        wpas_p2p_find(SView mode = "progressive");
	bool        wpas_p2p_set_name(SView name);
	bool        wpas_p2p_set_config(P2PDevConfig conf);
	bool        wpas_p2p_listen();
	bool        wpas_p2p_connect(SView name);
	bool        wpas_p2p_disconnect();
};

#endif
