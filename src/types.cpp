#include "types.hpp"
#include <algorithm>
#include <cctype>

std::string colTypeToString(ColType t) {
    switch (t) {
        case ColType::INT:    return "INT";
        case ColType::STRING: return "STRING";
        case ColType::INDEX:  return "INDEX";
    }
    return "STRING";
}

bool colTypeFromString(const std::string& s, ColType& out) {
    std::string u = s;
    std::transform(u.begin(), u.end(), u.begin(), ::toupper);
    if (u == "INT" || u == "INTEGER") { out = ColType::INT; return true; }
    if (u == "STRING" || u == "TEXT" || u == "VARCHAR") { out = ColType::STRING; return true; }
    if (u == "INDEX") { out = ColType::INDEX; return true; }
    return false;
}
