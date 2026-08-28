#pragma once
// ============================================================================
// index_manager.hpp - persisted, on-disk equality indexes.
//
// For an indexed column, "<table>.<column>.idx" stores one line per row:
//   <csv-encoded value>,<byte offset of that row in <table>.data>
//
// This lets an equality lookup (WHERE col = value) seek directly to the
// matching row(s) in the data file instead of scanning every row - the
// whole table is never loaded into memory just to answer the query.
//
// Trade-off: indexes are fully rebuilt after every INSERT/DELETE/UPDATE on
// the table (rebuildAll), since those operations already rewrite or append
// to the data file and row offsets can shift. This keeps maintenance simple
// and always-correct, at the cost of paying rebuild time on writes in
// exchange for offset-seek speed on equality reads.
// ============================================================================

#include <string>
#include <vector>
#include "types.hpp"

class IndexManager {
public:
    static std::string indexPath(const std::string& table, const std::string& column);
    static bool exists(const std::string& table, const std::string& column);

    // Columns of `table` that currently have an index, discovered by
    // scanning the working directory for "<table>.<col>.idx" files.
    static std::vector<std::string> indexedColumns(const std::string& table);

    // Builds (or rebuilds) the index file for one column by scanning the
    // table's .data file once and recording each row's byte offset.
    static void createIndex(const Table& t, const std::string& column);

    // Removes the index file. `errorIfMissing` controls whether a missing
    // index is an error (explicit DROP INDEX) or a silent no-op (internal
    // cleanup, e.g. when a column or table is dropped).
    static void dropIndex(const std::string& table, const std::string& column, bool errorIfMissing);

    // Removes every index file belonging to a table (used by DROP TABLE).
    static void dropAllIndexesForTable(const std::string& table);

    // Rebuilds every existing index for a table. Call after any write
    // (INSERT/DELETE/UPDATE/ALTER) that changes the table's row layout.
    // Cheap no-op if the table has no indexes.
    static void rebuildAll(const Table& t);

    // Returns the rows whose value in `column` equals `value`, fetched via
    // direct offset seeks. Caller must check exists() first.
    static std::vector<Row> lookupEquals(const Table& t, const std::string& column, const std::string& value);
};
