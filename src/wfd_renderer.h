#ifndef INCLUDE_WFD_RENDERER_H
#define INCLUDE_WFD_RENDERER_H

#include <vector>

#include <gio/gio.h>
#include <gst/gst.h>

#include "config.h"
#include "log.h"

class WfdRTSP;

class Renderer {
  private:
	WfdRTSP *     rtsp     = nullptr;
	GstElement *  gst_elem = nullptr;
	GSubprocess * subp     = nullptr;

	std::shared_ptr<spdlog::logger> logger;

	bool stop_ing = false;

  public:
	Renderer(WfdRTSP * rtsp);
	~Renderer();

	bool launch();
	bool stop();

	bool run_pipeline(SView pipeline);
	bool run_cmd(SView cmd);
};

#endif
