#include "wfd_rtsp.h"

static bool send_message_then_unset(GstRTSPMessage * message, WfdRTSP * rtsp) {
	auto res = rtsp->send_message(message);
	gst_rtsp_message_unset(message);
	return (res == GST_RTSP_OK);
}

bool WfdRTSP::msg_response_M1_options(GstRTSPMessage * message) {
	GstRTSPMessage msg = {}; // required to initialize to 0
	gst_rtsp_message_init_response(&msg, GST_RTSP_STS_OK,
	                               gst_rtsp_status_as_text(GST_RTSP_STS_OK), message);

	gst_rtsp_message_add_header(&msg, GST_RTSP_HDR_PUBLIC, "org.wfa.wfd1.0");
	gst_rtsp_message_add_header(&msg, GST_RTSP_HDR_PUBLIC, "GET_PARAMETER");
	gst_rtsp_message_add_header(&msg, GST_RTSP_HDR_PUBLIC, "SET_PARAMETER");

	return send_message_then_unset(&msg, this);
}

bool WfdRTSP::msg_request_M2_query_support(GstRTSPMessage * message) {
	GstRTSPMessage msg = {};
	gst_rtsp_message_init_request(&msg, GST_RTSP_OPTIONS, "*");
	gst_rtsp_message_add_header(&msg, GST_RTSP_HDR_CSEQ, std::to_string(++cseq).c_str());
	gst_rtsp_message_add_header(&msg, GST_RTSP_HDR_REQUIRE, "org.wfa.wfd1.0");

	return send_message_then_unset(&msg, this);
}

bool WfdRTSP::msg_response_M3_params(GstRTSPMessage * message) {
	GstRTSPMessage msg = {};
	gst_rtsp_message_init_response(&msg, GST_RTSP_STS_OK,
	                               gst_rtsp_status_as_text(GST_RTSP_STS_OK), message);

	auto body_str = msg_M3_gen_body_text();

	gst_rtsp_message_add_header(&msg, GST_RTSP_HDR_CONTENT_TYPE, "text/parameters");
	gst_rtsp_message_set_body(&msg, (guint8 *)body_str.data(), body_str.length());

	return send_message_then_unset(&msg, this);
}

// response M4, M5 with the minimum ok message
bool WfdRTSP::msg_response_ok(GstRTSPMessage * message) {
	GstRTSPMessage msg = {};
	gst_rtsp_message_init_response(&msg, GST_RTSP_STS_OK,
	                               gst_rtsp_status_as_text(GST_RTSP_STS_OK), message);

	return send_message_then_unset(&msg, this);
}

bool WfdRTSP::msg_request_M6_setup(GstRTSPMessage * message) {
	GstRTSPMessage msg = {};
	gst_rtsp_message_init_request(&msg, GST_RTSP_SETUP, msg_info.presentation_url.data());
	gst_rtsp_message_add_header(&msg, GST_RTSP_HDR_CSEQ, std::to_string(++cseq).c_str());

	auto transport = fmt::format("RTP/AVP/UDP;unicast;client_port={}", settings->rtp_port);
	gst_rtsp_message_add_header(&msg, GST_RTSP_HDR_TRANSPORT, transport.data());

	return send_message_then_unset(&msg, this);
}

bool WfdRTSP::msg_request_M7_play(GstRTSPMessage * message) {
	GstRTSPMessage msg = {};
	gst_rtsp_message_init_request(&msg, GST_RTSP_PLAY, msg_info.presentation_url.data());
	gst_rtsp_message_add_header(&msg, GST_RTSP_HDR_CSEQ, std::to_string(++cseq).c_str());
	gst_rtsp_message_add_header(&msg, GST_RTSP_HDR_SESSION, msg_info.session_id.data());

	return send_message_then_unset(&msg, this);
}

bool WfdRTSP::msg_request_M8_teardown(GstRTSPMessage * message) {
	GstRTSPMessage msg = {};
	gst_rtsp_message_init_request(&msg, GST_RTSP_TEARDOWN, msg_info.presentation_url.data());
	gst_rtsp_message_add_header(&msg, GST_RTSP_HDR_CSEQ, std::to_string(++cseq).c_str());
	gst_rtsp_message_add_header(&msg, GST_RTSP_HDR_SESSION, msg_info.session_id.data());

	return send_message_then_unset(&msg, this);
}

std::string WfdRTSP::msg_M6_get_session_id(GstRTSPMessage * message) {
	gchar * hdr = nullptr;
	gst_rtsp_message_get_header(message, GST_RTSP_HDR_SESSION, &hdr, 0);

	auto session_id = std::string(hdr);
	auto size       = session_id.find(";timeout");
	return size < 0 ? session_id : session_id.substr(0, size);
}

std::string WfdRTSP::msg_M3_gen_body_text() {

	WfdAudioCodec * acodec     = nullptr;
	WfdVideoCodec * vcodec     = nullptr;
	WfdResolution * resolution = nullptr;
	gen_codecs_from_settings(acodec, vcodec, resolution);

	g_autofree gchar * vcodec_desc =
		wfd_video_codec_get_descriptor_for_resolution(vcodec, resolution);
	g_autofree gchar * acodec_desc = wfd_audio_get_descriptor(acodec);

	logger->debug("vcodec: {}", vcodec_desc);
	logger->debug("acodec: {}", acodec_desc);

	std::string body_str = fmt::format(
		"wfd_video_formats: {}\r\n"
		"wfd_audio_codecs: {}\r\n"
		"wfd_presentation_URL: {} none\r\n"
		"wfd_client_rtp_ports: RTP/AVP/UDP;unicast {} {} mode=play\r\n"
		"idr-request-capability: 0\r\n"
		"wfd_uibc_setting: enable\r\n",
		vcodec_desc, acodec_desc, msg_info.presentation_url, settings->rtp_port, 0);

	wfd_video_codec_unref(vcodec);
	wfd_audio_codec_unref(acodec);
	wfd_resolution_free(resolution);

	return body_str;
}

void WfdRTSP::gen_codecs_from_settings(WfdAudioCodec *& acodec, WfdVideoCodec *& vcodec,
                                       WfdResolution *& resolution) {
	if (settings->rtsp.vcodec.length() > 0) {
		vcodec = wfd_video_codec_new_from_desc(0x00, settings->rtsp.vcodec.data());
		if (!vcodec)
			logger->warn("invalid vcodec in settings, using default");
	}

	if (!vcodec) {
		vcodec          = wfd_video_codec_new();
		vcodec->profile = WFD_H264_PROFILE_HIGH;
		vcodec->level   = 0x10;
		vcodec->cea_sup = 0x00000301;
	}

	if (settings->rtsp.acodec.length() > 0) {
		acodec = wfd_audio_codec_new_from_desc(settings->rtsp.acodec.data());
		if (!vcodec)
			logger->warn("invalid acodec in settings, using default");
	}

	if (!acodec) {
		acodec        = wfd_audio_codec_new();
		acodec->type  = WFD_AUDIO_AAC;
		acodec->modes = G_GUINT64_CONSTANT(0x00000001);
	}

	resolution               = wfd_resolution_new();
	resolution->width        = 1920;
	resolution->height       = 1080;
	resolution->refresh_rate = 60;
	resolution->interlaced   = FALSE;
}
