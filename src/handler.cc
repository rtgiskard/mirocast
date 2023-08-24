#include "handler.h"

int service_on_signal(sd_event_source * s, const struct signalfd_siginfo * si, void * ud) {
	assert(ud != nullptr);

	// TODO: not triggered
	MrService * service = static_cast<MrService *>(ud);
	service->logger->info("get signal: {}({})", strsignal(si->ssi_signo), si->ssi_signo);
	service->exit();
	return 0;
}

int service_timeout_exit(sd_event_source * s, uint64_t usec, void * ud) {
	assert(ud != nullptr);

	MrService * service = static_cast<MrService *>(ud);
	service->logger->info("on service timeout exit");
	service->exit();
	return 0;
}
