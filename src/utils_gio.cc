#include <glib.h>

#include "log.h"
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

GSubprocess * m_gsub_process(SView cmd, bool silent, bool wait, GAsyncReadyCallback cb,
                             gpointer data) {
	gchar ** argv = nullptr;
	gint     argc = 0;

	GError * err = nullptr;
	g_shell_parse_argv(m_cs(cmd), &argc, &argv, &err);
	if (err) {
		spdlog::error("failed to parse args: {}", err->message);
		g_error_free(err);
		return nullptr;
	}

	int flags = 0;
	if (silent) {
		flags |= G_SUBPROCESS_FLAGS_STDOUT_SILENCE;
		flags |= G_SUBPROCESS_FLAGS_STDERR_SILENCE;
	}

#ifdef GLIB_VERSION_2_72
	flags |= G_SUBPROCESS_FLAGS_SEARCH_PATH_FROM_ENVP;
#endif

	auto p = g_subprocess_newv(argv, GSubprocessFlags(flags), &err);
	if (err) {
		spdlog::error("failed to run subp: {}", err->message);
		g_error_free(err);
	}

	if (argv)
		g_strfreev(argv);

	if (!err) {
		if (wait)
			g_subprocess_wait(p, nullptr, nullptr);

		if (cb)
			g_subprocess_wait_async(p, nullptr, cb, data);
	}

	return p;
}

bool m_gsub_call(SView cmd, bool silent, bool wait, GAsyncReadyCallback cb, gpointer data) {

	auto p = m_gsub_process(cmd, silent, wait, cb, data);

	// avoid memory leak: unref the process if no care
	if (p)
		g_object_unref(p); // this will not kill the process

	return p ? true : false;
}
