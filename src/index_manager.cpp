#include "index_manager.hpp"
#include "storage.hpp"
#include "csv.hpp"
#include <fstream>
#include <filesystem>
#include <stdexcept>
#include <algorithm>
#include <cstdint>
#include <cstdio>

namespace fs = std::filesystem;

// ----------------------------------------------------------------------------
// On-disk format: a *sorted, fixed-width* array of (hash, rowOffset) records.
//
// Each record is exactly RECORD_LEN bytes: 16 hex chars (FNV-1a 64-bit hash
// of the column value) + ',' + 19 zero-padded decimal digits (byte offset of
// that row in the .data file) + '\n'. Fixed width means record i always
// starts at byte i*RECORD_LEN, so a lookup can binary-search the file with
// direct seeks - O(log n) reads of a few dozen bytes each - instead of
// scanning every entry. The actual value is NOT stored in the index; after
// finding candidate offsets by hash, the real row is fetched and its value
// compared to rule out hash collisions before it's returned as a match.
//
// The file is opened in binary mode so the record size holds exactly on
// every platform (text mode on Windows would translate '\n' to '\r\n' and
// silently break the fixed-width arithmetic).
// ----------------------------------------------------------------------------

namespace {

constexpr int HASH_HEX_LEN = 16;
constexpr int OFFSET_LEN = 19; // max int64 has 19 digits; offsets are always >= 0
constexpr int RECORD_LEN = HASH_HEX_LEN + 1 + OFFSET_LEN + 1; // hash + ',' + offset + '\n'

uint64_t fnv1a64(const std::string& s) {
    uint64_t h = 1469598103934665603ULL; // FNV offset basis
    for (unsigned char c : s) {
        h ^= c;
        h *= 1099511628211ULL; // FNV prime
    }
    return h;
}

std::string formatRecord(uint64_t hash, long long offset) {
    char buf[RECORD_LEN + 1];
    std::snprintf(buf, sizeof(buf), "%016llx,%019lld\n",
                   static_cast<unsigned long long>(hash), offset);
    return std::string(buf, RECORD_LEN);
}

struct Record { uint64_t hash; long long offset; };

Record parseRecord(const std::string& buf) {
    Record r;
    r.hash = std::stoull(buf.substr(0, HASH_HEX_LEN), nullptr, 16);
    r.offset = std::stoll(buf.substr(HASH_HEX_LEN + 1, OFFSET_LEN));
    return r;
}

Record readRecordAt(std::ifstream& in, long long recordIndex) {
    in.seekg(static_cast<std::streamoff>(recordIndex) * RECORD_LEN);
    std::string buf(RECORD_LEN, '\0');
    in.read(&buf[0], RECORD_LEN);
    return parseRecord(buf);
}

} // namespace

std::string IndexManager::indexPath(const std::string& table, const std::string& column) {
    return table + "." + column + ".idx";
}

bool IndexManager::exists(const std::string& table, const std::string& column) {
    return fs::exists(indexPath(table, column));
}

std::vector<std::string> IndexManager::indexedColumns(const std::string& table) {
    std::vector<std::string> cols;
    std::string prefix = table + ".";
    std::error_code ec;
    for (auto& entry : fs::directory_iterator(".", ec)) {
        if (!entry.is_regular_file()) continue;
        std::string fname = entry.path().filename().string();
        const std::string suffix = ".idx";
        if (fname.size() <= prefix.size() + suffix.size()) continue;
        if (fname.compare(0, prefix.size(), prefix) != 0) continue;
        if (fname.compare(fname.size() - suffix.size(), suffix.size(), suffix) != 0) continue;
        std::string column = fname.substr(prefix.size(), fname.size() - prefix.size() - suffix.size());
        cols.push_back(column);
    }
    return cols;
}

