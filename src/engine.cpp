#include "engine.hpp"
#include "storage.hpp"
#include "index_manager.hpp"
#include "utils.hpp"
#include <iostream>
#include <fstream>
#include <algorithm>

void Engine::execute(const std::string& line) {
    std::vector<Token> tokens = tokenize(line);
    if (tokens.empty()) return;

    std::string cmd = toUpper(tokens[0].text);
    if (cmd == "CREATE") handleCreate(tokens);
    else if (cmd == "DROP") handleDrop(tokens);
    else if (cmd == "ALTER") handleAlter(tokens);
    else if (cmd == "INSERT") handleInsert(tokens);
    else if (cmd == "SELECT") handleSelect(tokens);
    else if (cmd == "DELETE") handleDelete(tokens);
    else if (cmd == "UPDATE") handleUpdate(tokens);
    else if (cmd == "HELP") printHelp();
    else throw ParseError("Unknown command: " + tokens[0].text);
}

void Engine::expect(const std::vector<Token>& tokens, size_t pos, const std::string& text) {
    if (pos >= tokens.size() || toUpper(tokens[pos].text) != toUpper(text))
        throw ParseError("Expected '" + text + "' at position " + std::to_string(pos));
}

Table Engine::getTable(const std::string& name) {
    if (!Storage::tableExists(name))
        throw ParseError("Table '" + name + "' does not exist. Use CREATE TABLE first.");
    return Storage::loadSchema(name);
}

Condition Engine::parseWhere(const std::vector<Token>& tokens, size_t pos) {
    Condition cond;
    if (pos >= tokens.size()) return cond; // no WHERE
    expect(tokens, pos, "WHERE");
    ++pos;
    if (pos >= tokens.size()) throw ParseError("Expected column name after WHERE");
    cond.column = tokens[pos].text;
    ++pos;
    if (pos >= tokens.size()) throw ParseError("Expected operator after column name in WHERE");
    static const std::vector<std::string> ops = {"=", "!=", "<", ">", "<=", ">="};
    std::string op = tokens[pos].text;
    if (std::find(ops.begin(), ops.end(), op) == ops.end())
        throw ParseError("Invalid WHERE operator: '" + op + "'. Supported: = != < > <= >=");
    cond.op = op;
    ++pos;
    if (pos >= tokens.size()) throw ParseError("Expected value after operator in WHERE");
    cond.value = tokens[pos].text;
    cond.valueQuoted = tokens[pos].quoted;
    cond.present = true;
    ++pos;
    if (pos != tokens.size())
        throw ParseError("Unexpected tokens after WHERE clause (only a single condition is supported)");
    return cond;
}

int Engine::resolveColumnRef(const std::string& token, const std::vector<Column>& cols) {
    for (size_t i = 0; i < cols.size(); ++i)
        if (cols[i].name == token) return static_cast<int>(i);

    std::string suffix = "." + token;
    std::vector<int> matches;
    for (size_t i = 0; i < cols.size(); ++i) {
        const std::string& name = cols[i].name;
        if (name.size() >= suffix.size() &&
            name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0) {
            matches.push_back(static_cast<int>(i));
        }
    }
    if (matches.size() == 1) return matches[0];
    if (matches.empty()) throw ParseError("Unknown column: '" + token + "'");
    throw ParseError("Ambiguous column '" + token + "' - qualify it with a table name (e.g. table." + token + ")");
}

// -- CREATE TABLE | CREATE INDEX ---------------------------------------------

void Engine::handleCreate(const std::vector<Token>& tokens) {
    if (tokens.size() < 2) throw ParseError("Expected TABLE or INDEX after CREATE");
    std::string kind = toUpper(tokens[1].text);
    if (kind == "TABLE") handleCreateTable(tokens);
    else if (kind == "INDEX") handleCreateIndex(tokens);
    else throw ParseError("Expected 'CREATE TABLE' or 'CREATE INDEX'");
}

// CREATE TABLE name ( col TYPE, col TYPE, ... )   TYPE = INT | STRING | INDEX
// (at most one INDEX column)

