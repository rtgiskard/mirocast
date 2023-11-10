#include <cassert>
#include <uuid/uuid.h>
#include <avahi-common/alternative.h>
#include <avahi-common/error.h>
#include <avahi-glib/glib-malloc.h>

#include <spdlog/fmt/bin_to_hex.h>

#include "mdns.h"

// wfd related definition
const char * MCAST_SRC_TYPE   = "_displaysrc._tcp";
const char * MCAST_SINK_TYPE  = "_display._tcp";
const char * MCAST_ENTRY_NAME = "Mr.Mirocast";
const char * MCAST_ADDR_IP4   = "224.0.0.251";
const char * MCAST_ADDR_IP6   = "FF02:FB";

static void on_entry_group_cb(AvahiEntryGroup * g, AvahiEntryGroupState s, void * d) {
	auto mdns   = static_cast<MDnsUtils *>(d);
	auto logger = mdns->logger;

	switch (s) {
	case AVAHI_ENTRY_GROUP_ESTABLISHED:
		logger->debug("entry group: ESTABLISHED({})", (int)s);
		break;
	case AVAHI_ENTRY_GROUP_COLLISION:
		logger->warn("entry group: COLLISION({})", (int)s);
		{
			char * alt_name = avahi_alternative_service_name(mdns->name.c_str());
			mdns->name      = alt_name;
			avahi_free(alt_name);
		}
		avahi_entry_group_reset(mdns->group);
		mdns->register_service(mdns->client);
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

static void on_cli_state_change(AvahiClient * c, AvahiClientState s, void * d) {
	auto mdns   = static_cast<MDnsUtils *>(d);
	auto logger = mdns->logger;

	switch (s) {
	case AVAHI_CLIENT_S_RUNNING: // register service entry
		logger->debug("client: S_RUNNING({})", (int)s);

		mdns->register_service(c);
		// mdns->setup_browser(c);

		break;
	case AVAHI_CLIENT_FAILURE: // handle failure or deamon restart

		// deal with avahi deamon restart
		if (avahi_client_errno(c) == AVAHI_ERR_DISCONNECTED) {
			logger->info("client: forced to disconnect, re init ..");

			// free the client related obj
			avahi_entry_group_free(mdns->group);
			mdns->group = nullptr;
			avahi_client_free(c);

			auto api = avahi_glib_poll_get(mdns->gpoll);

			// recreate the client
			mdns->client =
				avahi_client_new(api, AVAHI_CLIENT_NO_FAIL, on_cli_state_change, mdns, NULL);

			break;
		}

		logger->warn("client: FAILURE({}), {}", (int)s,
		             avahi_strerror(avahi_client_errno(c)));
		mdns->reset();
		break;
	case AVAHI_CLIENT_S_COLLISION: // drop service on collision
		logger->debug("client: S_COLLISION({})", (int)s);
		if (mdns->group)
			avahi_entry_group_reset(mdns->group);
		break;
	case AVAHI_CLIENT_S_REGISTERING: // hostname change, maybe
		logger->debug("client: S_REGISTERING({})", (int)s);
		if (mdns->group)
			avahi_entry_group_reset(mdns->group);
		break;
	case AVAHI_CLIENT_CONNECTING:
		logger->debug("client: CONNECTING({})", (int)s);
		break;
	}
}

static void on_resolve_cb(AvahiServiceResolver * r, AVAHI_GCC_UNUSED AvahiIfIndex interface,
                          AVAHI_GCC_UNUSED AvahiProtocol protocol, AvahiResolverEvent event,
                          const char * name, const char * type, const char * domain,
                          const char * host_name, const AvahiAddress * address, uint16_t port,
                          AvahiStringList * txt, AvahiLookupResultFlags flags,
                          AVAHI_GCC_UNUSED void * userdata) {
	// Called whenever a service has been resolved successfully or timed out

	auto mdns   = static_cast<MDnsUtils *>(userdata);
	auto logger = mdns->logger;

	assert(r);
	switch (event) {
	case AVAHI_RESOLVER_FAILURE:
		logger->warn(
			"Resolver: ['{}', T: '{}', DN: '{}']: {}", name, type, domain,
			avahi_strerror(avahi_client_errno(avahi_service_resolver_get_client(r))));
		break;
	case AVAHI_RESOLVER_FOUND: {
		logger->debug("Resolved: '{}', T: '{}', DN: '{}'", name, type, domain);
		char a[AVAHI_ADDRESS_STR_MAX];
		avahi_address_snprint(a, sizeof(a), address);
		char * t = avahi_string_list_to_string(txt);
		logger->debug("{}:{} ({})\n"
		              "\tTXT: {}\n"
		              "\tcookie: {}\n"
		              "\tis_local: {}\n"
		              "\tour_own: {}\n"
		              "\twide_area: {}\n"
		              "\tmulticast: {}\n"
		              "\tcached: {}",
		              host_name, port, a, t, avahi_string_list_get_service_cookie(txt),
		              !!(flags & AVAHI_LOOKUP_RESULT_LOCAL),
		              !!(flags & AVAHI_LOOKUP_RESULT_OUR_OWN),
		              !!(flags & AVAHI_LOOKUP_RESULT_WIDE_AREA),
		              !!(flags & AVAHI_LOOKUP_RESULT_MULTICAST),
		              !!(flags & AVAHI_LOOKUP_RESULT_CACHED));
		avahi_free(t);
	} break;
	}
	avahi_service_resolver_free(r);
}

static void on_cli_browser_cb(AvahiServiceBrowser * b, AvahiIfIndex interface,
                              AvahiProtocol protocol, AvahiBrowserEvent event,
                              const char * name, const char * type, const char * domain,
                              AVAHI_GCC_UNUSED AvahiLookupResultFlags flags,
                              void *                                  userdata) {
	// Called whenever a new services becomes available or removed from the LAN

	auto mdns   = static_cast<MDnsUtils *>(userdata);
	auto logger = mdns->logger;
	auto client = mdns->client;

	switch (event) {
	case AVAHI_BROWSER_FAILURE:

		logger->error("Browser: {}", avahi_strerror(avahi_client_errno(
										 avahi_service_browser_get_client(b))));
		mdns->reset();
		return;
	case AVAHI_BROWSER_NEW:
		logger->debug("Found: '{}', T: '{}', DN: '{}'", name, type, domain);
		// free the returned resolver object in cb, if the server is terminated,
		// it will free the resolver for us
		if (!(avahi_service_resolver_new(client, interface, protocol, name, type, domain,
		                                 AVAHI_PROTO_UNSPEC, (AvahiLookupFlags)0,
		                                 on_resolve_cb, mdns)))
			logger->error("Failed to resolve service '{}': {}", name,
			              avahi_strerror(avahi_client_errno(client)));
		break;
	case AVAHI_BROWSER_REMOVE:
		logger->debug("Removed service: '{}', T: '{}', DN: '{}'", name, type, domain);
		break;
	case AVAHI_BROWSER_ALL_FOR_NOW:
	case AVAHI_BROWSER_CACHE_EXHAUSTED:
		logger->debug("Browser: {}", event == AVAHI_BROWSER_CACHE_EXHAUSTED
		                                 ? "CACHE_EXHAUSTED"
		                                 : "ALL_FOR_NOW");
		break;
	}
}

MDnsUtils::MDnsUtils() {
	// log with sub category
	logger = spdlog::default_logger()->clone("mdns");
}

MDnsUtils::~MDnsUtils() {
	if (gpoll)
		reset();
}

bool MDnsUtils::init(ServiceSettings * s) {
	logger->debug("init ..");

	settings = s;
	name     = s->name;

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
	client = avahi_client_new(api, AVAHI_CLIENT_NO_FAIL, on_cli_state_change, this, &err);
	if (!client) {
		logger->error("avahi client: {}", avahi_strerror(err));
		return false;
	}

	// fast check on init
	auto state = avahi_client_get_state(client);
	if (state != AVAHI_CLIENT_S_RUNNING)
		logger->warn("avahi service not ready, state: {}", (int)state);

	return true;
}

bool MDnsUtils::reset() {
	logger->info("reset ..");

	// 1. free entry group and browser before client
	if (group) {
		avahi_entry_group_free(group);
		group = nullptr;
	}

	if (browser) {
		avahi_service_browser_free(browser);
		browser = nullptr;
	}

	// 2. free client before evpoll
	if (client) {
		avahi_client_free(client);
		client = nullptr;
	}

	// 3. free the api
	if (gpoll) {
		avahi_glib_poll_free(gpoll);
		gpoll = nullptr;
	}

	return true;
}

bool MDnsUtils::register_service(AvahiClient * client) {
	logger->info("register service with name: '{}'", name);

	if (!group) {
		group = avahi_entry_group_new(client, on_entry_group_cb, this);
		assert(group);
	}

	if (!avahi_entry_group_is_empty(group)) {
		logger->warn("entry group already present");
		return false;
	}

	// TXT record, ref: MICE SPEC: 3.1.3, Miracast SPEC: 5.5
	auto txt_devname          = "dev_name=" + name;
	auto txt_container_id     = "container_id=" + settings->uuid;
	char txt_uuid[5 + 16 + 1] = "UUID="; // uuid buffer, end with '\0'

	{ // parse uuid
		auto ptr = (uuid_t *)(txt_uuid + 5);
		auto ret = uuid_parse(settings->uuid.c_str(), *ptr);
		assert(ret == 0); // the settings should provide a valid uuid
	}

	logger->debug("txt uuid str: {}", settings->uuid);
	logger->trace("txt uuid hex: {}", spdlog::to_hex(txt_uuid, txt_uuid + sizeof(txt_uuid)));

	// TODO: multicast on all interface, all protocol, add txt data

	auto ret = avahi_entry_group_add_service(
		group, AVAHI_IF_UNSPEC, AVAHI_PROTO_UNSPEC, (AvahiPublishFlags)0, name.c_str(),
		MCAST_SINK_TYPE, NULL, NULL, settings->mice_port, txt_container_id.c_str(), NULL);
	// "Type=p-sink", "ses_avail=1", "Hdcp=0", "aud_psink=0", "aud_src=0", "proto_ver=2.0",
	// txt_uuid, txt_devname.c_str(), NULL);

	if (ret < 0) {
		if (ret == AVAHI_ERR_COLLISION) {
			logger->warn("entry group collision: {}", avahi_strerror(ret));
			char * alt_name = avahi_alternative_service_name(name.c_str());
			name            = alt_name;
			avahi_free(alt_name);
			logger->info("use alternative name: {}", name);
			avahi_entry_group_reset(group);
			return register_service(client);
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

bool MDnsUtils::setup_browser(AvahiClient * client) {
	// setup mdns brower for wfd discovery: 4.5.1.2
	logger->info("setup mdns browser");

	browser =
		avahi_service_browser_new(client, AVAHI_IF_UNSPEC, AVAHI_PROTO_UNSPEC, MCAST_SRC_TYPE,
	                              NULL, (AvahiLookupFlags)0, on_cli_browser_cb, this);

	return true;
}

bool MDnsUtils::test() {
	assert(client);

	auto state = avahi_client_get_state(client);
	if (state == AVAHI_CLIENT_S_RUNNING) {

		logger->info("--------");
		logger->info("hostname: {}", avahi_client_get_host_name(client));
		logger->info("domain: {}", avahi_client_get_domain_name(client));
		logger->info("fqdn: {}", avahi_client_get_host_name_fqdn(client));
		logger->info("--------");
	}

	return true;
}
