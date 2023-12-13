#ifndef INCLUDE_M_UTILS_GIO_H
#define INCLUDE_M_UTILS_GIO_H

#include <string>

#include <gio/gio.h>

#include "types.h"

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

void          m_gloop_wait(uint msec);
bool          m_gsub_call(SView cmd, bool silent = true, bool wait = false,
                          GAsyncReadyCallback cb = nullptr, gpointer data = nullptr);
GSubprocess * m_gsub_process(SView cmd, bool silent, bool wait, GAsyncReadyCallback cb,
                             gpointer data);

#endif