void Engine::handleCreateTable(const std::vector<Token>& tokens) {
    expect(tokens, 1, "TABLE");
    if (tokens.size() < 3) throw ParseError("Expected table name after CREATE TABLE");
    std::string tableName = tokens[2].text;
    if (Storage::tableExists(tableName))
        throw ParseError("Table '" + tableName + "' already exists");

    expect(tokens, 3, "(");
    Table t;
    t.name = tableName;

    size_t pos = 4;
    while (pos < tokens.size() && tokens[pos].text != ")") {
        if (pos + 1 >= tokens.size()) throw ParseError("Incomplete column definition");
        Column col;
        col.name = tokens[pos].text;
        ColType ct;
        if (!colTypeFromString(tokens[pos + 1].text, ct))
            throw ParseError("Unknown type '" + tokens[pos + 1].text + "' for column '" + col.name + "' (use INT, STRING, or INDEX)");
        col.type = ct;
        t.columns.push_back(col);
        pos += 2;
        if (pos < tokens.size() && tokens[pos].text == ",") ++pos;
        else break;
    }
    if (pos >= tokens.size() || tokens[pos].text != ")")
        throw ParseError("Expected ')' to close column list");
    if (t.columns.empty())
        throw ParseError("Table must have at least one column");

    int indexCount = 0;
    for (auto& c : t.columns) if (c.type == ColType::INDEX) ++indexCount;
    if (indexCount > 1)
        throw ParseError("A table may have at most one INDEX column");

    Storage::saveSchema(t);
    std::ofstream(Storage::dataPath(t.name), std::ios::app).close();

    std::cout << "Table '" << t.name << "' created with " << t.columns.size() << " column(s).\n";
}

// CREATE INDEX ON table ( column )

void Engine::handleCreateIndex(const std::vector<Token>& tokens) {
    expect(tokens, 2, "ON");
    if (tokens.size() < 4) throw ParseError("Expected table name after ON");
    std::string tableName = tokens[3].text;
    Table t = getTable(tableName);

    expect(tokens, 4, "(");
    if (tokens.size() < 6) throw ParseError("Expected column name in CREATE INDEX");
    std::string colName = tokens[5].text;
    expect(tokens, 6, ")");
    if (tokens.size() != 7) throw ParseError("Unexpected tokens after CREATE INDEX statement");

    if (t.indexOfColumn(colName) < 0)
        throw ParseError("Unknown column '" + colName + "' in table '" + t.name + "'");
    if (IndexManager::exists(t.name, colName))
        throw ParseError("An index already exists on '" + t.name + "." + colName + "'. Use DROP INDEX first.");

    IndexManager::createIndex(t, colName);
    std::cout << "Index created on '" << t.name << "." << colName << "'.\n";
}

// -- DROP TABLE | DROP INDEX --------------------------------------------------

void Engine::handleDrop(const std::vector<Token>& tokens) {
    if (tokens.size() < 2) throw ParseError("Expected TABLE or INDEX after DROP");
    std::string kind = toUpper(tokens[1].text);
    if (kind == "TABLE") handleDropTable(tokens);
    else if (kind == "INDEX") handleDropIndex(tokens);
    else throw ParseError("Expected 'DROP TABLE' or 'DROP INDEX'");
}

void Engine::handleDropTable(const std::vector<Token>& tokens) {
    if (tokens.size() < 3) throw ParseError("Expected table name after DROP TABLE");
    std::string tableName = tokens[2].text;
    if (!Storage::tableExists(tableName))
        throw ParseError("Table '" + tableName + "' does not exist");
    Storage::dropTableFiles(tableName);
    IndexManager::dropAllIndexesForTable(tableName);
    std::cout << "Table '" << tableName << "' dropped.\n";
}

// DROP INDEX ON table ( column )

void Engine::handleDropIndex(const std::vector<Token>& tokens) {
    expect(tokens, 2, "ON");
    if (tokens.size() < 4) throw ParseError("Expected table name after ON");
    std::string tableName = tokens[3].text;
    Table t = getTable(tableName); // also validates the table exists

    expect(tokens, 4, "(");
    if (tokens.size() < 6) throw ParseError("Expected column name in DROP INDEX");
    std::string colName = tokens[5].text;
    expect(tokens, 6, ")");
    if (tokens.size() != 7) throw ParseError("Unexpected tokens after DROP INDEX statement");

    IndexManager::dropIndex(t.name, colName, /*errorIfMissing=*/true);
    std::cout << "Index dropped on '" << t.name << "." << colName << "'.\n";
}

