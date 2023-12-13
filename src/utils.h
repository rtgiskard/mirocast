#ifndef INCLUDE_M_UTILS_H
#define INCLUDE_M_UTILS_H

#include <bit>
#include <string>
#include <vector>
#include <array>
#include <cassert>

#include "types.h"

template <typename... Ts>
std::array<std::byte, sizeof...(Ts)> make_bytes(Ts &&... args) noexcept {
	return {std::byte(std::forward<Ts>(args))...};
}

template <typename T>
inline void buf_write_BE(std::byte *& ptr, const T & value) {
	// bytes order use big-endian
	assert(ptr);

	if constexpr (std::endian::native == std::endian::big) {
		// native big endian, just copy
		*(T *)ptr  = value;
		ptr       += sizeof(T);

	} else if constexpr (std::endian::native == std::endian::little) {
		// le -> be, reverse byte by byte
		for (int i = sizeof(T); i--;)
			*ptr++ = ((std::byte *)&value)[i];

	} else
		// TODO: mixed endian, unhandled
		return;
}

template <typename T>
inline void buf_read_num_from_BE(const std::byte * ptr, T * value) {
	// bytes order use big-endian
	assert(ptr);

	if constexpr (std::endian::native == std::endian::big) {
		// native big endian, just copy
		*value = *(T *)ptr;

	} else if constexpr (std::endian::native == std::endian::little) {
		*value = 0;
		for (uint i = 0; i < sizeof(T); i++)
			*value = (*value) << 8 | (T)ptr[i];

	} else
		// TODO: mixed endian, unhandled
		return;
}

template <typename T>
concept T_Str = std::same_as<T, SView> || std::same_as<T, std::string>;

template <T_Str T>
std::vector<std::string> m_split(const T & text, SView delim);

std::string get_util_path(SView util);

std::string get_ip_with_mac_from_leasefile(SView mac, SView path);

#endif
