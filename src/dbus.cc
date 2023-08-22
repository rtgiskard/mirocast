#include "dbus.h"

DbusUtils::DbusUtils() {
	// log with sub category
	logger = spdlog::default_logger()->clone("dbus");
}

DbusUtils::~DbusUtils() {
	detach_event();

	sd_bus_unref(bus);
	bus = nullptr;
}

bool DbusUtils::init_and_attach_event(sd_event * event) {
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

	return true;
}

bool DbusUtils::detach_event() {
	int r = sd_bus_detach_event(bus);
	if (r < 0) {
		logger->warn("dbus failed to detach from event");
		return false;
	}
	return true;
}

char * DbusUtils::get_hostname() {
	sd_bus_error     err  = SD_BUS_ERROR_NULL;
	sd_bus_message * rep  = nullptr;
	const char *     name = nullptr;

	int r = sd_bus_call_method(bus,
	                           "org.freedesktop.hostname1",
	                           "/org/freedesktop/hostname1",
	                           "org.freedesktop.DBus.Properties",
	                           "Get",
	                           &err,
	                           &rep,
	                           "ss",
	                           "org.freedesktop.hostname1",
	                           "Hostname");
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
