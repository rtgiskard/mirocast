#define DOCTEST_CONFIG_IMPLEMENTATION_IN_DLL
#include <doctest.h>

#include <span>
#include <string>
#include <iostream>
#include <gio/gio.h>

#define BYTES_SAMPLE \
	{ 0x01, 0x02, 0x03, 0x04, 0x05, 0x06 }

template <typename T>
static inline GVariant * m_gv_new_ay(const T * bytes, const uint len) {
	return g_variant_new_fixed_array(G_VARIANT_TYPE_BYTE, bytes, len, sizeof(T));
}

static inline void m_gv_print(GVariant * v, std::string name) {
	g_autofree gchar * str = g_variant_print(v, true);
	std::cout << name << ": " << str << std::endl;
}

TEST_CASE("gvariant") {

	guint8 bytes[] = BYTES_SAMPLE;

	GVariant * v = nullptr;
	char *     s = nullptr;
	size_t     n = 0;
	bool       ret;

	{ // ay
		// build
		v = m_gv_new_ay(bytes, sizeof(bytes));
		m_gv_print(v, "ay");

		// read
		auto p = (guint8 *)g_variant_get_fixed_array(v, &n, 1);

		for (int j = 0; auto i : std::span{p, n})
			CHECK(bytes[j++] == i);

		g_variant_unref(v);
	}

	{ // (a{sv})
		// build
		GVariantBuilder builder;
		g_variant_builder_init(&builder, G_VARIANT_TYPE_VARDICT);
		g_variant_builder_add(&builder, "{sv}", "name", g_variant_new_string("??"));
		g_variant_builder_add(&builder, "{sv}", "data", m_gv_new_ay(bytes, sizeof(bytes)));
		g_variant_builder_add(&builder, "{sv}", "enable", g_variant_new_boolean(false));
		g_variant_builder_add(&builder, "{sv}", "key", g_variant_new_string("****"));
		g_variant_builder_add(&builder, "{sv}", "count", g_variant_new_int32(7));

		// TODO: not allowed
		// GVariant * v = g_variant_builder_end(&builder); // a{sv}
		// m_gv_print(v, "v");

		v = g_variant_new("(a{sv})", &builder); // (a{sv})
		m_gv_print(v, "(a{sv})");

		// read: (a{sv}) -> a{sv}
		GVariant * vt = nullptr;
		g_variant_get(v, "(@a{sv})", &vt);
		g_variant_unref(v);

		// read
		ret = g_variant_lookup(vt, "key", "&s", &s);
		CHECK(ret);
		CHECK(strcmp(s, "****") == 0);

		GVariant * v_ay = nullptr;

		ret = g_variant_lookup(vt, "xx", "@ay", &v_ay);
		CHECK(!ret);

		ret = g_variant_lookup(vt, "data", "@ay", &v_ay);
		CHECK(ret);

		auto p = (guint8 *)g_variant_get_fixed_array(v_ay, &n, 1);

		for (int j = 0; auto i : std::span{p, n})
			CHECK(bytes[j++] == i);

		g_variant_unref(v_ay);

		// **** variant dict, use variant in the upper block
		// (a{sv}) read with dict

		auto dict = g_variant_dict_new(vt);
		g_variant_unref(vt);

		guint32 count;
		v = nullptr;

		if (g_variant_dict_lookup(dict, "count", "u", &count)) {
			CHECK(count == 7);
			g_variant_dict_insert(dict, "count", "u", count + 1);
			v = g_variant_dict_end(dict);
		}

		if (v)
			g_variant_unref(v);

		g_variant_dict_unref(dict);
	}

	{ // "as"
		// build
		const char *    words[] = {"aoe", "abc", "def"};
		GVariantBuilder builder;
		g_variant_builder_init(&builder, G_VARIANT_TYPE("as"));
		g_variant_builder_add(&builder, "s", words[0]);
		g_variant_builder_add(&builder, "s", words[1]);
		g_variant_builder_add(&builder, "s", words[2]);
		v = g_variant_new("as", &builder);
		m_gv_print(v, "as");

		// read
		char ** ss = nullptr;
		g_variant_get(v, "^a&s", &ss);
		int i = 0;
		for (char ** p = ss; *p; ++p)
			CHECK(strcmp(*p, words[i++]) == 0);

		g_free(ss);
		g_variant_unref(v);
	}

	{ // "(us)"
		// build
		v = g_variant_new("(us)", 2, "abc123");
		m_gv_print(v, "(us)");

		// read
		g_variant_get_child(v, 1, "s", &s);
		g_variant_get_child(v, 0, "u", &n);

		CHECK(strcmp(s, "abc123") == 0);
		CHECK(n == 2);

		g_free(s);

		g_variant_unref(v);
	}
}

TEST_CASE("gv_notify") {
	auto type = "(susssasa{sv}i)";

	GVariantBuilder params;
	g_variant_builder_init(&params, G_VARIANT_TYPE(type));
	g_variant_builder_add(&params, "s", "mirocast");
	g_variant_builder_add(&params, "u", 0);
	g_variant_builder_add(&params, "s", "application-rss+xml-symbolic");
	g_variant_builder_add(&params, "s", "Mirocast PIN:");
	g_variant_builder_add(&params, "s", "code: <b>12345678</b>");

	g_variant_builder_open(&params, G_VARIANT_TYPE("as"));
	g_variant_builder_close(&params);

	g_variant_builder_open(&params, G_VARIANT_TYPE_VARDICT);
	g_variant_builder_add(&params, "{sv}", "urgency",
	                      g_variant_new_byte(0x02)); // Critical, no auto hide
	g_variant_builder_add(&params, "{sv}", "category", g_variant_new_string("device"));
	g_variant_builder_close(&params);

	g_variant_builder_add(&params, "i", 0);

	auto v_params = g_variant_builder_end(&params); // end with data on stack, no free
	m_gv_print(v_params, "params");

	const char * NOTIFY_DBUS_PATH = "/org/freedesktop/Notifications";
	const char * NOTIFY_DBUS_NAME = "org.freedesktop.Notifications";
	const char * NOTIFY_DBUS_IF   = "org.freedesktop.Notifications";

	GError * err = nullptr;

	auto bus  = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, NULL);
	auto vret = g_dbus_connection_call_sync(
		bus, NOTIFY_DBUS_NAME, NOTIFY_DBUS_PATH, NOTIFY_DBUS_IF, "Notify", v_params,
		G_VARIANT_TYPE("(u)"), G_DBUS_CALL_FLAGS_NONE, -1, NULL, &err);
	if (err) {
		std::cout << err->message << std::endl;
		g_error_free(err);
	} else {
		guint32 ret = 0;
		g_variant_get(vret, "(u)", &ret);
		g_variant_unref(vret);
	}

	g_dbus_connection_close_sync(bus, NULL, NULL);
	g_object_unref(bus);
}
