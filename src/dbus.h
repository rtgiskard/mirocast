#ifndef INCLUDE_DBUS_H
#define INCLUDE_DBUS_H

#include <string>
#include <vector>
#include <gio/gio.h>

#include "types.h"
#include "log.h"
#include "wfd_ie.h"
#include "wfd_vea.h"
#include "wfd_peer.h"

enum WpasProxyID {
	WPAS_PROXY_MAIN,
	WPAS_PROXY_BASE,
	WPAS_PROXY_P2P,
	WPAS_PROXY_GROUP,
	WPAS_PROXY_PEER,
};

inline constexpr SView IFNAME_REGEX_WIFI = "(^wlp.*)|(^wlan.*)";
inline constexpr SView IFNAME_REGEX_P2P  = "^p2p-((wlp.*)|(wlan.*))-\\d+";

inline const char * WPAS_DBUS_PATH     = "/fi/w1/wpa_supplicant1";
inline const char * WPAS_DBUS_NAME     = "fi.w1.wpa_supplicant1";
inline const char * WPAS_DBUS_IF       = "fi.w1.wpa_supplicant1";
inline const char * WPAS_DBUS_IF_BASE  = "fi.w1.wpa_supplicant1.Interface";
inline const char * WPAS_DBUS_IF_P2P   = "fi.w1.wpa_supplicant1.Interface.P2PDevice";
inline const char * WPAS_DBUS_IF_PEER  = "fi.w1.wpa_supplicant1.Peer";
inline const char * WPAS_DBUS_IF_GROUP = "fi.w1.wpa_supplicant1.Group";

inline const char * NOTIFY_DBUS_PATH = "/org/freedesktop/Notifications";
inline const char * NOTIFY_DBUS_NAME = "org.freedesktop.Notifications";
inline const char * NOTIFY_DBUS_IF   = "org.freedesktop.Notifications";

const uint DBUS_CALL_TIMEOUT_MS = 4 * 1000;  // unit: ms
const uint NOTIFY_PIN_TIMEOUT   = 60 * 1000; // ms
const uint NOTIFY_MSG_TIMEOUT   = 5 * 1000;  // ms

class DbusUtils {
  public:
	GDBusConnection * bus_system  = nullptr;
	GDBusConnection * bus_session = nullptr;
	GCancellable *    cancellable = nullptr;

	IEConfig * ie_conf = nullptr;

	guint32 notification_id     = 0;
	guint32 notification_source = 0;

	std::map<std::string, std::string> GO_path_to_name_map;
	std::string                        GO_path;
	WfdPeerManager                     peer_mgr;

	std::shared_ptr<spdlog::logger> logger;

  public:
	DbusUtils();
	~DbusUtils();

	bool init();
	bool setup_p2p(IEConfig & conf);
	bool detach();
	bool test();

	// wrap the dbus call
	GVariant * call(SView dest, SView path, SView interface, SView member, GVariant * params,
	                SView rtype = "(v)", GBusType bus_type = G_BUS_TYPE_SYSTEM);

	bool       proxy_set_property(GDBusProxy * proxy, SView prop, GVariant * value);
	GVariant * proxy_get_property(GDBusProxy * proxy, SView prop);

	// common
	std::string get_hostname();
	bool        run_dhcp_on_interface(SView ifname);

	// desktop notifications
	guint32 notify(SView body, SView summary, SView app_name = "", SView app_icon = "",
	               guint32 replaces_id = 0, const std::vector<SView> actions = {},
	               const std::map<SView, GVariant *> hints = {}, gint32 timeout = -1);
	bool    notify_close(guint32 id);

	// wpa_supplicant
	bool         wpas_is_p2p_capable();
	std::string  wpas_get_obj_path(SView name_regex = IFNAME_REGEX_WIFI);
	std::string  wpas_get_ifname(SView path);
	GDBusProxy * wpas_get_proxy(SView path, SView interface);
	GDBusProxy * wpas_get_proxy_by_id(WpasProxyID id, SView path = "");
	bool         wpas_remove_interface(SView path);

	bool wpas_p2p_find(SView mode = "progressive");
	bool wpas_p2p_listen();
	bool wpas_p2p_connect(SView name);
	bool wpas_p2p_disconnect();

	void wpas_p2p_reset_IE();
	bool wpas_p2p_set_IE(IEConfig & conf);
	bool wpas_p2p_set_config(IEConfig & conf);
	bool wpas_p2p_setup_GO();
	bool wpas_p2p_stop_GO();
	bool wpas_p2p_flush();

	bool wpas_p2p_set_WPSVendorExtension();
	bool wpas_p2p_remove_all_GO_interfaces();

	bool wpas_notify_pin(SView pin);
	bool wpas_notify_closed(SView peer);
	bool wpas_notify_connected(SView peer);

	void attach_wpas_signals();
};

#endif