// Scans the table's data file once (recording each row's byte offset),
// hashes the target column's value per row, sorts by hash, and writes the
// fixed-width sorted record file described above.
static void buildSingleColumnIndex(const Table& t, const std::string& column) {
    int ci = t.indexOfColumn(column);
    if (ci < 0) throw std::runtime_error("Column '" + column + "' does not exist in table '" + t.name + "'");

    std::vector<Record> entries;
    std::ifstream in(Storage::dataPath(t.name));
    if (in) {
        std::string line;
        std::streampos pos;
        while (true) {
            pos = in.tellg();
            if (!std::getline(in, line)) break;
            if (line.empty()) continue;
            std::vector<std::string> fields = csvDecodeLine(line);
            std::string val = (ci < static_cast<int>(fields.size())) ? fields[ci] : "";
            entries.push_back({fnv1a64(val), static_cast<long long>(static_cast<std::streamoff>(pos))});
        }
    }

    std::sort(entries.begin(), entries.end(), [](const Record& a, const Record& b) {
        if (a.hash != b.hash) return a.hash < b.hash;
        return a.offset < b.offset;
    });

    std::ofstream out(IndexManager::indexPath(t.name, column), std::ios::trunc | std::ios::binary);
    if (!out) throw std::runtime_error("Cannot write index file for '" + t.name + "." + column + "'");
    for (auto& e : entries) out << formatRecord(e.hash, e.offset);
}

void IndexManager::createIndex(const Table& t, const std::string& column) {
    buildSingleColumnIndex(t, column);
}

void IndexManager::dropIndex(const std::string& table, const std::string& column, bool errorIfMissing) {
    if (!exists(table, column)) {
        if (errorIfMissing) throw std::runtime_error("No index exists on '" + table + "." + column + "'");
        return;
    }
    std::error_code ec;
    fs::remove(indexPath(table, column), ec);
}

void IndexManager::dropAllIndexesForTable(const std::string& table) {
    for (auto& col : indexedColumns(table)) {
        std::error_code ec;
        fs::remove(indexPath(table, col), ec);
    }
}

void IndexManager::rebuildAll(const Table& t) {
    std::vector<std::string> cols = indexedColumns(t.name);
    for (auto& col : cols) {
        // The column may have just been dropped by ALTER TABLE; skip it
        // rather than fail the whole write.
        if (t.indexOfColumn(col) < 0) continue;
        buildSingleColumnIndex(t, col);
    }
}

std::vector<Row> IndexManager::lookupEquals(const Table& t, const std::string& column, const std::string& value) {
    std::vector<Row> result;
    std::string path = indexPath(t.name, column);
    std::error_code ec;
    auto fileSize = fs::file_size(path, ec);
    if (ec || fileSize == 0) return result;
    if (fileSize % RECORD_LEN != 0)
        throw std::runtime_error("Index file for '" + t.name + "." + column + "' is corrupt (unexpected size)");

    long long numRecords = static_cast<long long>(fileSize / RECORD_LEN);
    std::ifstream in(path, std::ios::binary);
    if (!in) return result;

    uint64_t targetHash = fnv1a64(value);

    // Binary search for any record with this hash.
    long long lo = 0, hi = numRecords - 1, found = -1;
    while (lo <= hi) {
        long long mid = lo + (hi - lo) / 2;
        Record rec = readRecordAt(in, mid);
        if (rec.hash == targetHash) { found = mid; break; }
        if (rec.hash < targetHash) lo = mid + 1;
        else hi = mid - 1;
    }
    if (found < 0) return result; // no record with this hash -> definitely no match

    // Records with equal hash are contiguous in sorted order; sweep both
    // directions from the hit to collect every offset that shares it
    // (covers genuine duplicate values and rare hash collisions alike).
    std::vector<long long> offsets;
    offsets.push_back(readRecordAt(in, found).offset);
    for (long long i = found - 1; i >= 0; --i) {
        Record rec = readRecordAt(in, i);
        if (rec.hash != targetHash) break;
        offsets.push_back(rec.offset);
    }
    for (long long i = found + 1; i < numRecords; ++i) {
        Record rec = readRecordAt(in, i);
        if (rec.hash != targetHash) break;
        offsets.push_back(rec.offset);
    }

    // Fetch each candidate row and verify the real value matches - this is
    // what makes a hash collision harmless rather than a wrong answer.
    int ci = t.indexOfColumn(column);
    for (long long off : offsets) {
        Row r = Storage::loadRowAtOffset(t, off);
        if (ci >= 0 && ci < static_cast<int>(r.values.size()) && r.values[ci] == value)
            result.push_back(std::move(r));
    }
    return result;
}
