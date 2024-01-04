#ifndef INCLUDE_WPAS_H
#define INCLUDE_WPAS_H

#include <string>
#include <vector>
#include <unordered_map>
#include <gio/gio.h>

#include "types.h"
#include "log.h"
#include "dbus.h"

#include "wfd_ie.h"
#include "wfd_ve.h"
#include "wfd_peer.h"

enum WpasProxyID {
	WPAS_PROXY_MAIN,
	WPAS_PROXY_WIFI,
	WPAS_PROXY_P2P,
	WPAS_PROXY_WPS,
	WPAS_PROXY_GROUP,
	WPAS_PROXY_PEER,
};

enum WPSMode {
	WPS_MODE_PIN,
	WPS_MODE_PBC,
};

enum GroupRole {
	GroupRole_NULL,
	GroupRole_GO,
	GroupRole_CLIENT,
};

inline constexpr SView IFNAME_REGEX_WIFI = "(^wlp.*)|(^wlan.*)";
inline constexpr SView IFNAME_REGEX_P2P  = "^p2p-((wlp.*)|(wlan.*))-\\d+";

inline const char * WPAS_DBUS_PATH     = "/fi/w1/wpa_supplicant1";
inline const char * WPAS_DBUS_NAME     = "fi.w1.wpa_supplicant1";
inline const char * WPAS_DBUS_IF       = "fi.w1.wpa_supplicant1";
inline const char * WPAS_DBUS_IF_WIFI  = "fi.w1.wpa_supplicant1.Interface";
inline const char * WPAS_DBUS_IF_WPS   = "fi.w1.wpa_supplicant1.Interface.WPS";
inline const char * WPAS_DBUS_IF_P2P   = "fi.w1.wpa_supplicant1.Interface.P2PDevice";
inline const char * WPAS_DBUS_IF_PEER  = "fi.w1.wpa_supplicant1.Peer";
inline const char * WPAS_DBUS_IF_GROUP = "fi.w1.wpa_supplicant1.Group";

const uint IP_CHECK_DHCP_TIMEOUT_SECOND = 20;

class WfdP2P;

struct GroupInfo {
	bool      nego_lock = false;
	GroupRole role      = GroupRole_NULL;

	guint32 watchdog_id = 0; // on GO nego success, group should be started in time

	std::string path_if;    // current group interface path
	std::string path_group; // current group path
	std::string path_peer;  // current peer path

	std::unordered_map<std::string, std::string> path_to_ifname;
};

class WPASupplicant {
  public:
	P2PSettings * conf = nullptr;
	std::string   device_name; // for VendorExtention

	WfdP2P * wfd_p2p = nullptr; // reference to the parent

	// once wpas changed the managed state, this shoud be toggled
	bool p2p_nm_managed_toggled = false;

	DbusUtils *    dbus        = nullptr;
	GCancellable * cancellable = nullptr;

	WfdPeerManager peer_mgr;

	guint32 notification_id     = 0;
	guint32 notification_source = 0;

	// TODO: auto cancel wps on timeout, [no auto cancel]
	guint32 wps_provision_source = 0;

	// PIN from ProvisionDiscoveryRequestDisplayPin, takes priority on p2p_connect
	std::string wps_pin_request;

	GroupInfo go_info;

	std::shared_ptr<spdlog::logger> logger;

  public:
	WPASupplicant(P2PSettings * conf, SView name, DbusUtils * dbus = nullptr);
	~WPASupplicant();

	bool test();

	bool setup_p2p();
	void attach_signals();
	void attach_GO_signals();
	void p2p_setup_routine();
	bool reset_p2p();

	bool hack_on_setup();
	bool hack_on_reset();

	bool manage_p2p_from_NM();
	bool manage_p2p_with_NM();

	GDBusProxy * get_proxy_by_id(WpasProxyID id, SView path = "");
	std::string  get_obj_path(SView ifname_regex = IFNAME_REGEX_WIFI);
	std::string  get_ifname(SView path);
	std::string  get_peer_name(SView path);
	guint32      get_peer_port(SView path);
	guint32      get_frequency();
	bool         create_interface(SView ifname);
	bool         remove_interface(SView path);
	bool         is_p2p_interface_present();
	bool         is_p2p_capable();
	GVariant *   gvariant_from_VE(VendorExtention & ve);

	bool wpas_dbus_call(SView cmd, GVariant * v, WpasProxyID id);
	bool wpas_cli_run(SView cmd);

	bool p2p_find(SView mode = "start_with_full");
	bool p2p_stop_find();
	bool p2p_listen();
	bool p2p_invite(SView peer_path);
	bool p2p_connect(SView peer_path);
	bool p2p_disconnect();
	bool p2p_flush();

	bool p2p_set_IE();
	void p2p_reset_IE();
	bool p2p_set_config();
	void p2p_reset_config();
	bool p2p_start_WPS(WPSMode mode, SView info);
	bool p2p_cancel_WPS();

	bool p2p_setup_GO();
	bool p2p_remove_GO();
	bool p2p_set_GO_VendorExtension();
	bool p2p_remove_all_GO_interfaces();

	bool stop_dhcp_server();
	bool run_dhcp_on_interface(SView ifname);

	bool get_peer_rtsp_conn_info(std::string peer_path, std::string & addr, int & port);

	bool notify_pin(SView pin, SView peer = "");
	bool notify_closed(SView peer);
	bool notify_connected(SView peer);
};

#endif
