#include <fstream>
#include <filesystem>
#include <regex>
#include <unordered_map>
#include <vector>

#include <uuid.h>
#include <gio/gio.h>

#include <toml++/toml.h>
#include <spdlog/spdlog.h>

#include "const.h"
#include "config.h"

std::string Config::try_get_config_path(SView path) {
	std::vector<std::string> dirs;

	dirs.push_back(std::string(path));
	dirs.push_back("config.toml");
	dirs.push_back("data/config.toml");
	dirs.push_back(std::string(g_get_user_config_dir()) + "/mirocast/config.toml");
	dirs.push_back("/etc/mirocast/config.toml");

	for (auto path : dirs) {
		if (std::filesystem::is_regular_file(path))
			return path;
	}

	return "";
}

std::string Config::get_fallback_log_dir() {
	std::string home_dir = g_get_home_dir();
	if (home_dir != "/root")
		return home_dir + "/.local/state/log";
	else
		return "/var/log/mirocast/";
}

bool Config::load(SView path) {

	toml::table tbl;

	if (!std::filesystem::is_regular_file(path))
		std::cout << "* config not find, using default" << std::endl;
	else
		try {
			tbl = toml::parse_file(path);
		} catch (const toml::parse_error & err) {
			std::cout << err << std::endl;
			return false;
		}

	name    = tbl["name"].value_or(PRJ_NAME);
	version = tbl["version"].value_or(CONF_VERSION);

	path_load = path;
	log.name  = name;

	// set with hard code default value(from the struct definition)
	log.dir        = tbl["log"]["dir"].value_or(log.dir);
	log.pattern    = tbl["log"]["pattern"].value_or(log.pattern);
	log.level_term = tbl["log"]["level_term"].value_or(log.level_term);
	log.level_file = tbl["log"]["level_file"].value_or(log.level_file);

	log.rotate_size    = tbl["log"]["rotate_size"].value_or(10 * 1024 * 1024);
	log.rotate_count   = tbl["log"]["rotate_count"].value_or(1);
	log.flush_interval = tbl["log"]["flush_interval"].value_or(1);
	log.sync           = tbl["log"]["sync"].value_or(true);

	service.name      = tbl["service"]["name"].value_or(service.name);
	service.rtp_port  = tbl["service"]["rtp_port"].value_or(service.rtp_port);
	service.mice_port = tbl["service"]["mice_port"].value_or(service.mice_port);
	service.no_p2p    = tbl["service"]["no_p2p"].value_or(service.no_p2p);
	service.no_mice   = tbl["service"]["no_mice"].value_or(service.no_mice);
	service.renderer  = tbl["service"]["renderer"].value_or(service.renderer);

	service.p2p.enable_hack =
		tbl["service"]["p2p"]["enable_hack"].value_or(service.p2p.enable_hack);
	service.p2p.config_only =
		tbl["service"]["p2p"]["config_only"].value_or(service.p2p.config_only);

	service.p2p.wps_pin = tbl["service"]["p2p"]["wps_pin"].value_or(service.p2p.wps_pin);
	service.p2p.go_freq = tbl["service"]["p2p"]["go_freq"].value_or(service.p2p.go_freq);
	service.p2p.go_intent =
		tbl["service"]["p2p"]["go_intent"].value_or(service.p2p.go_intent);
	service.p2p.go_postfix =
		tbl["service"]["p2p"]["go_postfix"].value_or(service.p2p.go_postfix);
	service.p2p.wps_method =
		tbl["service"]["p2p"]["wps_method"].value_or(service.p2p.wps_method);
	service.p2p.wps_timeout =
		tbl["service"]["p2p"]["wps_timeout"].value_or(service.p2p.wps_timeout);
	service.p2p.throughput =
		tbl["service"]["p2p"]["throughput"].value_or(service.p2p.throughput);

	service.rtsp.debug  = tbl["service"]["rtsp"]["debug"].value_or(service.rtsp.debug);
	service.rtsp.vcodec = tbl["service"]["rtsp"]["vcodec"].value_or(service.rtsp.vcodec);
	service.rtsp.acodec = tbl["service"]["rtsp"]["acodec"].value_or(service.rtsp.acodec);
	service.rtsp.uibc_caps =
		tbl["service"]["rtsp"]["uibc_caps"].value_or(service.rtsp.uibc_caps);

	return true;
}

