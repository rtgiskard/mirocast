#ifndef INCLUDE_WFD_CODEC_H
#define INCLUDE_WFD_CODEC_H

#include <stdint.h>
#include <string>

#include "types.h"

enum WfdAudioCodecType {
	WFD_AUDIO_LPCM,
	WFD_AUDIO_AAC,
	WFD_AUDIO_AC3,
};

enum WfdVideoCodecProfile {
	WFD_H264_PROFILE_BASE       = 0x01,
	WFD_H264_PROFILE_HIGH       = 0x02,
	WFD_H264_PROFILE_CHROMECAST = 0x04,
};

class WfdAudioCodec {
  public:
	WfdAudioCodecType format;
	uint32_t          modes;
	uint8_t           latency;

  public:
	bool        from_desc(SView desc);
	std::string to_desc();
};

class WfdVideoCodec {
  public:
	uint8_t native;
	uint8_t prefer_sup;

	// h264 codec
	uint8_t  profile;
	uint8_t  level;
	uint16_t max_hres;
	uint16_t max_vres;

	// h264.misc
	uint32_t cea_sup;
	uint32_t vesa_sup;
	uint32_t hh_sup;

	uint8_t  latency;
	uint16_t min_slice_size;
	uint16_t slice_enc_params;
	uint8_t  frame_rate_sup;

  public:
	bool        from_desc(SView desc);
	std::string to_desc();
};

#endif
