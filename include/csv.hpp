#pragma once
// ============================================================================
// csv.hpp - encode/decode a single row of the .data file format.
//   STRING values are wrapped in double quotes, with internal double quotes
//   escaped as "". INT/INDEX values are written raw (never need quoting).
// ============================================================================

#include <string>
#include <vector>
#include "types.hpp"

std::string csvEncodeField(const std::string& raw, ColType type);
std::vector<std::string> csvDecodeLine(const std::string& line);
