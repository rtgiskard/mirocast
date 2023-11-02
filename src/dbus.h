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
	GDBusProxy * proxy_if_base = nullptr;
	GDBusProxy * proxy_if_p2p  = nullptr;

	GCancellable * cancellable = nullptr;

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
	bool        run_dhcp_on_interface(SView ifname);

	// wpa_supplicant
	bool         wpas_is_p2p_capable();
	std::string  wpas_get_obj_path(SView name_regex = "(^wlp.*)|(^wlan.*)");
	std::string  wpas_get_ifname(SView path);
	bool         wpas_remove_interface(SView path);
	GDBusProxy * wpas_load_proxy(SView path, SView interface);

	bool wpas_p2p_find(SView mode = "progressive");
	bool wpas_p2p_listen();
	bool wpas_p2p_connect(SView name);
	bool wpas_p2p_disconnect();

	void wpas_p2p_reset_IE();
	bool wpas_p2p_set_IE(IEConfig & conf);
	bool wpas_p2p_set_config(IEConfig & conf);
	bool wpas_p2p_setup_GO(IEConfig & conf);
	bool wpas_p2p_stop_GO();
	bool wpas_p2p_flush();
	bool wpas_p2p_remove_all_GO_interfaces();

	void attach_wpas_p2p_signal();
};

#endif