// -- ALTER TABLE name DROP COLUMN colname -------------------------------------

void Engine::handleAlter(const std::vector<Token>& tokens) {
    expect(tokens, 1, "TABLE");
    if (tokens.size() < 3) throw ParseError("Expected table name after ALTER TABLE");
    std::string tableName = tokens[2].text;
    Table t = getTable(tableName);

    expect(tokens, 3, "DROP");
    expect(tokens, 4, "COLUMN");
    if (tokens.size() < 6) throw ParseError("Expected column name after DROP COLUMN");
    std::string colName = tokens[5].text;

    int idx = t.indexOfColumn(colName);
    if (idx < 0) throw ParseError("Column '" + colName + "' does not exist in table '" + t.name + "'");
    if (t.columns.size() == 1)
        throw ParseError("Cannot drop the only remaining column of table '" + t.name + "'");

    std::vector<Row> rows = Storage::loadRows(t);
    for (auto& r : rows) {
        if (idx < static_cast<int>(r.values.size()))
            r.values.erase(r.values.begin() + idx);
    }

    t.columns.erase(t.columns.begin() + idx);
    Storage::saveSchema(t);
    Storage::rewriteRows(t, rows);

    // The dropped column's own index (if any) no longer applies; any other
    // indexes on this table must be rebuilt since row offsets just shifted.
    IndexManager::dropIndex(t.name, colName, /*errorIfMissing=*/false);
    IndexManager::rebuildAll(t);

    std::cout << "Column '" << colName << "' dropped from table '" << t.name << "'.\n";
}

// -- INSERT INTO name VALUES (v1, v2, ...), (v1', v2', ...), ... -------------
// Values are NOT supplied for INDEX columns; they are auto-assigned.

void Engine::handleInsert(const std::vector<Token>& tokens) {
    expect(tokens, 1, "INTO");
    if (tokens.size() < 3) throw ParseError("Expected table name after INSERT INTO");
    std::string tableName = tokens[2].text;
    Table t = getTable(tableName);

    expect(tokens, 3, "VALUES");

    int idxPos = t.indexColumnPos();
    size_t expectedValueCount = t.columns.size() - (idxPos >= 0 ? 1 : 0);

    std::vector<std::vector<Token>> valueGroups;
    size_t pos = 4;
    while (pos < tokens.size()) {
        expect(tokens, pos, "(");
        ++pos;
        std::vector<Token> group;
        while (pos < tokens.size() && tokens[pos].text != ")") {
            group.push_back(tokens[pos]);
            ++pos;
            if (pos < tokens.size() && tokens[pos].text == ",") ++pos;
        }
        if (pos >= tokens.size() || tokens[pos].text != ")")
            throw ParseError("Expected ')' to close a VALUES group");
        ++pos;
        valueGroups.push_back(std::move(group));

        if (pos < tokens.size() && tokens[pos].text == ",") { ++pos; continue; }
        break;
    }
    if (pos != tokens.size())
        throw ParseError("Unexpected tokens after VALUES list");
    if (valueGroups.empty())
        throw ParseError("Expected at least one (v1, v2, ...) group after VALUES");

    long long nextIndexVal = 1;
    if (idxPos >= 0) {
        std::vector<Row> existing = Storage::loadRows(t);
        long long maxVal = 0;
        for (auto& r : existing) {
            if (idxPos < static_cast<int>(r.values.size())) {
                try {
                    long long v = std::stoll(r.values[idxPos]);
                    maxVal = std::max(maxVal, v);
                } catch (...) { /* ignore corrupt value */ }
            }
        }
        nextIndexVal = maxVal + 1;
    }

    std::vector<Row> newRows;
    for (auto& group : valueGroups) {
        if (group.size() != expectedValueCount)
            throw ParseError("Column count mismatch: expected " + std::to_string(expectedValueCount) +
                              " value(s) per row (table '" + t.name + "' has " +
                              std::to_string(t.columns.size()) + " column(s)" +
                              (idxPos >= 0 ? ", 1 of which is an auto-assigned INDEX column" : "") +
                              "), got " + std::to_string(group.size()));

        Row row;
        row.values.resize(t.columns.size());
        size_t g = 0;
        for (size_t ci = 0; ci < t.columns.size(); ++ci) {
            if (static_cast<int>(ci) == idxPos) {
                row.values[ci] = std::to_string(nextIndexVal);
                continue;
            }
            const Token& tok = group[g++];
            if (t.columns[ci].type == ColType::INT) {
                if (tok.quoted) throw ParseError("Column '" + t.columns[ci].name + "' expects INT, got a quoted string");
                try {
                    size_t consumed;
                    std::stoll(tok.text, &consumed);
                    if (consumed != tok.text.size()) throw std::invalid_argument("trailing chars");
                } catch (...) {
                    throw ParseError("Column '" + t.columns[ci].name + "' expects INT, got '" + tok.text + "'");
                }
            }
            row.values[ci] = tok.text;
        }
        newRows.push_back(std::move(row));
        if (idxPos >= 0) ++nextIndexVal;
    }

    Storage::appendRows(t, newRows);
    IndexManager::rebuildAll(t);
    std::cout << newRows.size() << " row(s) inserted into '" << t.name << "'.\n";
}

