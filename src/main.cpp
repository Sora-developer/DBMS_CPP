// ============================================================================
// MiniDB - a tiny disk-backed DBMS.
//
// Supports: CREATE TABLE, DROP TABLE, ALTER TABLE ... DROP COLUMN,
//           INSERT (single or multi-row), SELECT, DELETE, WHERE,
//           and an auto-increment, always-unique INDEX column type.
//
// See README.md for the full command reference and storage format.
// Build with `make` (see Makefile). Run with `make run` or `./minidb`.
// ============================================================================

#include "engine.hpp"
#include "utils.hpp"
#include <iostream>
#include <string>

int main() {
    std::cout << "MiniDB - type HELP for commands, EXIT to quit.\n";
    Engine engine;
    std::string line;

    while (true) {
        std::cout << "minidb> ";
        if (!std::getline(std::cin, line)) break;
        std::string trimmed = trim(line);
        if (trimmed.empty()) continue;

        std::string upper = toUpper(trimmed);
        if (upper == "EXIT" || upper == "QUIT") break;

        if (!trimmed.empty() && trimmed.back() == ';') trimmed.pop_back();

        try {
            engine.execute(trimmed);
        } catch (const std::exception& e) {
            std::cout << "Error: " << e.what() << "\n";
        }
    }

    std::cout << "Bye.\n";
    return 0;
}
