#include <fmt/ranges.h>

#include "args.h"
#include "const.h"

#define CHOICE_LOG_LEVELS \
	{ "trace", "debug", "info", "warning", "error", "critical", "off" }
#define CHOICE_OPERATIONS \
	{ "dump", "run", "test" }

template <typename T = std::string>
T verify_choice(const T & value, const std::vector<T> & choices = {},
                const std::string msg = "invalid choice") {
	if (std::find(choices.begin(), choices.end(), value) == choices.end())
		throw std::runtime_error(fmt::format("* {}: \"{}\" not in {}", msg, value, choices));

	return value;
}

Config get_config_with_args(int argc, char ** argv) {

	argparse::ArgumentParser parser(PRJ_NAME.data(), PRJ_VERSION.data());

	parser.add_argument("-c", "--config")
		.default_value("data/config.toml")
		.nargs(1)
		.metavar("CONFIGFILE")
		.help("load config file");

	parser.add_argument("--log-dir")
		.default_value("./logs")
		.nargs(1)
		.metavar("DIR")
		.help("directory to hold all logs");

	parser.add_argument("--log-level")
		.default_value("info")
		.nargs(1)
		.metavar("LEVEL")
		.help(fmt::format("log level for stdout: {}", std::vector(CHOICE_LOG_LEVELS)))
		.action([](const std::string & value) {
			return verify_choice(value, CHOICE_LOG_LEVELS, "--log-level");
		});

	parser.add_argument("-o", "--output")
		.default_value("-")
		.nargs(1)
		.metavar("OUTPUT")
		.help("dump config to the output, write stdout if '-'");

	parser.add_argument("--debug-rtsp").flag().help("dump rtsp messages");

	parser.add_argument("--mice").flag().help("enable MICE support");
	parser.add_argument("--p2p").flag().help("enable wifi p2p support");
	parser.add_argument("--enable-hack").flag().help("enable hack for wifi p2p");
	parser.add_argument("--config-only")
		.flag()
		.help("set config without further operation for wifi p2p");
	parser.add_argument("--p2p-ifname")
		.nargs(1)
		.metavar("P2P_IFNAME")
		.help("interface for p2p mode, default to the fisrt wifi interface");

	parser.add_argument("--rtp-port")
		.scan<'d', int>()
		.nargs(1)
		.metavar("RTP_PORT")
		.help("udp port to receive the media stream");

	parser.add_argument("--rtcp-port")
		.scan<'d', int>()
		.nargs(1)
		.metavar("RTCP_PORT")
		.help("udp port to bind for RTCP");

	parser.add_argument("--mice-port")
		.scan<'d', int>()
		.nargs(1)
		.metavar("MICE_PORT")
		.help("tcp port to listen for mice control message");

	parser.add_argument("op")
		.help(fmt::format("operations: {}", std::vector(CHOICE_OPERATIONS)))
		.action([](const std::string & value) {
			return verify_choice(value, CHOICE_OPERATIONS, "op");
		});

	try {
		parser.parse_args(argc, argv);
	} catch (const std::runtime_error & err) {
		std::cerr << err.what() << std::endl;
		std::cerr << "\n" << parser;
		std::exit(1);
	}

	Config config;

	// op is verified on arg parse
	config.op = std::unordered_map<SView, Operation>{
		{"dump", OP_DUMP_CONFIG},
		{"run",  OP_RUN        },
		{"test", OP_TEST       },
	}[parser.get<std::string>("op")];

	// try get config path given by args
	auto cfg_path = parser.get<std::string>("-c");
	cfg_path      = config.get_path_with_fallback(cfg_path);

	// load config
	config.load(cfg_path);
	config.path_dump = parser.get<std::string>("-o");

	// override config with args
	if (parser.is_used("--log-dir"))
		config.log.dir = parser.get<std::string>("--log-dir");
	else if (config.log.dir == "")
		config.log.dir = config.get_fallback_log_dir();

	if (parser.is_used("--log-level"))
		config.log.level_term = parser.get<std::string>("--log-level");

	if (parser.is_used("--mice"))
		config.service.no_mice = !parser.get<bool>("--mice");
	if (parser.is_used("--p2p"))
		config.service.no_p2p = !parser.get<bool>("--p2p");
	if (parser.is_used("--enable-hack"))
		config.service.p2p.enable_hack = parser.get<bool>("--enable-hack");
	if (parser.is_used("--config-only"))
		config.service.p2p.config_only = parser.get<bool>("--config-only");
	if (parser.is_used("--p2p-ifname"))
		config.service.p2p.ifname = parser.get<std::string>("--p2p-ifname");

	if (parser.is_used("--debug-rtsp"))
		config.service.rtsp.debug = parser.get<bool>("--debug-rtsp");

	if (parser.is_used("--rtp-port"))
		config.service.rtsp.rtp_port = parser.get<int>("--rtp-port");
	if (parser.is_used("--rtp-port"))
		config.service.rtsp.rtcp_port = parser.get<int>("--rtcp-port");
	if (parser.is_used("--mice-port"))
		config.service.mice_port = parser.get<int>("--mice-port");

	return config;
}
