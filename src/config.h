#ifndef INCLUDE_CONFIG_H
#define INCLUDE_CONFIG_H

#include <string>
#include <argparse/argparse.hpp>

#include "types.h"

enum Operation {
	OP_RUN,
	OP_TEST,
	OP_DUMP_CONFIG,
};

struct RtspSettings {
	std::string acodec    = "";
	std::string vcodec    = "";
	std::string uibc_caps = "";
};

struct ServiceSettings {
	std::string name = ""; // wfd name, leave empty to use hostname

	int  rtp_port  = 7236; // udp port for renderer to attach to play rtp stream
	int  mice_port = 7250; // mice tcp control port, should be 7250
	bool no_p2p    = true; // disable wifi p2p

	std::string renderer = ""; // cmd to render the media stream instead when set

	RtspSettings rtsp; // rtsp params
};

struct LogSettings {
	std::string name       = "main";
	std::string dir        = "";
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

	std::string try_get_config_path(SView path = "");
	std::string get_fallback_log_dir();

	bool load(SView path);
	void dump(SView path = "");
	bool verify();
};

Config get_config_with_args(argparse::ArgumentParser & parser);

#endif
