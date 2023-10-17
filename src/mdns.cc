#include <cassert>
#include <uuid/uuid.h>
#include <avahi-common/alternative.h>
#include <avahi-common/error.h>
#include <avahi-glib/glib-malloc.h>

#include <spdlog/fmt/bin_to_hex.h>

#include "mdns.h"

// wfd related definition
const char * MCAST_SINK_TYPE  = "_display._tcp";
const char * MCAST_ENTRY_NAME = "Mr.Mirocast";
const char * MCAST_ADDR_IP4   = "224.0.0.251";
const char * MCAST_ADDR_IP6   = "FF02:FB";
const int    MCAST_PORT_MICE  = 7250;

AvahiClient *     MDnsUtils::cli   = nullptr;
AvahiGLibPoll *   MDnsUtils::gpoll = nullptr;
AvahiEntryGroup * MDnsUtils::group = nullptr;

std::string MDnsUtils::name = MCAST_ENTRY_NAME;
int         MDnsUtils::port = MCAST_PORT_MICE;

MDnsUtils::MDnsUtils() {
	// log with sub category
	logger = spdlog::default_logger()->clone("mdns");
}

MDnsUtils::~MDnsUtils() {
	if (gpoll)
		free_client();
}

void MDnsUtils::on_entry_group_cb(AvahiEntryGroup * g, AvahiEntryGroupState s, void * d) {
	auto mdns   = static_cast<MDnsUtils *>(d);
	auto logger = mdns->logger;

	switch (s) {
	case AVAHI_ENTRY_GROUP_ESTABLISHED:
		logger->debug("entry group: ESTABLISHED({})", (int)s);
		break;
	case AVAHI_ENTRY_GROUP_COLLISION:
		logger->warn("entry group: COLLISION({})", (int)s);
		{
			char * alt_name = avahi_alternative_service_name(name.c_str());
			name            = alt_name;
			avahi_free(alt_name);
		}
		avahi_entry_group_reset(group);
		register_service(mdns, cli);
		break;
	case AVAHI_ENTRY_GROUP_FAILURE:
		logger->error("entry group: FAILURE({})", (int)s);
		break;
	case AVAHI_ENTRY_GROUP_REGISTERING:
		logger->debug("entry group: REGISTERING({})", (int)s);
		break;
	case AVAHI_ENTRY_GROUP_UNCOMMITED:
		logger->debug("entry group: UNCOMMITED({})", (int)s);
		break;
	}
}

void MDnsUtils::on_cli_state_change(AvahiClient * cli, AvahiClientState s, void * d) {
	auto mdns   = static_cast<MDnsUtils *>(d);
	auto logger = mdns->logger;

	switch (s) {
	case AVAHI_CLIENT_S_RUNNING: // register service entry
		logger->debug("client: S_RUNNING({})", (int)s);
		register_service(mdns, cli);
		break;
	case AVAHI_CLIENT_FAILURE: // handle failure or deamon restart

		// deal with avahi deamon restart
		if (avahi_client_errno(cli) == AVAHI_ERR_DISCONNECTED) {
			logger->info("client: forced to disconnect, re init ..");

			// free the client related obj
			avahi_entry_group_free(group);
			group = nullptr;
			avahi_client_free(cli);

			auto api = avahi_glib_poll_get(gpoll);

			// recreate the client
			mdns->cli =
				avahi_client_new(api, AVAHI_CLIENT_NO_FAIL, on_cli_state_change, mdns, NULL);

			break;
		}

		logger->warn("client: FAILURE({}), {}", (int)s,
		             avahi_strerror(avahi_client_errno(cli)));
		mdns->free_client();
		break;
	case AVAHI_CLIENT_S_COLLISION: // drop service on collision
		logger->debug("client: S_COLLISION({})", (int)s);
		if (group)
			avahi_entry_group_reset(group);
		break;
	case AVAHI_CLIENT_S_REGISTERING: // hostname change, maybe
		logger->debug("client: S_REGISTERING({})", (int)s);
		if (group)
			avahi_entry_group_reset(group);
		break;
	case AVAHI_CLIENT_CONNECTING:
		logger->debug("client: CONNECTING({})", (int)s);
		break;
	}
}

