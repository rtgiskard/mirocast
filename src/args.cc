#include <argparse/argparse.hpp>
#include <fmt/ranges.h>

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

argparse::ArgumentParser parse_args(int argc, char ** argv) {
	argparse::ArgumentParser parser(PRJ_NAME.data(), PRJ_VERSION.data());

	// NOTE: attention with the .default_value(""s): get<std::string>()
	using namespace std::string_literals;

	parser.add_argument("-c", "--config")
		.default_value("data/config.toml"s)
		.metavar("CONFIGFILE")
		.help("load config file");

	parser.add_argument("--log-dir")
		.default_value("./logs"s)
		.metavar("DIR")
		.help("directory to hold all logs");

	parser.add_argument("--log-level")
		.default_value("info"s)
		.metavar("LEVEL")
		.help(fmt::format("log level for stdout: {}", std::vector(CHOICE_LOG_LEVELS)))
		.action([](const std::string & value) {
			return verify_choice(value, CHOICE_LOG_LEVELS, "--log-level");
		});

	parser.add_argument("-o", "--output")
		.default_value("-"s)
		.metavar("OUTPUT")
		.help("dump config to the output, write stdout if '-'");

	parser.add_argument("--p2p-on")
		.implicit_value(true)
		.default_value(false)
		.help("enable wireless p2p operation");

	parser.add_argument("--p2p-off")
		.implicit_value(true)
		.default_value(false)
		.help("disable wireless p2p completely");

	parser.add_argument("--mice-on")
		.implicit_value(true)
		.default_value(false)
		.help("enable MICE support");

	parser.add_argument("--mice-off")
		.implicit_value(true)
		.default_value(false)
		.help("disable MICE support");

	parser.add_argument("--rtp-port")
		.default_value(7236)
		.scan<'d', int>()
		.metavar("RTP_PORT")
		.help("udp port to receive the media stream");

	parser.add_argument("--mice-port")
		.default_value(7250)
		.scan<'d', int>()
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

	return parser;
}

// 笔记
// 1. 参数类型由 parser.get<T>("--arg") 显式指明
// 2. 没有 default_value 属性时，get() 会导致异常退出
// 3. get<T>(..) 与 nargs 不匹配时，仍以 T 为准
