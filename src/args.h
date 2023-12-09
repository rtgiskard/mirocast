#ifndef INCLUDE_ARGS_H
#define INCLUDE_ARGS_H

#include <argparse/argparse.hpp>

#include "config.h"

Config get_config_with_args(int argc, char ** argv);

#endif
