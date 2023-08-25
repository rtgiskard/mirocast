#include "mdns.h"

// wfd related definition
const char * MCAST_SINK_TYPE  = "_display._tcp";
const char * MCAST_ENTRY_NAME = "Mr.Mirocast";
const char * MCAST_TXT        = "ver=0.1";
const char * MCAST_ADDR_IP4   = "224.0.0.251";
const char * MCAST_ADDR_IP6   = "FF02:FB";
const int    MCAST_PORT       = 7236;

AvahiSimplePoll * MDnsUtils::simple_poll = nullptr;
const AvahiPoll * MDnsUtils::poll_api    = nullptr;
AvahiEntryGroup * MDnsUtils::group       = nullptr;
AvahiClient *     MDnsUtils::cli         = nullptr;

MDnsUtils::MDnsUtils() {
	// log with sub category
	logger = spdlog::default_logger()->clone("mdns");
}

MDnsUtils::~MDnsUtils() { free_client(); }

bool MDnsUtils::setup_avahi_poll_api(sd_event * event) {
	// TODO: pool along with sd_event
	// simple poll for example only

	simple_poll = avahi_simple_poll_new();
	assert(simple_poll);

	poll_api = avahi_simple_poll_get(simple_poll);
	assert(poll_api);

	return true;
}

void MDnsUtils::on_entry_group_cb(AvahiEntryGroup * g, AvahiEntryGroupState s, void * d) {
	auto mdns   = static_cast<MDnsUtils *>(d);
	auto logger = mdns->logger;
	logger->debug("entry group on state: {}", (int)s);

	switch (s) {
	case AVAHI_ENTRY_GROUP_ESTABLISHED:
		logger->debug("entry group established");
		break;
	case AVAHI_ENTRY_GROUP_COLLISION:
		logger->warn("entry group collision");
		// avahi_alternative_service_name(MCAST_ENTRY_NAME);
		break;
	case AVAHI_ENTRY_GROUP_FAILURE:
		logger->warn("entry group failure");
		break;
	case AVAHI_ENTRY_GROUP_REGISTERING:
	case AVAHI_ENTRY_GROUP_UNCOMMITED:
		break;
	}
}

void MDnsUtils::on_cli_state_change(AvahiClient * c, AvahiClientState s, void * d) {
	auto mdns   = static_cast<MDnsUtils *>(d);
	auto logger = mdns->logger;
	logger->debug("client on state: {}", (int)s);

	switch (s) {
	case AVAHI_CLIENT_S_RUNNING:
		register_service(mdns, c);
		break;
	case AVAHI_CLIENT_FAILURE:
		if (avahi_client_errno(c) == AVAHI_ERR_DISCONNECTED) {
			logger->info("client forced to disconnect avahi server");
			mdns->free_client();
		}
	case AVAHI_CLIENT_S_COLLISION:
	case AVAHI_CLIENT_S_REGISTERING:
	case AVAHI_CLIENT_CONNECTING:
		logger->warn("client state: {}", (int)s);
		mdns->free_client();
	}
}

bool MDnsUtils::init_with_event(sd_event * event) {
	// init avahi client
	// NO_FAIL flag: deal with daemon restarts
	int err;
	if (!setup_avahi_poll_api(event))
		return false;

	// NOTE: cli is not ready on callback
	cli = avahi_client_new(poll_api, AVAHI_CLIENT_NO_FAIL, on_cli_state_change, this, &err);
	if (!cli) {
		logger->error("avahi client: {}", avahi_strerror(err));
		return false;
	}

	auto state = avahi_client_get_state(cli);
	if (state != AVAHI_CLIENT_S_RUNNING)
		logger->warn("avahi server not ready, state: {}", (int)state);

	return true;
}

bool MDnsUtils::free_client() {
	// 1. free entry group before client
	if (group) {
		avahi_entry_group_free(group);
		group = nullptr;
	}

	// 2. free client before poll api
	if (cli) {
		avahi_client_free(cli);
		cli = nullptr;
	}

	// 3. free the api
	if (poll_api) {
		avahi_simple_poll_free(simple_poll);
		simple_poll = nullptr;
		poll_api    = nullptr;
	}

	return true;
}

bool MDnsUtils::register_service(MDnsUtils * mdns, AvahiClient * client) {
	// register mdns service
	mdns->logger->info("register service");
	auto logger = mdns->logger;

	if (!group) {
		group = avahi_entry_group_new(client, on_entry_group_cb, mdns);
		assert(group);
	}

	if (!avahi_entry_group_is_empty(group)) {
		logger->warn("entry group already present");
		return false;
	}

	// NOTE: multicast on all interface, all protocol, add txt data
	auto ret = avahi_entry_group_add_service(
		group, AVAHI_IF_UNSPEC, AVAHI_PROTO_UNSPEC, (AvahiPublishFlags)0, MCAST_ENTRY_NAME,
		MCAST_SINK_TYPE, NULL, NULL, MCAST_PORT, MCAST_TXT, NULL);

	if (ret < 0) {
		if (ret == AVAHI_ERR_COLLISION)
			logger->info("entry group: {}", avahi_strerror(ret));

		logger->error("entry group: failed to add service, {}", avahi_strerror(ret));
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

	return true;
}

bool MDnsUtils::test() {
	auto state = avahi_client_get_state(cli);
	if (state == AVAHI_CLIENT_S_RUNNING) {

		logger->info("hostname: {}", avahi_client_get_host_name(cli));
		logger->info("domain: {}", avahi_client_get_domain_name(cli));
		logger->info("fqdn: {}", avahi_client_get_host_name_fqdn(cli));
	}

	return true;
}
