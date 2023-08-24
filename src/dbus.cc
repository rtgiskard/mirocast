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

int DbusUtils::call(SView dest, SView path, SView interface, SView member,
                    sd_bus_message *& reply, SView types, ...) {

	sd_bus_error err = SD_BUS_ERROR_NULL;

	// pass the variadic params with libc:va_*
	va_list ap;
	va_start(ap, types);
	int r = sd_bus_call_methodv(bus, dest.data(), path.data(), interface.data(),
	                            member.data(), &err, &reply, types.data(), ap);
	va_end(ap);

	if (r < 0) {
		logger->error("failed to call method: {}:{}:{}", path, interface, member);
	}

	// release
	sd_bus_error_free(&err);

	return r;
}

std::string DbusUtils::get_hostname() {
	std::string      name_ret;
	const char *     name  = nullptr;
	sd_bus_message * reply = nullptr;

	int r =
		call("org.freedesktop.hostname1", "/org/freedesktop/hostname1", DBUS_IF_PROPERTIES,
	         "Get", reply, "ss", "org.freedesktop.hostname1", "Hostname");

	if (r < 0)
		return nullptr;

	r = sd_bus_message_enter_container(reply, 'v', "s");
	if (r < 0)
		return nullptr;

	r = sd_bus_message_read(reply, "s", &name);
	if (r < 0)
		logger->warn("dbus message extract failed!");
	else
		name_ret = static_cast<std::string>(name);

	// free the message
	sd_bus_message_unref(reply);

	return name_ret;
}

bool DbusUtils::wpas_is_p2p_capable() { return false; }
