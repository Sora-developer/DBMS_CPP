#pragma once
// ============================================================================
// storage.hpp - persistence layer. Each table "foo" is backed by two files:
//   foo.schema  -> one line per column: "name:TYPE"
//   foo.data    -> one line per row, CSV-encoded (see csv.hpp)
// ============================================================================

#include <string>
#include <vector>
#include "types.hpp"

class Storage {
public:
    static std::string schemaPath(const std::string& tableName);
    static std::string dataPath(const std::string& tableName);

    static bool tableExists(const std::string& tableName);

    static void saveSchema(const Table& t);
    static Table loadSchema(const std::string& tableName);
    static void dropTableFiles(const std::string& tableName);

    static std::vector<Row> loadRows(const Table& t);
    static void appendRows(const Table& t, const std::vector<Row>& newRows);
    static void rewriteRows(const Table& t, const std::vector<Row>& rows);

    // Reads exactly one row starting at a known byte offset in the .data
    // file, without scanning any preceding rows. Used by IndexManager to
    // fetch matches directly instead of a full table scan.
    static Row loadRowAtOffset(const Table& t, long long offset);

    static std::string encodeRow(const Table& t, const Row& row);
};