// -- SELECT * | col,col FROM name [JOIN other ON t.col = t2.col] [WHERE ...] -

void Engine::handleSelect(const std::vector<Token>& tokens) {
    size_t pos = 1;
    std::vector<std::string> rawSelectCols;
    bool selectAll = false;

    if (pos < tokens.size() && tokens[pos].text == "*") {
        selectAll = true;
        ++pos;
    } else {
        while (pos < tokens.size() && toUpper(tokens[pos].text) != "FROM") {
            if (tokens[pos].text != ",") rawSelectCols.push_back(tokens[pos].text);
            ++pos;
        }
    }

    expect(tokens, pos, "FROM");
    ++pos;
    if (pos >= tokens.size()) throw ParseError("Expected table name after FROM");
    std::string table1Name = tokens[pos].text;
    ++pos;
    Table t1 = getTable(table1Name);

    bool hasJoin = false;
    Table t2;
    std::string joinLeftRaw, joinRightRaw;
    if (pos < tokens.size() && toUpper(tokens[pos].text) == "JOIN") {
        hasJoin = true;
        ++pos;
        if (pos >= tokens.size()) throw ParseError("Expected table name after JOIN");
        std::string table2Name = tokens[pos].text;
        ++pos;
        t2 = getTable(table2Name);

        expect(tokens, pos, "ON");
        ++pos;
        if (pos >= tokens.size()) throw ParseError("Expected column after ON");
        joinLeftRaw = tokens[pos].text;
        ++pos;
        expect(tokens, pos, "=");
        ++pos;
        if (pos >= tokens.size()) throw ParseError("Expected column after '=' in ON clause");
        joinRightRaw = tokens[pos].text;
        ++pos;
    }

    Table effective;
    std::vector<Row> rows;

    if (!hasJoin) {
        effective = t1;
        rows = Storage::loadRows(t1);
    } else {
        effective.name = t1.name + "_" + t2.name;
        for (auto& c : t1.columns) effective.columns.push_back({t1.name + "." + c.name, c.type});
        for (auto& c : t2.columns) effective.columns.push_back({t2.name + "." + c.name, c.type});

        auto splitQualified = [](const std::string& ref) -> std::pair<std::string, std::string> {
            size_t dot = ref.find('.');
            if (dot == std::string::npos)
                throw ParseError("JOIN ON columns must be qualified, e.g. table.column (got '" + ref + "')");
            return {ref.substr(0, dot), ref.substr(dot + 1)};
        };
        auto [leftTbl, leftCol] = splitQualified(joinLeftRaw);
        auto [rightTbl, rightCol] = splitQualified(joinRightRaw);

        int t1KeyIdx, t2KeyIdx;
        if (leftTbl == t1.name && rightTbl == t2.name) {
            t1KeyIdx = t1.indexOfColumn(leftCol);
            t2KeyIdx = t2.indexOfColumn(rightCol);
        } else if (leftTbl == t2.name && rightTbl == t1.name) {
            t2KeyIdx = t2.indexOfColumn(leftCol);
            t1KeyIdx = t1.indexOfColumn(rightCol);
        } else {
            throw ParseError("ON clause must reference one column from '" + t1.name + "' and one from '" + t2.name + "'");
        }
        if (t1KeyIdx < 0) throw ParseError("Unknown column in ON clause for table '" + t1.name + "'");
        if (t2KeyIdx < 0) throw ParseError("Unknown column in ON clause for table '" + t2.name + "'");

        std::vector<Row> r1 = Storage::loadRows(t1);
        std::vector<Row> r2 = Storage::loadRows(t2);
        ColType keyType = t1.columns[t1KeyIdx].type;

        for (auto& a : r1) {
            std::string av = (t1KeyIdx < static_cast<int>(a.values.size())) ? a.values[t1KeyIdx] : "";
            for (auto& b : r2) {
                std::string bv = (t2KeyIdx < static_cast<int>(b.values.size())) ? b.values[t2KeyIdx] : "";
                bool eq;
                if (keyType == ColType::INT || keyType == ColType::INDEX) {
                    try { eq = (std::stoll(av) == std::stoll(bv)); }
                    catch (...) { eq = (av == bv); }
                } else {
                    eq = (av == bv);
                }
                if (eq) {
                    Row combined;
                    combined.values = a.values;
                    combined.values.insert(combined.values.end(), b.values.begin(), b.values.end());
                    rows.push_back(std::move(combined));
                }
            }
        }
    }

    Condition cond = parseWhere(tokens, pos);
    if (cond.present) {
        int ci = resolveColumnRef(cond.column, effective.columns);
        cond.column = effective.columns[ci].name;
    }

    // Fast path: single-table equality WHERE on an indexed column seeks
    // directly to matching rows instead of scanning the whole table.
    std::vector<Row> matched;
    if (!hasJoin && cond.present && cond.op == "=" && IndexManager::exists(t1.name, cond.column)) {
        matched = IndexManager::lookupEquals(t1, cond.column, cond.value);
    } else {
        for (auto& r : rows) {
            if (valuesMatch(effective, r, cond)) matched.push_back(r);
        }
    }

    std::vector<int> colIndices;
    if (selectAll) {
        for (size_t i = 0; i < effective.columns.size(); ++i) colIndices.push_back(static_cast<int>(i));
    } else {
        for (auto& raw : rawSelectCols) colIndices.push_back(resolveColumnRef(raw, effective.columns));
    }

    printResults(effective, colIndices, matched);
}

