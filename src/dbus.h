#ifndef INCLUDE_DBUS_H
#define INCLUDE_DBUS_H

#include <string>
#include <vector>
#include <unordered_map>
#include <gio/gio.h>

#include "types.h"
#include "log.h"

inline const char * NOTIFY_DBUS_PATH = "/org/freedesktop/Notifications";
inline const char * NOTIFY_DBUS_NAME = "org.freedesktop.Notifications";
inline const char * NOTIFY_DBUS_IF   = "org.freedesktop.Notifications";

const unsigned int TIMEOUT_NOTIFY_PIN_MS = 60 * 1000; // ms
const unsigned int TIMEOUT_NOTIFY_MSG_MS = 5 * 1000;  // ms

const unsigned int TIMEOUT_DBUS_CALL_MS = 4 * 1000; // ms

class DbusUtils {
  private:
	GDBusConnection * bus_system  = nullptr;
	GDBusConnection * bus_session = nullptr;
	GCancellable *    cancellable = nullptr;

	std::shared_ptr<spdlog::logger> logger;

  public:
	DbusUtils();
	~DbusUtils();

	bool init();
	bool detach();

	// wrap the dbus call
	GVariant * call(SView dest, SView path, SView interface, SView member, GVariant * params,
	                SView rtype = "(v)", GBusType bus_type = G_BUS_TYPE_SYSTEM);

	GDBusProxy * get_proxy(SView dest, SView path, SView interface);

	bool       proxy_set_property(GDBusProxy * proxy, SView prop, GVariant * value);
	GVariant * proxy_get_property(GDBusProxy * proxy, SView prop);

	// desktop notifications
	guint32 notify(SView body, SView summary, SView app_name = "", SView app_icon = "",
	               guint32 replaces_id = 0, const std::vector<SView> actions = {},
	               const std::unordered_map<SView, GVariant *> hints   = {},
	               gint32                                      timeout = -1);
	bool    notify_close(guint32 id);

	// misc
	std::string get_hostname();
};

#endif
