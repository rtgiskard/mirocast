#ifndef INCLUDE_CONFIG_H
#define INCLUDE_CONFIG_H

#include <string>
#include <vector>
#include <argparse/argparse.hpp>

#include "types.h"

enum Operation {
	OP_RUN,
	OP_TEST,
	OP_DUMP_CONFIG,
};

struct RtspSettings {
	bool debug   = false; // dump rtsp messages
	int  retry   = 5;     // retry on connect
	int  timeout = 5;     // s, rtsp operation timeout

	uint idr_intv = 0; // ms, IDR refresh request interval, 0 to disable

	int rtp_port  = 7236; // udp port for rtp, renderer attach to it to receive stream
	int rtcp_port = 7237; // udp port for rtcp, along with rtp, -1 to disable

	std::string acodec;
	std::string vcodec;
	std::string uibc_caps;
};

struct P2PSettings {
	bool enable_hack = false; // hack for wifi p2p
	bool config_only = false; // only config, no other handle

	uint        go_freq   = 0;  // valid wifi freq, 0 to auto select
	uint        go_intent = 15; // [0,15], the sink is intent to be GO
	std::string go_postfix;

	std::string wps_method = "pbc"; // "pbc", "pin"/"display", "keypad"
	std::string wps_pin;            // use a fixed pin code for connection
	uint        wps_timeout = 15;   // s, WPS provisioning timeout, ref: wpas devel/p2p.html

	uint        throughput = 1000; // Mbps, Max average throughput of the WFD Device
	std::string ifname;            // wifi interface for p2p operation

	std::vector<std::string> addrs;  // addr for direct connection
	std::vector<MAC>         macs;   // mac addr of wifi interface
	std::vector<MAC>         bssids; // bssid of AP/GO device
};

struct ServiceSettings {
	std::string name; // wfd name, leave empty to use hostname
	std::string uuid; // fixed uuid, leave empty to use random uuid

	int  mice_port = 7250; // mice tcp control port, should be 7250
	bool no_mice   = true; // mice switch
	bool no_p2p    = true; // wifi p2p switch

	std::string renderer; // cmd to render the media stream instead when set

	RtspSettings rtsp;
	P2PSettings  p2p;
};

struct LogSettings {
	std::string name = "main";
	std::string dir;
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

	std::string get_path_with_fallback(SView path = "");
	std::string get_fallback_log_dir();

	bool load(SView path);
	void dump(SView path = "");
	bool verify();
};

#endif
