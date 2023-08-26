#include "dbus.h"

const uint   DBUS_CALL_TIMEOUT_US = 4 * 1000 * 1000; // unit: us
const char * DBUS_IF_PROPERTIES   = "org.freedesktop.DBus.Properties";

const char * WPAS_DBUS_NAME         = "fi.w1.wpa_supplicant1";
const char * WPAS_DBUS_PATH         = "/fi/w1/wpa_supplicant1";
const char * WPAS_DBUS_IF           = WPAS_DBUS_NAME;
const char * WPAS_DBUS_PATH_DEV_P2P = "/fi/w1/wpa_supplicant1/Interfaces/0";
const char * WPAS_DBUS_IF_DEV_P2P   = "fi.w1.wpa_supplicant1.Interface.P2PDevice";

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
	logger->debug("init and attach to evloop");

	if (bus) {
		logger->warn("already init");
		return false;
	}

	int r = sd_bus_default_system(&bus);
	if (r < 0) {
		logger->error("connect to system bus: {}", strerror(-r));
		return false;
	}

	r = sd_bus_attach_event(bus, event, 0);
	if (r < 0) {
		logger->error("attach to evloop: {}", strerror(-r));
		return false;
	}

	// NOTE: the unit is us rather than ms
	sd_bus_set_method_call_timeout(bus, DBUS_CALL_TIMEOUT_US);

	return true;
}

bool DbusUtils::detach_event() {
	if (!bus)
		return true;

	logger->debug("detach from evloop");

	int r = sd_bus_detach_event(bus);
	if (r < 0) {
		logger->error("detach from evloop: {}", strerror(-r));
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
	if (r < 0)
		logger->error("method: {}:{}, {}", path, member, strerror(-r));
	va_end(ap);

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
		logger->warn("dbus message extract: {}", strerror(-r));
	else {
		r = sd_bus_message_read(reply, "s", &name);
		if (r < 0)
			logger->warn("dbus message extract: {}", strerror(-r));
		else
			name_ret = static_cast<std::string>(name); // cast and copy
	}

	sd_bus_message_unref(reply);
	return name_ret;
}

bool DbusUtils::wpas_is_p2p_capable() {
	std::vector<std::string> caps;

	sd_bus_message * reply = nullptr;
	char **          attrs = nullptr;

	int r = call(WPAS_DBUS_NAME, WPAS_DBUS_PATH, DBUS_IF_PROPERTIES, "Get", reply, "ss",
	             WPAS_DBUS_IF, "Capabilities");
	if (r < 0)
		goto error;

	r = sd_bus_message_enter_container(reply, 'v', "as");
	if (r < 0) {
		logger->warn("dbus message extract: {}", strerror(-r));
		goto error;
	}

	r = sd_bus_message_read_strv(reply, &attrs);
	if (r < 0) {
		logger->warn("dbus message extract: {}", strerror(-r));
		goto error;
	}

	for (char ** attr = attrs; *attr; ++attr)
		caps.emplace_back(*attr);

error:
	sd_bus_message_unref(reply);
	return (std::ranges::find(caps, "p2p") != caps.end());
}

bool DbusUtils::wpas_p2p_find(SView mode) {
	sd_bus_message * reply = nullptr;

	// TODO: p2p_find
	int r = call(WPAS_DBUS_NAME, WPAS_DBUS_PATH_DEV_P2P, WPAS_DBUS_IF_DEV_P2P, "Find", reply,
	             "a{sv}", "DiscoveryType", mode);
	if (r < 0) {
		logger->error("p2p find: {}", strerror(-r));
		return false;
	}

	return true;
}

std::string DbusUtils::wpas_p2p_get_interface() {
	sd_bus_message * reply = nullptr;
	std::string      ifname;

	// TODO: parse interface name
	int r = call(WPAS_DBUS_NAME, WPAS_DBUS_PATH, DBUS_IF_PROPERTIES, "Get", reply, "sv",
	             WPAS_DBUS_IF, "Interfaces");

	if (r < 0) {
		logger->error("p2p get interface: {}", strerror(-r));
		return "";
	}

	return ifname;
}

bool DbusUtils::wpas_p2p_set_name(SView name) {
	// TODO: set name via set_config
	return true;
}

bool DbusUtils::wpas_p2p_set_config(P2PDevConfig conf) {
	sd_bus_message * reply = nullptr;

	// TODO: set wfdies, byte
	int r = call(WPAS_DBUS_NAME, WPAS_DBUS_PATH, DBUS_IF_PROPERTIES, "Set", reply, "sv",
	             WPAS_DBUS_IF, "WFDIEs", "");
	if (r < 0) {
		logger->error("p2p set WFDIEs: {}", strerror(-r));
		return false;
	}

	return true;
}

bool DbusUtils::wpas_p2p_listen() {
	sd_bus_message * reply = nullptr;

	int r = call(WPAS_DBUS_NAME, WPAS_DBUS_PATH_DEV_P2P, WPAS_DBUS_IF_DEV_P2P,
	             "ExtendedListen", reply, "a{sv}", "period", 60000, "interval", 60000);
	if (r < 0) {
		logger->error("p2p listen: {}", strerror(-r));
		return false;
	}

	return true;
}

bool DbusUtils::wpas_p2p_connect(SView name) {
	sd_bus_message * reply = nullptr;

	// TODO: find peer by name, test empty pin
	int r =
		call(WPAS_DBUS_NAME, WPAS_DBUS_PATH_DEV_P2P, WPAS_DBUS_IF_DEV_P2P, "Connect", reply,
	         "a{sv}", "peer", name, "authorize_only", false, "wps_method", "pin", "pin", "");
	if (r < 0) {
		logger->error("p2p connect: {}", strerror(-r));
		return false;
	}

	return true;
}

bool DbusUtils::wpas_p2p_disconnect() {
	sd_bus_message * reply = nullptr;

	// TODO: find peer by name, test empty pin
	int r = call(WPAS_DBUS_NAME, WPAS_DBUS_PATH_DEV_P2P, WPAS_DBUS_IF_DEV_P2P, "Disconnect",
	             reply, "");
	if (r < 0) {
		logger->error("p2p disconnect: {}", strerror(-r));
		return false;
	}

	return true;
}
