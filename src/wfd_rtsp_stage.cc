#include <regex>

#include "wfd_rtsp.h"

inline constexpr SView WFD_TAG = "org.wfa.wfd1.0";

static bool send_message_then_unset(GstRTSPMessage * message, WfdRTSP * rtsp) {
	auto res = rtsp->send_message(message);
	gst_rtsp_message_unset(message);
	return (res == GST_RTSP_OK);
}

bool WfdRTSP::msg_verify_M1_req(GstRTSPMessage * message) {
	if (message->type == GST_RTSP_MESSAGE_REQUEST &&
	    message->type_data.request.method == GST_RTSP_OPTIONS) {

		char * value = nullptr;
		gst_rtsp_message_get_header(message, GST_RTSP_HDR_REQUIRE, &value, 0);
		return (value == WFD_TAG);
	}

	return false;
}

bool WfdRTSP::msg_verify_M2_resp(GstRTSPMessage * message) {
	if (message->type == GST_RTSP_MESSAGE_RESPONSE &&
	    message->type_data.response.code == GST_RTSP_STS_OK) {

		char * value = nullptr;
		gst_rtsp_message_get_header(message, GST_RTSP_HDR_PUBLIC, &value, 0);
		return (value == WFD_TAG);
	}

	return false;
}

bool WfdRTSP::msg_verify_M3_req(GstRTSPMessage * message) {
	if (message->type == GST_RTSP_MESSAGE_REQUEST &&
	    message->type_data.request.method == GST_RTSP_GET_PARAMETER) {

		if (std::string(message->type_data.request.uri).starts_with("rtsp://"))
			return true;
	}

	return false;
}

bool WfdRTSP::msg_verify_M4_req(GstRTSPMessage * message) {
	if (message->type == GST_RTSP_MESSAGE_REQUEST &&
	    message->type_data.request.method == GST_RTSP_SET_PARAMETER) {

		if (std::string(message->type_data.request.uri).starts_with("rtsp://"))
			return true;

		// TODO: get caps list from M4 request
	}

	return false;
}

bool WfdRTSP::msg_verify_M5_req(GstRTSPMessage * message) {
	if (message->type == GST_RTSP_MESSAGE_REQUEST &&
	    message->type_data.request.method == GST_RTSP_SET_PARAMETER) {

		if (std::string(message->type_data.request.uri).starts_with("rtsp://"))
			return true;

		auto v = get_line_suffix_in_body_from_message(message, "wfd_trigger_method: ");
		return (v == "SETUP");
	}

	return false;
}

bool WfdRTSP::msg_verify_M6_resp(GstRTSPMessage * message) {
	// NOTE: not only verify, but also update msg_info

	if (message->type == GST_RTSP_MESSAGE_RESPONSE &&
	    message->type_data.response.code == GST_RTSP_STS_OK) {

		msg_info.session_id = msg_M6_get_session_id(message);
		if (msg_info.session_id.size() == 0)
			return false;

		return msg_M6_get_ports(message, msg_info.s_rtp, msg_info.s_rtcp);
	}

	return false;
}

bool WfdRTSP::msg_response_M1_options(GstRTSPMessage * message) {
	// response M1
	GstRTSPMessage msg = {}; // required to initialize to 0
	gst_rtsp_message_init_response(&msg, GST_RTSP_STS_OK,
	                               gst_rtsp_status_as_text(GST_RTSP_STS_OK), message);

	// NOTE: android(lineageos 13) break with this as multiple HDR_PUBLIC,
	// even though it do response M2 with multiple HDR_PUBLIC
	auto hdr_public = "org.wfa.wfd1.0, GET_PARAMETER, SET_PARAMETER";
	gst_rtsp_message_add_header(&msg, GST_RTSP_HDR_PUBLIC, hdr_public);

	return send_message_then_unset(&msg, this);
}

bool WfdRTSP::msg_request_M2_query_support(GstRTSPMessage * message) {
	GstRTSPMessage msg = {};
	gst_rtsp_message_init_request(&msg, GST_RTSP_OPTIONS, "*");
	gst_rtsp_message_add_header(&msg, GST_RTSP_HDR_CSEQ, std::to_string(++cseq).c_str());
	gst_rtsp_message_add_header(&msg, GST_RTSP_HDR_REQUIRE, WFD_TAG.data());

	return send_message_then_unset(&msg, this);
}

bool WfdRTSP::msg_response_M3_params(GstRTSPMessage * message) {
	GstRTSPMessage msg = {};
	gst_rtsp_message_init_response(&msg, GST_RTSP_STS_OK,
	                               gst_rtsp_status_as_text(GST_RTSP_STS_OK), message);

	auto body_str = msg_M3_gen_body_text();

	gst_rtsp_message_add_header(&msg, GST_RTSP_HDR_CONTENT_TYPE, "text/parameters");
	gst_rtsp_message_set_body(&msg, (guint8 *)body_str.c_str(), body_str.length());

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
	gst_rtsp_message_init_request(&msg, GST_RTSP_SETUP, msg_info.presentation_url.c_str());
	gst_rtsp_message_add_header(&msg, GST_RTSP_HDR_CSEQ, std::to_string(++cseq).c_str());

	auto transport =
		fmt::format("RTP/AVP/UDP;unicast;client_port={}", settings->rtsp.rtp_port);

	// TODO: rtcp port default to rtp + 1, if not, provide in M6
	if (settings->rtsp.rtcp_port > 0 &&
	    settings->rtsp.rtcp_port != settings->rtsp.rtp_port + 1)
		transport += fmt::format("-{}", settings->rtsp.rtcp_port);

	gst_rtsp_message_add_header(&msg, GST_RTSP_HDR_TRANSPORT, transport.c_str());

	return send_message_then_unset(&msg, this);
}

