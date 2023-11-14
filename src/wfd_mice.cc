#include <string>

#include "spdlog/fmt/bin_to_hex.h"

#include "wfd_mice.h"

static bool connection_read_info(GSocketConnection * conn, std::string & addr, int & port) {
	GError * error       = nullptr;
	auto     socket_addr = g_socket_connection_get_remote_address(conn, nullptr);
	if (error) {
		g_error_free(error);
		return false;
	}
	auto inet_addr = g_inet_socket_address_get_address((GInetSocketAddress *)socket_addr);
	auto addr_c    = g_inet_address_to_string(inet_addr);

	addr = addr_c; // convert to string
	port = g_inet_socket_address_get_port((GInetSocketAddress *)socket_addr);

	g_free(addr_c);
	g_object_unref(socket_addr);
	return true;
}

static gboolean on_read_r2_cmd_cb(GIOChannel * channel, GIOCondition condition,
                                  gpointer user_data) {
	auto data   = (MiceWatchData *)user_data;
	auto mice   = data->mice;
	auto logger = data->mice->logger;

	// get connection addr and port
	std::string addr;
	int         port;
	connection_read_info(data->conn, addr, port);

	// TODO: what if read size larger than buffer
	gsize     length = 0;
	GError *  error  = nullptr;
	GIOStatus status = g_io_channel_read_chars(channel, (gchar *)mice->buffer,
	                                           sizeof(mice->buffer), &length, &error);
	if (error) {
		logger->error("failed to read r2 cmd: {}", error->message);
		g_error_free(error);
	}

	auto release = [](MiceWatchData * data) {
		g_object_unref(data->conn);
		g_io_channel_unref(data->channel);
		delete data;
	};

	switch (status) {
	case G_IO_STATUS_EOF:
		logger->info("closed connection from: {}:{}", addr, port);
		mice->terminate_connection(data->conn);
		release(data);
		return G_SOURCE_REMOVE;
	case G_IO_STATUS_ERROR:
		logger->warn("channel read: error");
		mice->terminate_connection(data->conn);
		release(data);
		return G_SOURCE_REMOVE;
	case G_IO_STATUS_AGAIN:
		logger->warn("channel read: again");
		return G_SOURCE_CONTINUE;
	case G_IO_STATUS_NORMAL:
		mice->process_buffer(length, data->conn);
		return G_SOURCE_CONTINUE;
	default:
		return G_SOURCE_CONTINUE;
	}
}

static bool on_incoming_cb(GSocketService * service, GSocketConnection * connection,
                           GObject * source_object, gpointer user_data) {
	auto mice = (WfdMICE *)user_data;

	// get addr and port
	std::string addr;
	int         port;
	connection_read_info(connection, addr, port);

	mice->logger->info("incoming: {}:{}", addr, port);

	// TODO: terminate new connection if already connected
	if (mice->connected) {
		mice->logger->warn("already connected, ignore new connection");
		mice->terminate_connection(connection);
		return false;
	} else
		mice->connected = true;

	// monitor socket with gio channel
	GSocket *    socket  = g_socket_connection_get_socket(connection);
	GIOChannel * channel = g_io_channel_unix_new(g_socket_get_fd(socket));

	// the data is binary
	g_io_channel_set_encoding(channel, nullptr, nullptr);

	// add to watch, ref connection to avoid auto unref after cb
	g_object_ref(connection);
	auto data = new MiceWatchData{
		.mice    = mice,
		.conn    = connection,
		.channel = channel,
	};

	auto condition = G_IO_IN | G_IO_HUP;
	g_io_add_watch(channel, GIOCondition(condition), on_read_r2_cmd_cb, data);

	return true;
}

WfdMICE::WfdMICE(ServiceSettings * settings) : settings(settings) {
	logger = spdlog::default_logger()->clone("mice");
}

WfdMICE::~WfdMICE() { detach(); }

void WfdMICE::terminate_connection(GSocketConnection * conn) {
	if (!conn)
		return;

	auto socket = g_socket_connection_get_socket(conn);
	if (g_socket_is_connected(socket))
		g_socket_close(socket, nullptr);

	connected = false;
}

void WfdMICE::process_buffer(int length, GSocketConnection * conn) {
	logger->trace("process buffer, data[{}]: {}", length,
	              spdlog::to_hex(buffer, buffer + length));

	// TODO: what if buffer has incomple message
	std::byte * ptr = buffer;
	while (length > 0) {
		// endian conversion for r2 message size for direct map
		std::swap(ptr[0], ptr[1]);

		// map the buffer directly to tlv to get the info
		R2_Message msg = R2_Message{
			.size    = ((R2_Message *)ptr)->size,
			.version = ((R2_Message *)ptr)->version,
			.cmd     = ((R2_Message *)ptr)->cmd,
			.msg     = ptr + 4,
		};

		// handle the msg message
		handle_r2_cmd(&msg, conn);

		// avoid dead loop, just in case
		assert(msg.size > 0);

		length -= msg.size;
		ptr    += msg.size;
	}
}

