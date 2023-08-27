#include <avahi-common/alternative.h>
#include <avahi-common/malloc.h>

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
std::string       MDnsUtils::name        = MCAST_ENTRY_NAME;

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

	switch (s) {
	case AVAHI_ENTRY_GROUP_ESTABLISHED:
		logger->debug("entry group: ESTABLISHED({})", (int)s);
		break;
	case AVAHI_ENTRY_GROUP_COLLISION:
		logger->warn("entry group: COLLISION({})", (int)s);
		{
			char * alt_name = avahi_alternative_service_name(MCAST_ENTRY_NAME);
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

			// recreate the client
			mdns->cli = avahi_client_new(poll_api, AVAHI_CLIENT_NO_FAIL, on_cli_state_change,
			                             mdns, NULL);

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

bool MDnsUtils::init_with_event(sd_event * event) {
	// check and init poll_api, the poll_api should only be init once
	if (!poll_api && !setup_avahi_poll_api(event))
		return false;

	int err;

	// NO_FAIL flag: deal with daemon restarts
	cli = avahi_client_new(poll_api, AVAHI_CLIENT_NO_FAIL, on_cli_state_change, this, &err);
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
		avahi_simple_poll_quit(simple_poll);
		avahi_simple_poll_free(simple_poll);
		simple_poll = nullptr;
		poll_api    = nullptr;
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

	// NOTE: multicast on all interface, all protocol, add txt data
	auto ret = avahi_entry_group_add_service(
		group, AVAHI_IF_UNSPEC, AVAHI_PROTO_UNSPEC, (AvahiPublishFlags)0, MCAST_ENTRY_NAME,
		MCAST_SINK_TYPE, NULL, NULL, MCAST_PORT, MCAST_TXT, NULL);

	if (ret < 0) {
		if (ret == AVAHI_ERR_COLLISION) {
			logger->warn("entry group collision: {}", avahi_strerror(ret));
			char * alt_name = avahi_alternative_service_name(MCAST_ENTRY_NAME);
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

	return true;
}

bool MDnsUtils::test() {
	auto state = avahi_client_get_state(cli);
	if (state == AVAHI_CLIENT_S_RUNNING) {

		logger->info("hostname: {}", avahi_client_get_host_name(cli));
		logger->info("domain: {}", avahi_client_get_domain_name(cli));
		logger->info("fqdn: {}", avahi_client_get_host_name_fqdn(cli));
	}

	avahi_simple_poll_loop(simple_poll);

	return true;
}