bool MDnsUtils::init(ServiceSettings conf) {

	if (conf.name != "")
		name = conf.name;

	// TODO: MS-MICE force the use of 7250 as control port on the sink side
	if (conf.port > 0)
		port = conf.port;

	/* Optional: Tell avahi to use g_malloc and g_free */
	avahi_set_allocator(avahi_glib_allocator());

	// init poll_api should only be init once
	if (!gpoll) {
		gpoll = avahi_glib_poll_new(NULL, G_PRIORITY_DEFAULT);
		assert(gpoll);
	}

	int  err;
	auto api = avahi_glib_poll_get(gpoll);

	// NO_FAIL flag: deal with daemon restarts
	cli = avahi_client_new(api, AVAHI_CLIENT_NO_FAIL, on_cli_state_change, this, &err);
	if (!cli) {
		logger->error("avahi client: {}", avahi_strerror(err));
		return false;
	}

	// fast check on init
	auto state = avahi_client_get_state(cli);
	if (state != AVAHI_CLIENT_S_RUNNING)
		logger->warn("avahi server not ready, state: {}", (int)state);

	return true;
}

bool MDnsUtils::free_client() {
	logger->info("free client");

	// 1. free entry group before client
	if (group) {
		avahi_entry_group_free(group);
		group = nullptr;
	}

	// 2. free client before evpoll
	if (cli) {
		avahi_client_free(cli);
		cli = nullptr;
	}

	// 3. free the api
	if (gpoll) {
		avahi_glib_poll_free(gpoll);
		gpoll = nullptr;
	}

	return true;
}

bool MDnsUtils::register_service(MDnsUtils * mdns, AvahiClient * cli) {
	auto logger = mdns->logger;
	logger->info("register service");

	if (!group) {
		group = avahi_entry_group_new(cli, on_entry_group_cb, mdns);
		assert(group);
	}

	if (!avahi_entry_group_is_empty(group)) {
		logger->warn("entry group already present");
		return false;
	}

	// TXT record: device name, uuid, ...
	auto txt_devname          = "dev_name=" + name;
	char txt_uuid[5 + 16 + 1] = "UUID="; // uuid buffer, end with '\0'
	char uuid_str[37];                   // buffer for uuid str, 36 + 1('\0')

	auto ptr = (uuid_t *)(txt_uuid + 5); // pointer to write in place
	uuid_generate(*ptr);                 // generate uuid in the buffer
	uuid_unparse(*ptr, uuid_str);        // unparse uuid to string
	logger->debug("txt uuid str: {}", uuid_str);
	logger->trace("txt uuid hex: {}", spdlog::to_hex(txt_uuid, txt_uuid + 22));

	// NOTE: multicast on all interface, all protocol, add txt data
	auto ret = avahi_entry_group_add_service(
		group, AVAHI_IF_UNSPEC, AVAHI_PROTO_UNSPEC, (AvahiPublishFlags)0, name.c_str(),
		MCAST_SINK_TYPE, NULL, NULL, port, "Type=p-sink", "ses_avail=1", "Hdcp=0",
		"aud_psink=0", "aud_src=0", "proto_ver=2.0", txt_devname.c_str(), txt_uuid, NULL);

	if (ret < 0) {
		if (ret == AVAHI_ERR_COLLISION) {
			logger->warn("entry group collision: {}", avahi_strerror(ret));
			char * alt_name = avahi_alternative_service_name(name.c_str());
			name            = alt_name;
			avahi_free(alt_name);
			logger->info("use alternative name: {}", name);
			avahi_entry_group_reset(group);
			return register_service(mdns, cli);
		}

		logger->error("entry group register: {}", avahi_strerror(ret));
		return false;
	}

	ret = avahi_entry_group_commit(group);
	if (ret < 0) {
		logger->error("entry group: failed to commit");
		return false;
	}

	return true;
}

bool MDnsUtils::setup_browser(MDnsUtils * mdns) {
	// setup mdns brower for wfd discovery
	mdns->logger->info("setup browser service");

	// TODO: spec: 4.4 WFD R2 discovery

	return true;
}

bool MDnsUtils::test() {
	assert(cli);

	auto state = avahi_client_get_state(cli);
	if (state == AVAHI_CLIENT_S_RUNNING) {

		logger->info("--------");
		logger->info("hostname: {}", avahi_client_get_host_name(cli));
		logger->info("domain: {}", avahi_client_get_domain_name(cli));
		logger->info("fqdn: {}", avahi_client_get_host_name_fqdn(cli));
		logger->info("--------");
	}

	return true;
}
