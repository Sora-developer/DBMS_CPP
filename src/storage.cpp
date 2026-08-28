#include "storage.hpp"
#include "csv.hpp"
#include "utils.hpp"
#include <fstream>
#include <sstream>
#include <filesystem>
#include <stdexcept>

namespace fs = std::filesystem;

std::string Storage::schemaPath(const std::string& tableName) { return tableName + ".schema"; }
std::string Storage::dataPath(const std::string& tableName) { return tableName + ".data"; }

bool Storage::tableExists(const std::string& tableName) {
    return fs::exists(schemaPath(tableName));
}

void Storage::saveSchema(const Table& t) {
    std::ofstream out(schemaPath(t.name), std::ios::trunc);
    if (!out) throw std::runtime_error("Cannot write schema file for table '" + t.name + "'");
    for (const auto& col : t.columns) {
        out << col.name << ":" << colTypeToString(col.type) << "\n";
    }
}

Table Storage::loadSchema(const std::string& tableName) {
    std::ifstream in(schemaPath(tableName));
    if (!in) throw std::runtime_error("Table '" + tableName + "' does not exist");
    Table t;
    t.name = tableName;
    std::string line;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty()) continue;
        size_t pos = line.find(':');
        if (pos == std::string::npos) continue;
        Column col;
        col.name = line.substr(0, pos);
        ColType ct;
        if (!colTypeFromString(line.substr(pos + 1), ct))
            throw std::runtime_error("Corrupt schema file for table '" + tableName + "'");
        col.type = ct;
        t.columns.push_back(col);
    }
    return t;
}

void Storage::dropTableFiles(const std::string& tableName) {
    std::error_code ec;
    fs::remove(schemaPath(tableName), ec);
    fs::remove(dataPath(tableName), ec);
}

std::vector<Row> Storage::loadRows(const Table& t) {
    std::vector<Row> rows;
    std::ifstream in(dataPath(t.name));
    if (!in) return rows; // no data yet
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        Row r;
        r.values = csvDecodeLine(line);
        rows.push_back(std::move(r));
    }
    return rows;
}

Row Storage::loadRowAtOffset(const Table& t, long long offset) {
    std::ifstream in(dataPath(t.name));
    if (!in) throw std::runtime_error("Cannot open data file for table '" + t.name + "'");
    in.seekg(static_cast<std::streamoff>(offset));
    std::string line;
    if (!std::getline(in, line))
        throw std::runtime_error("Index points to a missing row for table '" + t.name + "' (index out of date?)");
    Row r;
    r.values = csvDecodeLine(line);
    return r;
}

std::string Storage::encodeRow(const Table& t, const Row& row) {
    std::ostringstream oss;
    for (size_t i = 0; i < row.values.size(); ++i) {
        if (i > 0) oss << ",";
        ColType type = (i < t.columns.size()) ? t.columns[i].type : ColType::STRING;
        oss << csvEncodeField(row.values[i], type);
    }
    return oss.str();
}

void Storage::appendRows(const Table& t, const std::vector<Row>& newRows) {
    std::ofstream out(dataPath(t.name), std::ios::app);
    if (!out) throw std::runtime_error("Cannot write to data file for table '" + t.name + "'");
    for (const auto& row : newRows) out << encodeRow(t, row) << "\n";
}

void Storage::rewriteRows(const Table& t, const std::vector<Row>& rows) {
    std::ofstream out(dataPath(t.name), std::ios::trunc);
    if (!out) throw std::runtime_error("Cannot write to data file for table '" + t.name + "'");
    for (const auto& r : rows) out << encodeRow(t, r) << "\n";
}