bool WfdMICE::handle_r2_cmd(R2_Message * msg, GSocketConnection * conn) {
	logger->debug("handle R2 cmd: {}, {}, {:#04x}", msg->size, msg->version, msg->cmd);

	switch (msg->cmd) {
	case SOURCE_READY:
		process_cmd_source_ready(msg, conn);
		break;
	case STOP_PROJECTION:
		process_cmd_stop_projection(msg, conn);
		break;
	default:
		// TODO: ignore any other cmd
		return false;
	}

	return true;
}

uint WfdMICE::read_tlv_source_ready(std::byte * ptr, uint8_t & type, void *& value) {
	// TODO: endian conversion, side effect: second read will get wrong data

	// get msg length
	std::swap(ptr[1], ptr[2]);
	uint16_t length = *(uint16_t *)(ptr + 1);

	type = (uint8_t)ptr[0];
	switch (type) {
	case 0x00: // FRIENDLY_NAME
		// it's UTF-16 with BOM mark 0xff 0xfe, convert to utf8
		{
			glong   r_ct, w_ct;
			gchar * name =
				g_utf16_to_utf8((gunichar2 *)(ptr + 3), length / 2, &r_ct, &w_ct, nullptr);

			// detect and remove BOM for utf8
			int BOM[] = {0xEF, 0xBB, 0xBE};

			auto s = name;
			if (std::strncmp(name, (char *)BOM, 3)) {
				s    += 3;
				w_ct -= 3;
			}

			value = new char[w_ct + 1];
			memcpy(value, s, w_ct);
			((char *)value)[w_ct] = '\0';

			g_free(name);
		}

		break;
	case 0x02: // RTSP_PORT
		// assume little endian, convert from big endian
		std::swap(ptr[3], ptr[4]);
		value = new uint16_t{*(uint16_t *)(ptr + 3)};
		break;
	case 0x03: // SOURCE_ID
	default:
		break;
	}

	return length + 3; // the byte length of the full tlv
}

void WfdMICE::process_cmd_source_ready(R2_Message * msg, GSocketConnection * conn) {
	uint        tlv_size = msg->size - 4;
	std::byte * ptr      = msg->msg;

	uint        port = 7236; // rtsp port, default to 7236
	std::string name;        // friendly name

	// get addr and port
	std::string conn_addr;
	int         conn_port;
	connection_read_info(conn, conn_addr, conn_port);

	while (tlv_size > 0) {
		// data is malloc in read_tlv_source_ready
		uint8_t  type;
		void *   data = nullptr;
		uint16_t size = read_tlv_source_ready(ptr, type, data);

		// get data and release the malloc
		if (type == 0x00) {
			name = (char *)data;
			delete[] (char *)data;
		} else if (type == 0x02) {
			port = *(uint16_t *)data;
			delete (uint16_t *)data;
		}

		ptr      += size;
		tlv_size -= size;
	}

	logger->info("peer({}, {}): source ready", name, conn_addr);
	launch_rtsp_connection(conn_addr, port);
}

void WfdMICE::process_cmd_stop_projection(R2_Message * msg, GSocketConnection * conn) {
	if (rtsp_client)
		rtsp_client->disconnect();
}

bool WfdMICE::launch_rtsp_connection(SView addr, int port) {
	logger->info("launch rtsp connection");

	if (!rtsp_client)
		rtsp_client = new WfdRTSP(settings);

	rtsp_client->connect(addr, port);

	return true;
}

bool WfdMICE::attach(SView addr, int port) {

	if (server) {
		logger->warn("already attached!");
		return false;
	}

	server = g_socket_service_new();

	GInetAddress *   inet_addr   = g_inet_address_new_from_string(addr.data());
	GSocketAddress * socket_addr = g_inet_socket_address_new(inet_addr, port);

	GError * error = nullptr;
	g_socket_listener_add_address((GSocketListener *)server, socket_addr,
	                              G_SOCKET_TYPE_STREAM, G_SOCKET_PROTOCOL_TCP, nullptr,
	                              nullptr, &error);

	g_object_unref(socket_addr);
	g_object_unref(inet_addr);

	if (error) {
		logger->error("failed to init nm client: {}", error->message);
		g_error_free(error);

		g_object_unref(server);
		server = nullptr;

		return false;
	}

	g_signal_connect(server, "incoming", G_CALLBACK(on_incoming_cb), this);

	logger->info("bind to: {}:{}", addr, port);
	g_socket_service_start(server);

	return true;
}

void WfdMICE::detach() {

	if (server) {
		g_socket_service_stop(server);
		g_socket_listener_close((GSocketListener *)server);
		g_object_unref(server);
		server = nullptr;
	}

	if (rtsp_client) {
		delete rtsp_client;
		rtsp_client = nullptr;
	}
}
