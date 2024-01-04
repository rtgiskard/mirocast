#include <string>
#include <unordered_map>

#include <fmt/core.h>

#include "utils.h"
#include "wfd_codec.h"

const auto CodecNames = std::unordered_map<WfdAudioCodecType, SView>{
	{WFD_AUDIO_LPCM, "LPCM"},
	{WFD_AUDIO_AAC,  "AAC" },
	{WFD_AUDIO_AC3,  "AC3" },
};

bool WfdAudioCodec::from_desc(SView desc) {
	SView _ref = "AC3 00000007 00";

	if (desc == "none")
		return true;

	// codec name may be 3 or 4 chars
	if (desc.size() != _ref.size() && desc.size() != _ref.size() + 1)
		return false;

	auto tokens     = m_split(desc, " ");
	auto tokens_ref = m_split(_ref, " ");

	if (tokens.size() != tokens_ref.size())
		return false;

	for (uint i = 1; i < tokens.size(); i++)
		if (tokens[i].size() != tokens_ref[i].size())
			return false;

	bool type_set = false;
	for (auto [c, n] : CodecNames) {
		if (n == tokens[0]) {
			type     = c;
			type_set = true;
			break;
		}
	}
	if (!type_set)
		return false;

	try {
		modes   = std::stoi(std::string(tokens[1]), nullptr, 16);
		latency = std::stoi(std::string(tokens[2]), nullptr, 16);
	} catch (...) {
		return false;
	}

	return true;
}

std::string WfdAudioCodec::to_desc() {
	if (CodecNames.find(type) == CodecNames.end())
		return "";

	return fmt::format("{} {:08x} {:02x}", CodecNames.at(type), modes, latency);
}

bool WfdVideoCodec::from_desc(SView desc) {
	// TODO: single video codec only at the time
	SView _ref = "00 00 02 10 07FFFFFF 00000000 00000000 00 0000 0000 00 none none";

	if (desc == "none")
		return true;

	if (desc.size() != _ref.size())
		return false;

	auto tokens     = m_split(desc, " ");
	auto tokens_ref = m_split(_ref, " ");

	if (tokens.size() != tokens_ref.size())
		return false;

	for (uint i = 0; i < tokens.size(); i++)
		if (tokens[i].size() != tokens_ref[i].size())
			return false;

	try {
		uint i = 0;

		native     = std::stoi(std::string(tokens[i++]), nullptr, 16);
		prefer_sup = std::stoi(std::string(tokens[i++]), nullptr, 16);

		profile          = std::stoi(std::string(tokens[i++]), nullptr, 16);
		level            = std::stoi(std::string(tokens[i++]), nullptr, 16);
		cea_sup          = std::stoi(std::string(tokens[i++]), nullptr, 16);
		vesa_sup         = std::stoi(std::string(tokens[i++]), nullptr, 16);
		hh_sup           = std::stoi(std::string(tokens[i++]), nullptr, 16);
		latency          = std::stoi(std::string(tokens[i++]), nullptr, 16);
		min_slice_size   = std::stoi(std::string(tokens[i++]), nullptr, 16);
		slice_enc_params = std::stoi(std::string(tokens[i++]), nullptr, 16);
		frame_rate_sup   = std::stoi(std::string(tokens[i++]), nullptr, 16);

		if (tokens[i] != "none")
			max_hres = std::stoi(std::string(tokens[i++]), nullptr, 16);
		if (tokens[i] != "none")
			max_vres = std::stoi(std::string(tokens[i++]), nullptr, 16);
	} catch (...) {
		return false;
	}

	return true;
}

std::string WfdVideoCodec::to_desc() {
	auto m_vres = prefer_sup ? fmt::format("{:04x}", max_vres) : "none";
	auto m_hres = prefer_sup ? fmt::format("{:04x}", max_hres) : "none";

	return fmt::format(
		"{:02x} {:02x} {:02x} {:02x} {:08x} {:08x} {:08x} {:02x} {:04x} {:04x} {:02x} {} {}",
		native, prefer_sup, profile, level, cea_sup, vesa_sup, hh_sup, latency,
		min_slice_size, slice_enc_params, frame_rate_sup, m_hres, m_vres);
}
