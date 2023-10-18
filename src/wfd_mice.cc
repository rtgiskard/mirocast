#include <bit>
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

	port = g_inet_socket_address_get_port((GInetSocketAddress *)socket_addr);
	addr = g_inet_address_to_string(inet_addr);

	g_object_unref(socket_addr);
	return true;
}

bool WfdMICE::launch_rtsp_client(SView addr, int port) {

	// TODO: init client on p2p connect
	// . how to free it
	// . work with glib mainloop only
	if (wfd_cli)
		wfd_cli = wfd_client_new();

	auto url = GstRTSPUrl{
		.transports = GST_RTSP_LOWER_TRANS_UDP,
		.family     = GST_RTSP_FAM_INET,
		.host       = (gchar *)addr.data(),
		.port       = (guint16)port,
	};

	GstRTSPConnection * conn = nullptr;
	gst_rtsp_connection_create(&url, &conn);

	gst_rtsp_client_set_connection((GstRTSPClient *)wfd_cli, conn);
	gst_rtsp_client_attach((GstRTSPClient *)wfd_cli, nullptr);

	gst_rtsp_connection_connect_usec(conn, 1e4);

	return true;
}

WfdMICE::WfdMICE() {
	// log with sub category
	logger = spdlog::default_logger()->clone("wfd_mice");

	// init gstreamer for gstreamer rtsp
	gst_init(nullptr, nullptr);
}

WfdMICE::~WfdMICE() { detach(); }

bool WfdMICE::on_incoming_cb(GSocketService * service, GSocketConnection * connection,
                             GObject * source_object, gpointer user_data) {
	auto self = (WfdMICE *)user_data;

	// get addr and port
	std::string addr;
	int         port;
	connection_read_info(connection, addr, port);

	self->logger->info("incoming: {}:{}", addr, port);

	// monitor socket with gio channel
	GSocket *    socket  = g_socket_connection_get_socket(connection);
	GIOChannel * channel = g_io_channel_unix_new(g_socket_get_fd(socket));

	// the data is binary
	g_io_channel_set_encoding(channel, nullptr, nullptr);

	// add to watch
	auto data = new ChannelWatchData{.mice = self, .conn = connection};
	g_io_add_watch(channel, G_IO_IN, (GIOFunc)on_r2_cmd_cb, data);

	// ref manually to avoid disconnect the connection (glib auto unref after the cb)
	g_object_ref(connection);
	self->conns.push_back(connection);

	return true;
}

bool WfdMICE::on_r2_cmd_cb(GIOChannel * channel, GIOCondition condition, gpointer user_data) {
	auto data = (ChannelWatchData *)user_data;
	auto self = data->mice;
	auto conn = data->conn;

	// get connection addr and port
	std::string addr;
	int         port;
	connection_read_info(conn, addr, port);

	gsize     length = 0;
	GError *  error  = nullptr;
	GIOStatus status = g_io_channel_read_chars(channel, (gchar *)self->buffer,
	                                           sizeof(self->buffer), &length, &error);
	if (error) {
		self->logger->error("failed to read r2 cmd: {}", error->message);
		g_error_free(error);
		return G_SOURCE_REMOVE;
	}

	if (status == G_IO_STATUS_EOF) {
		self->logger->info("connection removd: {}:{}", addr, port);

		// remove the connection from vector
		auto pos = std::ranges::find(self->conns, conn);
		if (pos != self->conns.end()) {
			self->conns.erase(pos);
			g_object_unref(conn);
		}

		return G_SOURCE_REMOVE;
	}

	self->logger->trace("read buffer: len: {} {}", length,
	                    spdlog::to_hex(self->buffer, self->buffer + length));

	// TODO: handle incomplete read
	std::byte * ptr = self->buffer;
	while (length > 0) {
		// buffer data to message
		message_from_buffer_in_place(ptr);

		// map the buffer directly to tlv, not complete map, but enough
		auto msg_ptr = (R2_Message *)ptr;

		R2_Message msg = R2_Message{
			.size    = msg_ptr->size,
			.version = msg_ptr->version,
			.cmd     = msg_ptr->cmd,
			.msg     = ptr + 4,
		};

		self->logger->debug("recv r2 msg: {} {} {}", msg.size, msg.version, msg.cmd);

		// handle the msg message
		self->handle_r2_cmd(&msg, conn);

		// avoid dead loop, just in case
		assert(msg.size > 0);

		length -= msg.size;
		ptr    += msg.size;
	}

	return G_SOURCE_CONTINUE;
}

