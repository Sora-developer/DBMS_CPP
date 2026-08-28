#pragma once
// ============================================================================
// types.hpp - core data model: column types, Column, Row, Table.
// ============================================================================

#include <string>
#include <vector>

enum class ColType { INT, STRING, INDEX };

std::string colTypeToString(ColType t);
bool colTypeFromString(const std::string& s, ColType& out);

struct Column {
    std::string name;
    ColType type;
};

struct Row {
    std::vector<std::string> values; // raw values, aligned with table's column order
};

struct Table {
    std::string name;
    std::vector<Column> columns;

    int indexOfColumn(const std::string& colName) const {
        for (size_t i = 0; i < columns.size(); ++i) {
            if (columns[i].name == colName) return static_cast<int>(i);
        }
        return -1;
    }

    // Position of the table's INDEX column, or -1 if it has none.
    int indexColumnPos() const {
        for (size_t i = 0; i < columns.size(); ++i)
            if (columns[i].type == ColType::INDEX) return static_cast<int>(i);
        return -1;
    }
};
