#include "wfd/wfd-params.h"

#include "wfd_rtsp.h"

bool WfdRTSP::msg_response_M1_options(GstRTSPMessage * message) {
	GstRTSPMessage msg = {}; // required to initialize to 0
	gst_rtsp_message_init_response(&msg, GST_RTSP_STS_OK,
	                               gst_rtsp_status_as_text(GST_RTSP_STS_OK), message);

	gst_rtsp_message_add_header(&msg, GST_RTSP_HDR_PUBLIC, "org.wfa.wfd1.0");
	gst_rtsp_message_add_header(&msg, GST_RTSP_HDR_PUBLIC, "GET_PARAMETER");
	gst_rtsp_message_add_header(&msg, GST_RTSP_HDR_PUBLIC, "SET_PARAMETER");

	auto res = send_message(&msg);
	gst_rtsp_message_unset(&msg);
	return res;
}

bool WfdRTSP::msg_request_M2_query_support(GstRTSPMessage * message) {
	GstRTSPMessage msg = {};
	gst_rtsp_message_init_request(&msg, GST_RTSP_OPTIONS, "*");
	gst_rtsp_message_add_header(&msg, GST_RTSP_HDR_REQUIRE, "org.wfa.wfd1.0");

	auto res = send_message(&msg);
	gst_rtsp_message_unset(&msg);
	return res;
}

bool WfdRTSP::msg_response_M3_params(GstRTSPMessage * message) {
	// TODO: set params
	GstRTSPMessage msg = {};
	gst_rtsp_message_init_response(&msg, GST_RTSP_STS_OK,
	                               gst_rtsp_status_as_text(GST_RTSP_STS_OK), message);

	// TODO: M3 params generation
	// auto body_str = msg_M3_gen_params_body_fixed();
	auto body_str = msg_M3_gen_params_body();

	gst_rtsp_message_add_header(&msg, GST_RTSP_HDR_CONTENT_TYPE, "text/parameters");
	gst_rtsp_message_set_body(&msg, (guint8 *)body_str.data(), body_str.length());

	auto res = send_message(&msg);
	gst_rtsp_message_unset(&msg);
	return res;
}

// response M4, M5 with the minimum ok message
bool WfdRTSP::msg_response_ok(GstRTSPMessage * message) {
	GstRTSPMessage msg = {};
	gst_rtsp_message_init_response(&msg, GST_RTSP_STS_OK,
	                               gst_rtsp_status_as_text(GST_RTSP_STS_OK), message);

	auto res = send_message(&msg);
	gst_rtsp_message_unset(&msg);
	return res;
}

bool WfdRTSP::msg_request_M6_setup(GstRTSPMessage * message) {
	GstRTSPMessage msg = {};
	gst_rtsp_message_init_request(&msg, GST_RTSP_SETUP, msg_info.presentation_url.data());

	auto transport = fmt::format("RTP/AVP/UDP;unicast;client_port={}", settings->rtp_port);
	gst_rtsp_message_add_header(&msg, GST_RTSP_HDR_TRANSPORT, transport.data());

	auto res = send_message(&msg);
	gst_rtsp_message_unset(&msg);
	return res;
}

bool WfdRTSP::msg_request_M7_play(GstRTSPMessage * message) {
	GstRTSPMessage msg = {};
	gst_rtsp_message_init_request(&msg, GST_RTSP_PLAY, msg_info.presentation_url.data());
	gst_rtsp_message_add_header(&msg, GST_RTSP_HDR_SESSION, msg_info.session_id.data());

	auto res = send_message(&msg);
	gst_rtsp_message_unset(&msg);
	return res;
}

bool WfdRTSP::msg_request_M8_teardown(GstRTSPMessage * message) {
	GstRTSPMessage msg = {};
	gst_rtsp_message_init_request(&msg, GST_RTSP_TEARDOWN, msg_info.presentation_url.data());
	gst_rtsp_message_add_header(&msg, GST_RTSP_HDR_SESSION, msg_info.session_id.data());

	auto res = send_message(&msg);
	gst_rtsp_message_unset(&msg);
	return res;
}

