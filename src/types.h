#ifndef INCLUDE_TYPES_H
#define INCLUDE_TYPES_H

#include <string>
#include <string_view>
#include <array>

// get null-terminated c-str from SView
#define m_cs(x) (std::string(x).c_str())

using SView = std::string_view;
using MAC   = std::array<std::byte, 6>;

#endif
