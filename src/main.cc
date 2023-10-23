#include "log.h"
#include "args.h"
#include "config.h"
#include "service.h"

int main(int argc, char ** argv) {

	auto parser = parse_args(argc, argv);
	auto config = get_config_with_args(parser);

	init_log(config.log);
	auto logger = spdlog::default_logger();

	logger->info("== PID: {}", getpid());

	// init gstreamer for rtsp
	gst_init(nullptr, nullptr); // TODO: memory leak

	auto service = MrService(&config.service);

	switch (config.op) {
	case OP_RUN:
		service.init();
		service.run();
		break;
	case OP_TEST:
		service.init();
		service.test();
		break;
	case OP_DUMP_CONFIG:
		config.dump();
		break;
	}

	return 0;
}
