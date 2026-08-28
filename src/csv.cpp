#include "csv.hpp"

std::string csvEncodeField(const std::string& raw, ColType type) {
    if (type == ColType::INT || type == ColType::INDEX) return raw; // numbers never need quoting
    std::string out = "\"";
    for (char c : raw) {
        if (c == '"') out += "\"\"";
        else out += c;
    }
    out += "\"";
    return out;
}

std::vector<std::string> csvDecodeLine(const std::string& line) {
    std::vector<std::string> fields;
    size_t i = 0, n = line.size();
    while (i < n) {
        if (line[i] == '"') {
            std::string val;
            ++i;
            while (i < n) {
                if (line[i] == '"') {
                    if (i + 1 < n && line[i + 1] == '"') { val += '"'; i += 2; continue; }
                    ++i;
                    break;
                }
                val += line[i];
                ++i;
            }
            fields.push_back(val);
            if (i < n && line[i] == ',') ++i;
        } else {
            std::string val;
            while (i < n && line[i] != ',') { val += line[i]; ++i; }
            fields.push_back(val);
            if (i < n && line[i] == ',') ++i;
        }
    }
    return fields;
}