void Config::dump(SView path) {
	auto tbl_log = toml::table{
		{"dir",            log.dir           },
		{"level_term",     log.level_term    },
		{"level_file",     log.level_file    },
		{"rotate_size",    log.rotate_size   },
		{"rotate_count",   log.rotate_count  },
		{"flush_interval", log.flush_interval},
		{"sync",           log.sync          },
		{"pattern",        log.pattern       },
	};

	auto tbl_rtsp = toml::table{
		{"debug",     service.rtsp.debug    },
		{"acodec",    service.rtsp.acodec   },
		{"vcodec",    service.rtsp.vcodec   },
		{"uibc_caps", service.rtsp.uibc_caps},
	};

	auto tbl_p2p = toml::table{
		{"enable_hack", service.p2p.enable_hack},
        {"config_only", service.p2p.config_only},

		{"go_freq",     service.p2p.go_freq    },
        {"go_intent",   service.p2p.go_intent  },
		{"go_postfix",  service.p2p.go_postfix },

		{"wps_method",  service.p2p.wps_method },
        {"wps_pin",     service.p2p.wps_pin    },
		{"wps_timeout", service.p2p.wps_timeout},

		{"throughput",  service.p2p.throughput },
	};

	auto tbl_service = toml::table{
		{"name",      service.name     },
		{"uuid",      service.uuid     },
		{"renderer",  service.renderer },
		{"rtp_port",  service.rtp_port },
		{"mice_port", service.mice_port},
		{"no_mice",   service.no_mice  },
		{"no_p2p",    service.no_p2p   },
		{"rtsp",      tbl_rtsp         },
		{"p2p",       tbl_p2p          },
	};

	auto tbl = toml::table{
		{"name",    name       },
		{"version", version    },
		{"log",     tbl_log    },
		{"service", tbl_service},
	};

	const auto path_out = (path == "" ? path_dump : path);

	auto logger = spdlog::default_logger()->clone("config");
	logger->info("dump: {}", path_out);

	if (path_out == "-") {
		std::cout << "--------\n"
				  << "# config: " << path_load << "\n"
				  << tbl << "\n--------" << std::endl;
	} else {
		std::fstream s(path_out.data(), s.binary | s.trunc | s.out);
		if (!s.is_open()) {
			std::cerr << "* failed to open: " << path_out << '\n';
		} else {
			s << tbl;
			s.close();
		}
	}
}

