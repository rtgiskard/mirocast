#include "handler.h"

gboolean service_on_signal(void * ud) {
	assert(ud != nullptr);
	auto sd = static_cast<SigData *>(ud);

	if (sd->service->is_running()) {
		sd->service->logger->info("get signal: {}({})", strsignal(sd->sig), sd->sig);
		sd->service->exit();
	}

	delete sd;
	return G_SOURCE_REMOVE;
}

gboolean service_timeout_exit(void * ud) {
	assert(ud != nullptr);
	auto service = static_cast<MrService *>(ud);

	service->logger->info("on service timeout exit");
	service->exit();
	return G_SOURCE_REMOVE;
}
