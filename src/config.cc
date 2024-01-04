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

std::string Config::get_path_with_fallback(SView path) {
	std::vector<std::string> paths;
	paths.push_back(std::string(path));

	// add fallback
	std::string basename = "config.toml";
	paths.push_back("./" + basename);
	paths.push_back("./data/" + basename);
	paths.push_back(fmt::format("{}/{}/{}", g_get_user_config_dir(), PRJ_NAME, basename));
	paths.push_back(fmt::format("/etc/{}/{}", PRJ_NAME, basename));

	for (auto path : paths)
		if (std::filesystem::is_regular_file(path))
			return path;

	return "";
}

std::string Config::get_fallback_log_dir() {
	std::string home_dir = g_get_home_dir();
	if (home_dir != "/root")
		return fmt::format("{}/.local/state/log", home_dir);
	else
		return fmt::format("/var/log/{}", PRJ_NAME);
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
	service.p2p.ifname = tbl["service"]["p2p"]["ifname"].value_or(service.p2p.ifname);

	service.rtsp.debug   = tbl["service"]["rtsp"]["debug"].value_or(service.rtsp.debug);
	service.rtsp.retry   = tbl["service"]["rtsp"]["retry"].value_or(service.rtsp.retry);
	service.rtsp.timeout = tbl["service"]["rtsp"]["timeout"].value_or(service.rtsp.timeout);
	service.rtsp.idr_intv =
		tbl["service"]["rtsp"]["idr_intv"].value_or(service.rtsp.idr_intv);
	service.rtsp.vcodec = tbl["service"]["rtsp"]["vcodec"].value_or(service.rtsp.vcodec);
	service.rtsp.acodec = tbl["service"]["rtsp"]["acodec"].value_or(service.rtsp.acodec);
	service.rtsp.uibc_caps =
		tbl["service"]["rtsp"]["uibc_caps"].value_or(service.rtsp.uibc_caps);
	service.rtsp.rtp_port =
		tbl["service"]["rtsp"]["rtp_port"].value_or(service.rtsp.rtp_port);
	service.rtsp.rtcp_port =
		tbl["service"]["rtsp"]["rtcp_port"].value_or(service.rtsp.rtcp_port);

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
        {"retry",     service.rtsp.retry    },
		{"timeout",   service.rtsp.timeout  },
        {"idr_intv",  service.rtsp.idr_intv },
		{"rtp_port",  service.rtsp.rtp_port },
        {"rtcp_port", service.rtsp.rtcp_port},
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
        {"ifname",      service.p2p.ifname     },
	};

	auto tbl_service = toml::table{
		{"name",      service.name     },
		{"uuid",      service.uuid     },
		{"renderer",  service.renderer },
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
		std::fstream s(std::string(path_out), s.binary | s.trunc | s.out);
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

	if (service.rtsp.retry <= 0) {
		logger->warn("invalid rtsp retry limit: {}", service.rtsp.retry);
		service.rtsp.retry = 5;
	}

	if (service.rtsp.timeout < 0) {
		logger->warn("invalid rtsp timeout limit: {}s", service.rtsp.timeout);
		service.rtsp.timeout = 5;
	}

	auto idr_intv = service.rtsp.idr_intv;
	if (idr_intv > 0 && (idr_intv < 200 || idr_intv > 5000)) {
		logger->warn("not recommend rtsp IDR refresh interval: {} ms", service.rtsp.idr_intv);
		service.rtsp.idr_intv = 1000;
	}

	return true;
}