std::string WfdRTSP::msg_M4_get_presentation_url(GstRTSPMessage * message) {
	// TODO: parse M4 message to get the presentation_url
	gchar * hdr = nullptr;

	return std::string(hdr);
}

std::string WfdRTSP::msg_M6_get_session_id(GstRTSPMessage * message) {
	gchar * hdr = nullptr;
	gst_rtsp_message_get_header(message, GST_RTSP_HDR_SESSION, &hdr, 0);

	auto session_id = std::string(hdr);
	auto size       = session_id.find(";timeout");
	return size < 0 ? session_id : session_id.substr(0, size);
}

std::string WfdRTSP::msg_M3_gen_params_body_fixed() {
	// FIXME: str cat
	logger->debug("vcodec: {}", settings->rtsp.vcodec);
	logger->debug("acodec: {}", settings->rtsp.acodec);

	return fmt::format("wfd_video_formats: {}\r\n"
	                   "wfd_audio_codecs: {}\r\n"
	                   "wfd_presentation_URL: {} none\r\n"
	                   "wfd_client_rtp_ports: RTP/AVP/UDP;unicast {} {} mode=play\r\n",
	                   settings->rtsp.vcodec.data(), settings->rtsp.acodec.data(),
	                   msg_info.presentation_url.data(), settings->rtp_port, 0);
}

std::string WfdRTSP::msg_M3_gen_params_body() {
	auto params = msg_M3_gen_params();

	g_autofree gchar * resolution_descr = wfd_video_codec_get_descriptor_for_resolution(
		params->selected_codec, params->selected_resolution);
	g_autofree gchar * audio_descr = wfd_audio_get_descriptor(params->selected_audio_codec);

	std::string body_str =
		fmt::format("wfd_video_formats: {}\r\n"
	                "wfd_audio_codecs: {}\r\n"
	                "wfd_presentation_URL: {} none\r\n"
	                "wfd_client_rtp_ports: RTP/AVP/UDP;unicast {} {} mode=play\r\n",
	                resolution_descr, audio_descr, msg_info.presentation_url.data(),
	                settings->rtp_port, 0);

	wfd_params_free(params);

	return body_str;
}

WfdParams * WfdRTSP::msg_M3_gen_params() {
	auto params = wfd_params_new();

	// select_codec_and_resolution
	auto            profile = WFD_H264_PROFILE_BASE;
	WfdVideoCodec * codec   = nullptr;

	for (uint i = 0; i < params->video_codecs->len; i++) {
		auto item = (WfdVideoCodec *)g_ptr_array_index(params->video_codecs, i);

		/* Use the first codec we can find. */
		if (!codec)
			codec = item;

		if (codec->profile != item->profile && item->profile == profile)
			codec = item;

		if (codec->profile == item->profile && item->level > codec->level)
			codec = item;
	}

	if (codec)
		params->selected_codec = wfd_video_codec_ref(codec);
	else
		logger->warn("No codec/resolution could be found, falling back to defaults!");

	/* We currently only support AAC with two channels  */
	for (uint i = 0; i < params->audio_codecs->len; i++) {
		auto codec = (WfdAudioCodec *)g_ptr_array_index(params->audio_codecs, i);

		/* Accept AAC with 48KHz and 2 channels; this is currently hardcoded in the media
		 * factory */
		if (codec->type == WFD_AUDIO_AAC && codec->modes & 0x1) {
			params->selected_audio_codec        = wfd_audio_codec_new();
			params->selected_audio_codec->type  = WFD_AUDIO_AAC;
			params->selected_audio_codec->modes = G_GUINT64_CONSTANT(0x00000001);
		}
	}

	/* Create a standard full HD resolution if everything fails. */
	logger->warn("No resolution found, falling back to standard FullHD resolution");

	params->selected_resolution               = wfd_resolution_new();
	params->selected_resolution->width        = 1920;
	params->selected_resolution->height       = 1080;
	params->selected_resolution->refresh_rate = 30;
	params->selected_resolution->interlaced   = FALSE;

	logger->debug("selected resolution {}x{}@{}", params->selected_resolution->width,
	              params->selected_resolution->height,
	              params->selected_resolution->refresh_rate);

	return params;
}
