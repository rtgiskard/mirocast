#ifndef INCLUDE_HANDLER_H
#define INCLUDE_HANDLER_H

#include "service.h"

int service_on_signal(sd_event_source * s, const struct signalfd_siginfo * si, void * ud);

int service_timeout_exit(sd_event_source * s, uint64_t usec, void * ud);

#endif
