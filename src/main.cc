#include "log.h"
#include "args.h"
#include "config.h"
#include "const.h"
#include "service.h"

int main(int argc, char ** argv) {

	// parse args, setup config and log
	auto config = get_config_with_args(argc, argv);
	if (!init_log(config.log))
		return 1;

	spdlog::info("== ver: {}, pid: {}", PRJ_VERSION, getpid());

	if (!config.verify())
		return 2;

	if (config.op == OP_DUMP_CONFIG) {
		config.dump();
		return 0;
	}

	// init gstreamer for rtsp
	gst_init(nullptr, nullptr); // TODO: memory leak

	auto service = MrService(&config.service);
	service.init();

	switch (config.op) {
	case OP_RUN:
		service.run();
		break;
	case OP_TEST:
		service.test();
		break;
	default:
		break;
	}

	gst_deinit();

	return 0;
}
