#include "log.h"
#include "service.h"
#include "wfd_p2p.h"

MrService::MrService() {
	wfd_cli = NULL;
	logger  = spdlog::default_logger()->clone("service");
}

bool MrService::run() {
	logger->debug("run service ..");

	auto wfd_p2p = WFD_P2P();

	wfd_p2p.init_nm_client();
	wfd_p2p.get_wifi_device();
	wfd_p2p.wfd_ref_only();

	return true;
}
