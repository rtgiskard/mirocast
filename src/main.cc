#include "main.h"

int main(int argc, char ** argv) {

	auto parser = parse_args(argc, argv);
	auto config = get_config_with_args(parser);

	init_log(config.log);
	auto logger = spdlog::default_logger();

	logger->debug(">> start");

	switch (config.op) {
	case OP_RUN: {
		logger->info("mode: run");

		auto wfd_p2p = WFD_P2P();

		wfd_p2p.init_nm_client();
		wfd_p2p.get_wifi_device();
		wfd_p2p.wfd_ref_only();

		break;
	}

	case OP_TEST:
		logger->info("mode: test");
		break;
	case OP_DUMP_CONFIG:
		config.dump();
		break;
	default:
		logger->info("nothing to do");
	}

	return 0;
}
