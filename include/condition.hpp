#pragma once
// ============================================================================
// condition.hpp - a single WHERE condition: <column> <op> <value>
// ============================================================================

#include <string>
#include "types.hpp"

struct Condition {
    std::string column;
    std::string op; // =, !=, <, >, <=, >=
    std::string value;
    bool valueQuoted = false;
    bool present = false; // false => no WHERE clause, match everything
};

// Evaluates whether `row` satisfies `cond` under table `t`'s schema.
// Numeric comparison is used for INT/INDEX columns, lexicographic for STRING.
bool valuesMatch(const Table& t, const Row& row, const Condition& cond);
