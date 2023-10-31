#ifndef INCLUDE_DBUS_H
#define INCLUDE_DBUS_H

#include <string>
#include <gio/gio.h>

#include "types.h"
#include "log.h"
#include "wfd_types.h"

class DbusUtils {
  public:
	GDBusConnection * bus = nullptr;

	GDBusProxy * proxy_wpas    = nullptr;
	GDBusProxy * proxy_p2p_dev = nullptr;

	std::shared_ptr<spdlog::logger> logger;

  public:
	DbusUtils();
	~DbusUtils();

	bool init();
	bool load_proxies();
	bool setup_p2p(IEConfig & conf);
	bool detach();
	bool test();

	// wrap the dbus call
	GVariant * call(SView dest, SView path, SView interface, SView member, GVariant * params,
	                SView types = "(v)");

	bool       proxy_set_property(GDBusProxy * proxy, SView prop, GVariant * value);
	GVariant * proxy_get_property(GDBusProxy * proxy, SView prop);

	// common
	std::string get_hostname();

	// wpa_supplicant
	bool        wpas_is_p2p_capable();
	std::string wpas_get_p2p_opath();

	bool wpas_p2p_find(SView mode = "progressive");
	bool wpas_p2p_listen();
	bool wpas_p2p_connect(SView name);
	bool wpas_p2p_disconnect();

	void wpas_p2p_reset_IE();
	bool wpas_p2p_set_IE(IEConfig & conf);
	bool wpas_p2p_set_config(IEConfig & conf);
	bool wpas_p2p_setup_go(IEConfig & conf);

	void attach_wpas_p2p_signal();
};

#endif
