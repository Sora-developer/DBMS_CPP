# MiniDB

A tiny, dependency-free DBMS written in standard C++17. Modular source, disk-backed CSV storage, on-disk indexes for fast equality lookups, and an interactive SQL-like REPL. Built to run on Windows, Linux, and macOS with no external libraries.

```
minidb> CREATE TABLE users (id INDEX, name STRING, age INT)
Table 'users' created with 3 column(s).
minidb> INSERT INTO users VALUES ('Alice', 30), ('Bob', 25)
2 row(s) inserted into 'users'.
minidb> UPDATE users SET age = 31 WHERE name = 'Alice'
1 row(s) updated in 'users'.
minidb> SELECT * FROM users WHERE age >= 30
+----+-------+-----+
| id | name  | age |
+----+-------+-----+
| 1  | Alice | 31  |
+----+-------+-----+
(1 row)
```

## Features

- **CREATE TABLE** — define a table with custom columns and types
- **DROP TABLE** — delete a table and its data
- **ALTER TABLE ... DROP COLUMN** — remove a column from an existing table
- **INSERT** — single-row or multi-row inserts in one statement
- **SELECT** — full table (`*`) or specific columns, with optional `JOIN` and `WHERE`
- **JOIN** — inner equi-join between two tables
- **UPDATE** — modify matching rows' column values
- **DELETE** — remove rows, with optional `WHERE`
- **WHERE** — one condition per statement, operators: `= != < > <= >=`
- **INDEX columns** — auto-incrementing, always-unique ID column; auto-assigned on insert
- **CREATE / DROP INDEX** — persisted on-disk index that accelerates equality `WHERE` lookups (see [Indexes](#indexes))
- **Persistent storage** — every table is saved to disk as plain CSV-like files, so data survives restarts

## Project Layout

The codebase is split into focused modules under `include/` (headers) and `src/` (implementations):

```
.
├── Makefile
├── bench.cpp             # standalone index-vs-scan benchmark (optional, `make bench`)
├── include/
│   ├── types.hpp         # ColType, Column, Row, Table
│   ├── utils.hpp         # trim(), toUpper()
│   ├── token.hpp         # Token, ParseError, tokenize()
│   ├── csv.hpp           # CSV field encode/decode
│   ├── storage.hpp       # schema/data file persistence
│   ├── condition.hpp     # WHERE condition + evaluation
│   ├── index_manager.hpp # on-disk index build/lookup/maintenance
│   └── engine.hpp        # command parser/executor
└── src/
    ├── types.cpp
    ├── utils.cpp
    ├── token.cpp
    ├── csv.cpp
    ├── storage.cpp
    ├── condition.cpp
    ├── index_manager.cpp
    ├── engine.cpp
    └── main.cpp           # REPL entry point
```

## Getting Started

### Requirements

- Any C++17 compiler (g++ / MinGW-w64 / MSVC).
- GNU Make. On Windows this is `mingw32-make`, bundled with most MinGW-w64 distributions (e.g. via MSYS2: `pacman -S mingw-w64-x86_64-make`, or the standalone MinGW installer). No other dependencies.

### Build

From the project root:

```
make            # Linux / macOS
mingw32-make    # Windows (MinGW-w64)
```

This compiles each `src/*.cpp` into `build/*.o` and links them into a `minidb` (or `minidb.exe` on Windows) binary in the project root. The Makefile auto-detects the OS and picks the right executable extension and cleanup commands.

### Run

```
make run            # builds (if needed) then launches the REPL
```

or run the built binary directly:

```
./minidb.exe      # Windows
./minidb          # Linux / macOS
```

You'll land in an interactive prompt:

```
MiniDB - type HELP for commands, EXIT to quit.
minidb>
```

Type `HELP` at any time for a command summary, and `EXIT` or `QUIT` to leave.

### Clean

```
make clean      # removes build/, the compiled binary, and the bench binary
```

## Command Reference

### CREATE TABLE

```sql
CREATE TABLE name (col1 TYPE, col2 TYPE, ...)
```

Types: `INT`, `STRING`, `INDEX`

- A table may have at most one `INDEX` column.
- `INDEX` columns are auto-assigned and always unique — don't supply a value for them in `INSERT`.

```sql
CREATE TABLE users (id INDEX, name STRING, age INT)
```

### DROP TABLE

```sql
DROP TABLE name
```

Deletes the table's schema, data, and any indexes on it.

### ALTER TABLE ... DROP COLUMN

```sql
ALTER TABLE name DROP COLUMN colname
```

Removes a column from the schema and strips its value from every existing row. A table's last remaining column cannot be dropped. Any index on the dropped column is removed; indexes on other columns are rebuilt automatically.

### INSERT

```sql
INSERT INTO name VALUES (v1, v2, ...)
INSERT INTO name VALUES (v1, v2, ...), (v1', v2', ...), ...
```

- Multiple rows can be inserted in a single statement.
- Omit values for any `INDEX` column — it's filled in automatically.
- String values must be quoted (`'like this'` or `"like this"`); integers are unquoted.

```sql
INSERT INTO users VALUES ('Alice', 30), ('Bob', 25), ('Charlie', 35)
```

### SELECT

```sql
SELECT * FROM name [WHERE col OP value]
SELECT col1, col2 FROM name [WHERE col OP value]
SELECT col1, col2 FROM t1 JOIN t2 ON t1.col = t2.col [WHERE col OP value]
```

```sql
SELECT * FROM users
SELECT name, age FROM users WHERE age >= 30
SELECT users.name, orders.item FROM users JOIN orders ON users.id = orders.user_id
```

Notes:
- `JOIN` supports exactly one inner equi-join between two tables. The `ON` clause must be qualified (`table.column = table.column`); no table aliases.
- In a joined query, output columns are qualified as `table.column`. If a column name is unambiguous across both tables you can still refer to it unqualified in the selected-column list or `WHERE`; ambiguous names require qualification.

### UPDATE

```sql
UPDATE name SET col1 = val1 [, col2 = val2 ...] [WHERE col OP value]
```

- Without `WHERE`, every row is updated.
- `INDEX` columns can't be set manually (they're system-managed).

```sql
UPDATE users SET age = 31 WHERE name = 'Alice'
UPDATE users SET age = 0, name = 'Unknown' WHERE age > 100
```

### DELETE

```sql
DELETE FROM name [WHERE col OP value]
```

```sql
DELETE FROM users WHERE name = 'Bob'
```

### WHERE

```sql
WHERE column OP value
```

- Supported operators: `= != < > <= >=`
- One condition per statement (no `AND`/`OR` combinators)
- Numeric comparison for `INT`/`INDEX` columns, lexicographic for `STRING` columns

### CREATE / DROP INDEX

```sql
CREATE INDEX ON name (column)
DROP INDEX ON name (column)
```

Builds (or removes) a persisted index on one column, used automatically by `SELECT ... WHERE column = value`. See [Indexes](#indexes) below for how it works and what it speeds up.

```sql
CREATE INDEX ON users (name)
SELECT * FROM users WHERE name = 'Alice'   -- uses the index automatically
DROP INDEX ON users (name)
```

## Indexes

An index is a separate file, `<table>.<column>.idx`, holding one fixed-width binary record per row: a 64-bit hash (FNV-1a) of that row's value in the indexed column, plus the row's byte offset in `<table>.data` — sorted by hash. Because every record is the same size, a lookup can binary-search the file with direct seeks (`O(log n)`) instead of scanning it. Matching offsets are used to jump straight to the candidate rows in the data file; each candidate's actual value is then compared to rule out the rare hash collision before it's returned, so results are exact regardless of collisions.

**When it's used:** automatically, whenever a single-table `SELECT ... WHERE column = value` targets an indexed column with `=`. Other operators (`!= < > <= >=`), non-indexed columns, and `JOIN` queries fall back to a full scan.

**Maintenance:** indexes are rebuilt automatically after `INSERT`, `DELETE`, `UPDATE`, and `ALTER TABLE ... DROP COLUMN` on that table — you never need to refresh one manually. This trades write-time cost (a full rebuild per write) for read-time speed (seeks instead of scans), which fits a read-heavy workload; write-heavy workloads pay more per write for each index they maintain.

### Benchmark

`bench.cpp` (built via `make bench`) compares a full table scan against an indexed lookup directly through the storage/index layer, bypassing REPL and process-startup overhead so the comparison reflects the actual algorithm. Example, on a 300,000-row table:

```
$ echo "CREATE TABLE big (id INDEX, tag STRING)" | ./minidb
$ python -c "print('INSERT INTO big VALUES ' + ','.join('(' + chr(39) + 'user' + str(i) + chr(39) + ')' for i in range(1,300001)))" | .\minidb.exe
$ echo "CREATE INDEX ON big (tag)" | ./minidb
$ make bench
Full scan:    11008.9 ms total, 110.089 ms/query, found=100/100
Index lookup: 10.3087 ms total, 0.103087 ms/query, found=100/100
Speedup: 1067.92x
```

Run through the REPL itself (rather than the direct API in `bench.cpp`), the *relative* speedup is far smaller for small-to-medium tables, since fixed per-command costs (process startup, tokenizing, formatting output) dominate at that scale; the algorithmic advantage becomes visible as the table grows and as more queries amortize that fixed cost.

## Storage Format

Each table `foo` is stored as up to three files in the working directory:

| File               | Contents                                                                 |
|--------------------|---------------------------------------------------------------------------|
| `foo.schema`       | One line per column: `name:TYPE`                                        |
| `foo.data`         | One line per row, comma-separated. `STRING` values are double-quoted (internal quotes escaped as `""`); `INT`/`INDEX` values are written raw. |
| `foo.<column>.idx` | One per indexed column (only if `CREATE INDEX` was run). Binary, fixed-width sorted `(hash, offset)` records — see [Indexes](#indexes). |

Example `users.schema`:
```
id:INDEX
name:STRING
age:INT
```

Example `users.data`:
```
1,"Alice",30
2,"Bob",25
```

The `.schema` and `.data` files are plain text and can be inspected or version-controlled directly. The `.idx` files are binary and are derived data — safe to delete (they're rebuilt by `CREATE INDEX`), not meant to be edited or diffed.

## Limitations

- Single condition per `WHERE` clause — no `AND` / `OR`
- `JOIN` supports exactly two tables, one equi-join `ON` condition, and requires the `ON` clause to be qualified (no table aliases)
- Indexes accelerate single-table equality lookups only — not `JOIN` keys, not `DELETE`/`UPDATE` matching (those already need a full pass to rewrite the file)
- `INDEX` auto-increment is computed as `max(existing values) + 1` on each insert — not a persisted counter, so IDs are unique among current rows but not guaranteed to never be reused after heavy deletes followed by table recreation
- Table names are used directly as file names, so they must be valid filenames
