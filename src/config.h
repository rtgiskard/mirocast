#ifndef INCLUDE_CONFIG_H
#define INCLUDE_CONFIG_H

#include <string>
#include <map>
#include <argparse/argparse.hpp>

#include "types.h"

enum Operation {
	OP_RUN,
	OP_TEST,
	OP_DUMP_CONFIG,
};

struct ServiceSettings {
	std::string name   = ""; // wfd name, leave empty to use hostname
	std::string player = ""; // external player for rtsp stream if set

	int port = 7236; // leave 0 to use default rtsp port

	std::string acodec    = "";
	std::string vcodec    = "";
	std::string uibc_caps = "";
};

struct LogSettings {
	std::string name       = "main";
	std::string dir        = "./logs";
	std::string level_term = "info";
	std::string level_file = "trace";
	std::string pattern    = "%Y%m%d_%H%M%S.%e %^%L%$ %n: %v";

	uint rotate_size    = 5 * 1024 * 1024;
	uint rotate_count   = 4;
	uint flush_interval = 1;
	bool sync           = true;
};

struct Config {

	// from args
	std::string    path_load;
	std::string    path_dump;
	enum Operation op;

	// from config
	std::string name;
	std::string version;

	LogSettings     log;
	ServiceSettings service;

	bool load(SView path);
	void dump(SView path = "");
};

Config get_config_with_args(argparse::ArgumentParser & parser);

#endif