bool WfdRTSP::msg_request_M7_play(GstRTSPMessage * message) {
	GstRTSPMessage msg = {};
	gst_rtsp_message_init_request(&msg, GST_RTSP_PLAY, msg_info.presentation_url.c_str());
	gst_rtsp_message_add_header(&msg, GST_RTSP_HDR_CSEQ, std::to_string(++cseq).c_str());
	gst_rtsp_message_add_header(&msg, GST_RTSP_HDR_SESSION, msg_info.session_id.c_str());

	return send_message_then_unset(&msg, this);
}

bool WfdRTSP::msg_request_M8_teardown(GstRTSPMessage * message) {
	GstRTSPMessage msg = {};
	gst_rtsp_message_init_request(&msg, GST_RTSP_TEARDOWN, msg_info.presentation_url.c_str());
	gst_rtsp_message_add_header(&msg, GST_RTSP_HDR_CSEQ, std::to_string(++cseq).c_str());
	gst_rtsp_message_add_header(&msg, GST_RTSP_HDR_SESSION, msg_info.session_id.c_str());

	return send_message_then_unset(&msg, this);
}

bool WfdRTSP::msg_request_M13_idr_refresh(GstRTSPMessage * message) {
	GstRTSPMessage msg = {};
	gst_rtsp_message_init_request(&msg, GST_RTSP_SET_PARAMETER,
	                              msg_info.presentation_url.c_str());
	gst_rtsp_message_add_header(&msg, GST_RTSP_HDR_CSEQ, std::to_string(++cseq).c_str());
	gst_rtsp_message_add_header(&msg, GST_RTSP_HDR_SESSION, msg_info.session_id.c_str());
	gst_rtsp_message_add_header(&msg, GST_RTSP_HDR_CONTENT_TYPE, "text/parameters");

	auto body_str = fmt::format("wfd_idr_request\r\n");
	gst_rtsp_message_set_body(&msg, (guint8 *)body_str.c_str(), body_str.length());

	return send_message_then_unset(&msg, this);
}

std::string WfdRTSP::msg_M6_get_session_id(GstRTSPMessage * message) {
	gchar * hdr = nullptr;
	gst_rtsp_message_get_header(message, GST_RTSP_HDR_SESSION, &hdr, 0);

	auto session_id = std::string(hdr);
	auto pos        = session_id.find(";timeout");
	return pos < 0 ? session_id : session_id.substr(0, pos);
}

bool WfdRTSP::msg_M6_get_ports(GstRTSPMessage * message, int & rtp, int & rtcp) {
	char * value;
	gst_rtsp_message_get_header(message, GST_RTSP_HDR_TRANSPORT, &value, 0);

	// e.g.: 'RTP/AVP/UDP;unicast;client_port=7236;server_port=19022'
	std::string text(value);
	std::regex  re_ports("server_port=(\\d+)(?:-(\\d+))?");
	std::smatch match;

	if (std::regex_search(text, match, re_ports)) {
		if (match.size() == 3) {
			rtp = std::stoi(match[1]);

			if (std::string(match[2]).size() > 0)
				rtcp = std::stoi(match[2]);
			else
				rtcp = rtp + 1;
		} else
			return false;
	}

	return (rtp > 0);
}

std::string WfdRTSP::msg_M3_gen_body_text() {

	// TODO: M3 response respective
	// . allow random rtp_port for multiple source
	// . uibc not supported at the time
	// . rtcp support not implemented (M6)

	std::string vcodec_desc = gen_vcodec_desc_from_settings();
	std::string acodec_desc = gen_acodec_desc_from_settings();

	logger->debug("vcodec: {}", vcodec_desc);
	logger->debug("acodec: {}", acodec_desc);

	auto rtsp = &(settings->rtsp);

	auto _basic =
		fmt::format("wfd_video_formats: {}\r\n"
	                "wfd_audio_codecs: {}\r\n"
	                "wfd_presentation_url: {} none\r\n"
	                "wfd_client_rtp_ports: RTP/AVP/UDP;unicast {} 0 mode=play\r\n",
	                vcodec_desc, acodec_desc, msg_info.presentation_url, rtsp->rtp_port);

	auto _capability =
		fmt::format("wfd_uibc_setting: {}\r\n"
	                "wfd_uibc_capability: {}\r\n"
	                "microsoft-rtcp-capability: {}\r\n"
	                "wfd_idr_request_capability: {}\r\n",
	                rtsp->uibc_caps.size() ? "enable" : "disable",     // uibc settings
	                rtsp->uibc_caps.size() ? rtsp->uibc_caps : "none", // uibc capability
	                rtsp->rtcp_port >= 0 ? "supported" : "none",       // RTCP (MS-WFDPE)
	                rtsp->idr_intv > 0 ? 1 : 0);

	auto _extra = fmt::format("wfd_connector_type: 07\r\n"
	                          "wfd-coupled-sink: none\r\n"
	                          "wfd-display-edid: none\r\n"
	                          "wfd-content-protection: none\r\n"
	                          "wfd-standby-resume-capability: none\r\n");

	return fmt::format("{}{}{}", _basic, _capability, _extra);
}

void WfdRTSP::idr_refresh_on_streaming(bool enable) {
	if (idr_refersh_id) {
		g_source_remove(idr_refersh_id);
		idr_refersh_id = 0;
	}

	if (!enable || !settings->rtsp.idr_intv)
		return;

	idr_refersh_id = g_timeout_add(
		settings->rtsp.idr_intv,
		[](void * data) {
			auto rtsp = (WfdRTSP *)data;
			rtsp->msg_request_M13_idr_refresh(nullptr);

			// TODO: G_SOURCE_CONTINUE does not work for this
			return 1;
		},
		this);
}
