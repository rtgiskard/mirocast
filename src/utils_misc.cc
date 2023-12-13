#include <iostream>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <string>
#include <regex>

#include <fmt/core.h>

#include "const.h"
#include "utils.h"

template <T_Str T>
std::vector<std::string> m_split(const T & text, SView delim) {
	std::vector<std::string> result;

	for (size_t begin = 0, end = 0;;) {
		end = text.find(delim, begin);
		if (end != std::string::npos) {
			result.push_back(text.substr(begin, end - begin));
			begin = end + delim.size();
		} else {
			result.push_back(text.substr(begin));
			break;
		}
	}

	return result;
}

std::string get_util_path(SView util) {

	const std::vector<SView> search_paths = {
		"./tools",   // prefer utils in the source dir
		LIBEXEC_DIR, // fallback to the libexec dir
	};

	for (auto path : search_paths) {
		std::filesystem::path upath(fmt::format("{}/{}", path, util));
		if (std::filesystem::exists(upath))
			return upath.string();
	}

	return "";
}

std::string get_ip_with_mac_from_leasefile(SView mac, SView path) {
	std::ifstream file(m_cs(path));
	if (!file.is_open()) {
		std::cerr << "Error opening file: " << path << std::endl;
		return "";
	}

	std::regex  leaseEntryRegex(R"(^\s*lease\s+(\S+)\s*\{\s*$)");
	std::regex  hardwareRegex(R"(^\s*hardware ethernet\s+((\w{2}:){5}\w{2});\s*$)");
	std::smatch match;

	std::string line;
	std::string currentIP;

	bool fastskip = false;

	while (std::getline(file, line)) {
		if ((!fastskip) && std::regex_match(line, match, leaseEntryRegex)) {
			// Start of a new lease entry
			currentIP = match[1].str();

		} else if ((!fastskip) && std::regex_match(line, match, hardwareRegex)) {
			// Hardware entry inside a lease block
			if (match[1].str() == mac)
				return currentIP;

			fastskip = true;

		} else if (line.find("}") != std::string::npos) {
			currentIP.clear();
			fastskip = false;
		}
	}

	return ""; // MAC not found in the lease file
}
