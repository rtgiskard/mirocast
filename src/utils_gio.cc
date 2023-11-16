#include "utils_gio.h"

void m_gloop_wait(uint msec) {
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
