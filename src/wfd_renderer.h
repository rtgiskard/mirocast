#ifndef INCLUDE_WFD_RENDERER_H
#define INCLUDE_WFD_RENDERER_H

#include <vector>

#include <gst/gst.h>

#include "config.h"
#include "log.h"

class WfdRTSP;

class Renderer {
  private:
	WfdRTSP *    rtsp     = nullptr;
	GstElement * gst_elem = nullptr;
	GstBus *     gst_bus  = nullptr;

	std::shared_ptr<spdlog::logger> logger;

  public:
	Renderer(WfdRTSP * rtsp);
	~Renderer();

	bool launch();
	bool stop();

	bool run_pipeline(SView pipeline);
	bool run_cmd(SView cmd);
};

#endif
