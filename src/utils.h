#ifndef INCLUDE_M_UTILS_H
#define INCLUDE_M_UTILS_H

#include <bit>
#include <string>
#include <cassert>

#include <gio/gio.h>

static inline void m_gv_free(GVariant * v) {
	if (v)
		g_variant_unref(v);
}

template <typename T>
static inline void m_gobj_unref(T & obj) {
	if (obj) {
		g_object_unref(obj);
		obj = nullptr;
	}
}

template <typename T>
static inline GVariant * m_gv_new_ay(const T * bytes, const uint len) {
	return g_variant_new_fixed_array(G_VARIANT_TYPE_BYTE, bytes, len, sizeof(T));
}

static inline std::string m_gv_get_string(GVariant * v) {
	gsize        length = 0;
	const char * cs     = g_variant_get_string(v, &length);
	return std::string(cs, length);
}

static inline void m_gloop_wait(uint msec) {
	// wait with nested mainloop
	auto loop = g_main_loop_new(nullptr, false);

	auto on_timeout_exit = [](void * data) {
		g_main_loop_quit((GMainLoop *)data);
		return G_SOURCE_REMOVE;
	};

	// wait in milliseconds (1/1000ths of a second)
	g_timeout_add(msec, on_timeout_exit, loop);

	g_main_loop_run(loop);
	g_main_loop_unref(loop);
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

template <typename... Ts>
std::array<std::byte, sizeof...(Ts)> make_bytes(Ts &&... args) noexcept {
	return {std::byte(std::forward<Ts>(args))...};
}

#endif