// -- DELETE FROM name [WHERE col op value] ------------------------------------

void Engine::handleDelete(const std::vector<Token>& tokens) {
    expect(tokens, 1, "FROM");
    if (tokens.size() < 3) throw ParseError("Expected table name after DELETE FROM");
    std::string tableName = tokens[2].text;
    Table t = getTable(tableName);

    Condition cond = parseWhere(tokens, 3);

    std::vector<Row> rows = Storage::loadRows(t);
    std::vector<Row> kept;
    int deletedCount = 0;
    for (auto& r : rows) {
        if (valuesMatch(t, r, cond)) ++deletedCount;
        else kept.push_back(r);
    }
    Storage::rewriteRows(t, kept);
    IndexManager::rebuildAll(t);
    std::cout << deletedCount << " row(s) deleted from '" << t.name << "'.\n";
}

// -- UPDATE name SET col = val [, col2 = val2 ...] [WHERE col op value] ------

void Engine::handleUpdate(const std::vector<Token>& tokens) {
    if (tokens.size() < 2) throw ParseError("Expected table name after UPDATE");
    std::string tableName = tokens[1].text;
    Table t = getTable(tableName);

    expect(tokens, 2, "SET");

    struct Assignment { int colIdx; Token value; };
    std::vector<Assignment> assignments;

    size_t pos = 3;
    while (true) {
        if (pos >= tokens.size()) throw ParseError("Expected column name in SET clause");
        std::string colName = tokens[pos].text;
        ++pos;
        int ci = t.indexOfColumn(colName);
        if (ci < 0) throw ParseError("Unknown column: '" + colName + "'");
        if (t.columns[ci].type == ColType::INDEX)
            throw ParseError("Cannot manually update auto-generated INDEX column '" + colName + "'");

        expect(tokens, pos, "=");
        ++pos;
        if (pos >= tokens.size()) throw ParseError("Expected value after '=' in SET clause");
        Token valTok = tokens[pos];
        ++pos;

        if (t.columns[ci].type == ColType::INT) {
            if (valTok.quoted) throw ParseError("Column '" + colName + "' expects INT, got a quoted string");
            try {
                size_t consumed;
                std::stoll(valTok.text, &consumed);
                if (consumed != valTok.text.size()) throw std::invalid_argument("trailing chars");
            } catch (...) {
                throw ParseError("Column '" + colName + "' expects INT, got '" + valTok.text + "'");
            }
        }
        assignments.push_back({ci, valTok});

        if (pos < tokens.size() && tokens[pos].text == ",") { ++pos; continue; }
        break;
    }

    Condition cond = parseWhere(tokens, pos);

    std::vector<Row> rows = Storage::loadRows(t);
    int updatedCount = 0;
    for (auto& r : rows) {
        if (valuesMatch(t, r, cond)) {
            for (auto& a : assignments) {
                if (a.colIdx < static_cast<int>(r.values.size()))
                    r.values[a.colIdx] = a.value.text;
            }
            ++updatedCount;
        }
    }
    Storage::rewriteRows(t, rows);
    IndexManager::rebuildAll(t);
    std::cout << updatedCount << " row(s) updated in '" << t.name << "'.\n";
}

