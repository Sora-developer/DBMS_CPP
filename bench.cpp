// ============================================================================
// bench.cpp - standalone benchmark: full table scan vs. indexed equality
// lookup, calling the storage/index layer directly (no REPL/subprocess
// overhead) so the comparison isolates the actual algorithmic cost.
//
// Usage: build a "big" table first (see README "Benchmark" section), then:
//   make bench && ./bench
// ============================================================================

#include "storage.hpp"
#include "index_manager.hpp"
#include <chrono>
#include <iostream>

int main() {
    if (!Storage::tableExists("big")) {
        std::cout << "Table 'big' not found. Create it first, e.g.:\n"
                     "  echo \"CREATE TABLE big (id INDEX, tag STRING)\" | ./minidb\n"
                     "  (then INSERT a large number of rows - see README)\n";
        return 1;
    }

    Table t = Storage::loadSchema("big");
    const std::string target = "user299999"; // adjust to a value that exists in your data
    const int N = 100;

    auto t0 = std::chrono::steady_clock::now();
    int foundFull = 0;
    for (int i = 0; i < N; ++i) {
        std::vector<Row> rows = Storage::loadRows(t);
        for (auto& r : rows) {
            if (r.values.size() > 1 && r.values[1] == target) { ++foundFull; break; }
        }
    }
    auto t1 = std::chrono::steady_clock::now();

    bool hasIndex = IndexManager::exists("big", "tag");
    int foundIdx = 0;
    if (hasIndex) {
        for (int i = 0; i < N; ++i) {
            auto matches = IndexManager::lookupEquals(t, "tag", target);
            if (!matches.empty()) ++foundIdx;
        }
    }
    auto t2 = std::chrono::steady_clock::now();

    double fullMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    std::cout << "Full scan:    " << fullMs << " ms total, " << (fullMs / N) << " ms/query, found=" << foundFull << "/" << N << "\n";

    if (!hasIndex) {
        std::cout << "No index on 'big.tag' - run: echo \"CREATE INDEX ON big (tag)\" | ./minidb\n";
        return 0;
    }
    double idxMs = std::chrono::duration<double, std::milli>(t2 - t1).count();
    std::cout << "Index lookup: " << idxMs << " ms total, " << (idxMs / N) << " ms/query, found=" << foundIdx << "/" << N << "\n";
    std::cout << "Speedup: " << (fullMs / idxMs) << "x\n";
    return 0;
}