bool Config::verify() {
	auto logger = spdlog::default_logger()->clone("config");

	try {
		if (stof(version) > stof(std::string(CONF_VERSION))) {
			logger->error("unsupported version: {}", version);
			return false;
		}
	} catch (std::invalid_argument const & ex) {
		logger->error("invalid version: {}", version);
		return false;
	}

	if (service.mice_port != 7250)
		logger->warn("settings: mice control port is not the standard 7250/tcp, cur: {}",
		             service.mice_port);

	if (service.name.size() == 0) {
		logger->info("service name empty, trying to get hostname");

		char buffer[28];
		int  ret = gethostname(buffer, sizeof(buffer));
		if (ret == -1)
			switch (errno) {
			case ENAMETOOLONG:
				logger->warn("hostname too long, truncated");
				break;
			default:
				logger->error("failed to get hostname");
				return false;
			}

		// anyway, the buffer must be null-terminated(in case it's too long)
		buffer[sizeof(buffer) - 1] = 0;
		service.name               = buffer;
	}

	// ref: MS-MICE SPEC: 2.2.8.2
	if (service.name.find('.') != service.name.npos) {
		logger->warn("service name({}) contains '.'", service.name);
		service.name = std::regex_replace(service.name, std::regex("\\."), "_");
		logger->info("service name set to: {}", service.name);
	}

	{ // uuid check
		uuid_t buf;
		auto   gen_uuid = true;

		if (service.uuid.size() > 0) {
			auto ret = uuid_parse(service.uuid.c_str(), buf);
			if (ret == 0)
				gen_uuid = false;
			else
				logger->warn("invalid uuid: {}", service.uuid);
		}

		if (gen_uuid) {
			uuid_generate(buf);
			char uuid_str[36];
			uuid_unparse(buf, uuid_str);

			service.uuid = std::string(uuid_str, sizeof(uuid_str));
			logger->info("gen uuid: {}", service.uuid);
		}
	}

	{ // wps_pin check
		auto all_digit = [](const std::string & s) {
			for (auto c : s) {
				if (!std::isdigit(c))
					return false;
			}
			return true;
		};
		auto pin_len = service.p2p.wps_pin.size();
		if ((pin_len != 0) && !((pin_len == 8) && all_digit(service.p2p.wps_pin))) {
			logger->warn("ignore invalid WPS PIN: {}", service.p2p.wps_pin);
			service.p2p.wps_pin.clear();
		}
	}

	if (service.p2p.go_intent > 15) {
		logger->warn("ignore invalid go_intent: {}", service.p2p.go_intent);
		service.p2p.go_intent = 14;
	}

	if (service.p2p.go_postfix.size() == 0) {
		service.p2p.go_postfix = "-" + service.uuid.substr(0, 4);
		logger->info("using random go postfix: {} ..", service.p2p.go_postfix);
	}

	return true;
}

Config get_config_with_args(argparse::ArgumentParser & parser) {
	Config config;

	// op is verified on arg parse
	config.op = std::unordered_map<SView, Operation>{
		{"dump", OP_DUMP_CONFIG},
		{"run",  OP_RUN        },
		{"test", OP_TEST       },
	}[parser.get<std::string>("op")];

	// try get config path given by args
	auto cfg_path = parser.get<std::string>("--config");
	cfg_path      = config.try_get_config_path(cfg_path);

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

	if (parser.is_used("--p2p-on"))
		config.service.no_p2p = !parser.get<bool>("--p2p-on");
	if (parser.is_used("--p2p-off"))
		config.service.no_p2p = parser.get<bool>("--p2p-off");

	if (parser.is_used("--mice-on"))
		config.service.no_mice = !parser.get<bool>("--mice-on");
	if (parser.is_used("--mice-off"))
		config.service.no_mice = parser.get<bool>("--mice-off");

	if (parser.is_used("--rtp-port"))
		config.service.rtp_port = parser.get<int>("--rtp-port");

	if (parser.is_used("--mice-port"))
		config.service.mice_port = parser.get<int>("--mice-port");

	return config;
}

//	== 配置文件与命令行参数的处理逻辑
//
//	- 目标优先级：
// 	命令行参数 > 配置文件 > 硬编码
//
//	- 实际处理逻辑：
//	1. 读取配置文件: as_T() 检查配置信息是否存在（部分参数不检查，提供默认值）
//		. 存在则赋值（覆盖硬编码的值）
//		. 不存在则跳过（使用硬编码的初始值）
//
//	2. 参数解析：is_used() 检查参数是否声明（部分仅从命令行获取的选项除外）
// 		. 有声明则使用命令行参数覆盖
// 		. 无声明则跳过（命令行默认值被忽略）
//
//	- 理想处理逻辑：
// 	1. 命令行参数有声明：使用声明值
//
// 	2. 命令行参数未声明（有默认值）
// 		. 配置文件中存在：使用配置文件的值
//		. 配置文件中不存在：使用参数默认值
//
// 	3. 命令行参数未声明（无默认值）
// 		. 配置文件中存在：使用配置文件的值
//		. 配置文件中不存在：使用硬编码的值
//
//	- 说明：为简化处理，避免多次检查：
//	1. 默认值在初始化或读配置文件时通过硬编码给出
//	2. 命令行参数的默认值与硬编码的默认值保持一致，只作提示
