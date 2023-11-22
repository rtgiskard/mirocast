#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <regex>

std::string get_ip_with_mac_from_leasefile(const std::string & mac,
                                           const std::string & path) {
	std::ifstream file(path);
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
