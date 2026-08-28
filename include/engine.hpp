#pragma once
// ============================================================================
// engine.hpp - parses and executes one command line against table storage.
// ============================================================================

#include <string>
#include <vector>
#include "token.hpp"
#include "types.hpp"
#include "condition.hpp"

class Engine {
public:
    // Parses and runs a single command. Throws ParseError / std::runtime_error
    // on invalid input; the caller (REPL) is expected to catch and report.
    void execute(const std::string& line);

private:
    static void expect(const std::vector<Token>& tokens, size_t pos, const std::string& text);
    Table getTable(const std::string& name);
    Condition parseWhere(const std::vector<Token>& tokens, size_t pos);

    // Resolves a raw column token ("col" or "table.col") against a column
    // list. Exact name match first (covers both plain and already-qualified
    // names); otherwise falls back to matching an unqualified token against
    // the part of a qualified name after the last '.', erroring if that's
    // ambiguous. Returns the matching index or throws ParseError.
    static int resolveColumnRef(const std::string& token, const std::vector<Column>& cols);

    void handleCreate(const std::vector<Token>& tokens);       // dispatches TABLE / INDEX
    void handleCreateTable(const std::vector<Token>& tokens);
    void handleCreateIndex(const std::vector<Token>& tokens);

    void handleDrop(const std::vector<Token>& tokens);         // dispatches TABLE / INDEX
    void handleDropTable(const std::vector<Token>& tokens);
    void handleDropIndex(const std::vector<Token>& tokens);

    void handleAlter(const std::vector<Token>& tokens);
    void handleInsert(const std::vector<Token>& tokens);
    void handleSelect(const std::vector<Token>& tokens);       // supports optional JOIN
    void handleDelete(const std::vector<Token>& tokens);
    void handleUpdate(const std::vector<Token>& tokens);

    static void printResults(const Table& t, const std::vector<int>& colIndices, const std::vector<Row>& rows);
    static void printHelp();
};
