#include "dbus.h"

const uint   DBUS_CALL_TIMEOUT_US = 4 * 1000 * 1000; // unit: us
const char * DBUS_IF_PROPERTIES   = "org.freedesktop.DBus.Properties";
const char * WPAS_DBUS_PATH       = "/fi/w1/wpa_supplicant1";
const char * WPAS_DBUS_INTERFACE  = "fi.w1.wpa_supplicant1";

DbusUtils::DbusUtils() {
	// log with sub category
	logger = spdlog::default_logger()->clone("dbus");
}

DbusUtils::~DbusUtils() {
	if (!bus) {
		detach_event();

		sd_bus_unref(bus);
		bus = nullptr;
	}
}

bool DbusUtils::init_and_attach_event(sd_event * event) {
	logger->debug("init and attach to event loop");
	int r;

	r = sd_bus_default_system(&bus);
	if (r < 0) {
		logger->error("failed to connect to system bus");
		return false;
	}

	r = sd_bus_attach_event(bus, event, 0);
	if (r < 0) {
		logger->error("failed to attach dbus connection to event loop");
		return false;
	}

	// NOTE: the unit is us rather than ms
	sd_bus_set_method_call_timeout(bus, DBUS_CALL_TIMEOUT_US);

	return true;
}

bool DbusUtils::detach_event() {
	if (!bus)
		return true;

	logger->debug("detach from event loop");

	int r = sd_bus_detach_event(bus);
	if (r < 0) {
		logger->warn("dbus failed to detach from event");
		return false;
	}
	return true;
}

bool DbusUtils::call(SView dest, SView path, SView interface, SView member,
                     sd_bus_message * reply, SView types, ...) {
	return false;
}

char * DbusUtils::get_hostname() {
	sd_bus_error     err  = SD_BUS_ERROR_NULL;
	sd_bus_message * rep  = nullptr;
	const char *     name = nullptr;

	int r = sd_bus_call_method(bus, "org.freedesktop.hostname1", "/org/freedesktop/hostname1",
	                           DBUS_IF_PROPERTIES, "Get", &err, &rep, "ss",
	                           "org.freedesktop.hostname1", "Hostname");
	if (r < 0)
		return nullptr;

	r = sd_bus_message_enter_container(rep, 'v', "s");
	if (r < 0)
		return nullptr;

	r = sd_bus_message_read(rep, "s", &name);
	if (r < 0)
		name = "undefined";

	return name ? strdup(name) : nullptr;
}

bool DbusUtils::wpas_is_p2p_capable() { return false; }