// -- output formatting ---------------------------------------------------

void Engine::printResults(const Table& t, const std::vector<int>& colIndices, const std::vector<Row>& rows) {
    std::vector<std::string> headers;
    for (int idx : colIndices) headers.push_back(t.columns[idx].name);

    std::vector<size_t> widths(headers.size());
    for (size_t i = 0; i < headers.size(); ++i) widths[i] = headers[i].size();
    for (auto& r : rows) {
        for (size_t i = 0; i < colIndices.size(); ++i) {
            int idx = colIndices[i];
            std::string val = (idx < static_cast<int>(r.values.size())) ? r.values[idx] : "";
            widths[i] = std::max(widths[i], val.size());
        }
    }

    auto printLine = [&]() {
        for (size_t w : widths) std::cout << "+" << std::string(w + 2, '-');
        std::cout << "+\n";
    };
    auto printRow = [&](const std::vector<std::string>& fields) {
        for (size_t i = 0; i < fields.size(); ++i) {
            std::cout << "| " << fields[i] << std::string(widths[i] - fields[i].size() + 1, ' ');
        }
        std::cout << "|\n";
    };

    printLine();
    printRow(headers);
    printLine();
    for (auto& r : rows) {
        std::vector<std::string> fields;
        for (int idx : colIndices) fields.push_back((idx < static_cast<int>(r.values.size())) ? r.values[idx] : "");
        printRow(fields);
    }
    printLine();
    std::cout << "(" << rows.size() << " row" << (rows.size() == 1 ? "" : "s") << ")\n";
}

void Engine::printHelp() {
    std::cout <<
        "Commands:\n"
        "  CREATE TABLE name (col1 TYPE, col2 TYPE, ...)      TYPE = INT | STRING | INDEX\n"
        "  DROP TABLE name\n"
        "  ALTER TABLE name DROP COLUMN colname\n"
        "  CREATE INDEX ON table (column)\n"
        "  DROP INDEX ON table (column)\n"
        "  INSERT INTO name VALUES (v1, v2, ...), (v1', v2', ...), ...\n"
        "      (omit values for any INDEX column - it is auto-assigned & unique)\n"
        "  SELECT * | col1,col2 FROM name [JOIN other ON t.col = other.col] [WHERE col OP value]\n"
        "  UPDATE name SET col1 = val1 [, col2 = val2 ...] [WHERE col OP value]\n"
        "  DELETE FROM name [WHERE col OP value]\n"
        "  OP = = != < > <= >=\n"
        "  HELP    EXIT / QUIT\n";
}
