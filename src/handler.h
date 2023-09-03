#ifndef INCLUDE_HANDLER_H
#define INCLUDE_HANDLER_H

#include "service.h"

struct SigData {
	int         sig;
	MrService * service;
};

gboolean service_on_signal(void * ud);
gboolean service_timeout_exit(void * ud);

#endif