uint WfdMICE::read_tlv_source_ready(std::byte * ptr, uint8_t & type, void *& value) {
	// TODO: endian conversion, side effect: second read will get wrong data

	// get msg length
	std::swap(ptr[1], ptr[2]);
	uint16_t length = *(uint16_t *)(ptr + 1);

	type = (uint8_t)ptr[0];
	switch (type) {
	case 0x00: // FRIENDLY_NAME
		value = new char[length + 1];

		// it's UTF-16, convert endian: bg -> le
		for (int i = 0; i < length; i += 2)
			std::swap(ptr[3 + i], ptr[4 + i]);

		memcpy(value, ptr + 3, length);
		((char *)value)[length] = '\0';
		break;
	case 0x02: // RTSP_PORT
		// assume little endian, convert from big endian
		std::swap(ptr[3], ptr[4]);
		value = new uint16_t{*(uint16_t *)(ptr + 3)};
		break;
	case 0x04: // SOURCE_ID
	default:
		break;
	}

	return length + 3; // the byte length of the full tlv
}

void WfdMICE::on_cmd_source_ready(R2_Message * msg, GSocketConnection * conn) {
	uint        tlv_size = msg->size - 4;
	std::byte * ptr      = msg->msg;

	uint        port = 7236; // rtsp port, default to 7236
	std::string name;        // friendly name

	// get addr and port
	std::string conn_addr;
	int         conn_port;
	connection_read_info(conn, conn_addr, conn_port);

	while (tlv_size > 0) {
		uint8_t  type;
		void *   data = nullptr;
		uint16_t size = read_tlv_source_ready(ptr, type, data);

		if (type == 0x00) {
			name = (char *)data; // TODO: UTF-16 -> string
			delete[] (char *)data;
		} else if (type == 0x02) {
			port = *(uint16_t *)data;
			delete (uint16_t *)data;
		}

		ptr      += size;
		tlv_size -= size;
	}

	logger->info("source ready: {}", name);
	logger->info("launch rtsp client: {}:{}", conn_addr, port);
	launch_rtsp_client(conn_addr, port);
}

bool WfdMICE::handle_r2_cmd(R2_Message * msg, GSocketConnection * conn) {
	switch (msg->cmd) {

	case SOURCE_READY: {
		on_cmd_source_ready(msg, conn);
		break;
	}
	default:
		return false;
	}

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

	logger->info("mice on: {}:{}", addr, port);
	g_socket_service_start(server);

	return true;
}

void WfdMICE::detach() {

	for (auto conn : conns) {
		g_object_unref(conn);
	}
	conns.clear();

	if (wfd_cli) {
		g_object_unref(wfd_cli);
		wfd_cli = nullptr;
	}

	if (server) {
		g_socket_service_stop(server);
		g_socket_listener_close((GSocketListener *)server);
		g_object_unref(server);
		server = nullptr;
	}
}

bool WfdMICE::message_from_buffer_in_place(std::byte * ptr) {
	if constexpr (std::endian::native == std::endian::big) {
		// native big endian,
		return true;

	} else if constexpr (std::endian::native == std::endian::little) {
		// uint16_t size: swap the two bytes
		std::swap(ptr[0], ptr[1]);
		return true;

	} else {
		return false;
	}
}
