#include <unordered_map>
#include <fmt/core.h>

#include "wfd_codec.h"

const auto CodecNames = std::unordered_map<WfdAudioCodecType, SView>{
	{WFD_AUDIO_LPCM, "LPCM"},
	{WFD_AUDIO_AAC,  "AAC" },
	{WFD_AUDIO_AC3,  "AC3" },
};

bool WfdAudioCodec::from_desc(SView desc) {
	return true;
}

std::string WfdAudioCodec::to_desc() {
	if (CodecNames.find(format) == CodecNames.end())
		return "";

	return fmt::format("{} {:08x} {:02x}", CodecNames.at(format), modes, latency);
}

bool WfdVideoCodec::from_desc(SView desc) {
	return true;
}

std::string WfdVideoCodec::to_desc() {
	return "";
}
