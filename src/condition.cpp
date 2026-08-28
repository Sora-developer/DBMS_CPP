#include "condition.hpp"
#include <stdexcept>

bool valuesMatch(const Table& t, const Row& row, const Condition& cond) {
    if (!cond.present) return true;

    int idx = t.indexOfColumn(cond.column);
    if (idx < 0) throw std::runtime_error("Unknown column in WHERE clause: '" + cond.column + "'");

    const std::string& rowVal = (idx < static_cast<int>(row.values.size())) ? row.values[idx] : "";
    ColType type = t.columns[idx].type;

    if (type == ColType::INT || type == ColType::INDEX) {
        long long a, b;
        try {
            a = std::stoll(rowVal);
            b = std::stoll(cond.value);
        } catch (...) {
            throw std::runtime_error("Cannot compare non-integer value for column '" + cond.column + "'");
        }
        if (cond.op == "=")  return a == b;
        if (cond.op == "!=") return a != b;
        if (cond.op == "<")  return a < b;
        if (cond.op == ">")  return a > b;
        if (cond.op == "<=") return a <= b;
        if (cond.op == ">=") return a >= b;
    } else { // STRING
        const std::string& a = rowVal;
        const std::string& b = cond.value;
        if (cond.op == "=")  return a == b;
        if (cond.op == "!=") return a != b;
        if (cond.op == "<")  return a < b;
        if (cond.op == ">")  return a > b;
        if (cond.op == "<=") return a <= b;
        if (cond.op == ">=") return a >= b;
    }
    throw std::runtime_error("Unknown operator: " + cond.op);
}
