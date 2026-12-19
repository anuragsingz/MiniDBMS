# MiniDBMS — Lightweight Relational Database Management System in C++

A functional, modular **Mini Database Management System (DBMS)** written from scratch in C++ featuring a SQL-like **Lexer → Parser → QueryExecutor**, **B-Tree & Hash indexing**, **schema constraints**, **atomic-style file persistence**, an interactive **CLI REPL**, an **`EXPLAIN` query planner**, and a **standalone automated test suite**.

---

## Features

- **Database Management:** `CREATE DATABASE`, `USE`, `SHOW DATABASES`, `DROP DATABASE`
- **Table Management:** `CREATE TABLE`, `DROP TABLE`, `SHOW TABLES`, `DESCRIBE TABLE`, `SHOW INDEXES`
- **Data Types:** `INTEGER`, `FLOAT`, `VARCHAR`, `BOOLEAN`, `NULL`
- **CRUD & Querying:** `INSERT INTO` (positional or column list), `SELECT` (projection, `WHERE` with `= != <> < <= > >= AND OR`, `ORDER BY ASC/DESC`, `LIMIT`), `UPDATE`, `DELETE`
- **Query Planner:** `EXPLAIN SELECT ...;` reports `B-TREE INDEX SEEK`, `B-TREE RANGE SCAN`, `HASH INDEX LOOKUP`, or `FULL TABLE SCAN`
- **Indexing:** Textbook **B-Tree (`t = 3`)** for `PRIMARY KEY` point & range queries + **Hash Index** (`std::unordered_map`) for O(1) `UNIQUE` lookups
- **Constraints:** `PRIMARY KEY`, `UNIQUE`, `NOT NULL`, type validation (with safe `INTEGER -> FLOAT` widening)
- **Persistence:** Versioned, delimiter-escaped `.meta` / `.schema` / `.tbl` storage with `.tmp`-then-replace writes and corruption detection

---

## Architecture

```mermaid
flowchart LR
    CLI["CLI REPL"] --> QP["QueryProcessor"]
    QP --> Lex["Lexer"] --> Par["Parser"] --> Exec["QueryExecutor"]
    Exec --> DBM["DatabaseManager"] --> Tbl["Table"]
    Tbl --> RM["RecordManager"]
    Tbl --> IM["IndexManager\n(B-Tree + Hash)"]
    DBM --> SE["StorageEngine"] --> Disk[("data/")]
```

Full documentation:
- [System Architecture, Storage Format & Complexity](docs/architecture.md)
- [SQL Command Reference](docs/sql-commands.md)
- [Design Decisions](docs/design-decisions.md)
- [SDE Interview Prep (30 Q&As + 15 Cross-Questions + 2-Min Pitch)](docs/interview-prep.md)

---

## Build & Run

### Option 1: CMake (Recommended — Linux / macOS / Windows)
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/minidbms
```

### Option 2: Direct `g++` (Works on MinGW GCC 6.3+ too)
```bash
g++ -std=c++14 -Wall -Wextra -Wpedantic -Iinclude src/*.cpp -o minidbms
./minidbms
```

*(Note: Core sources are written to compile cleanly with both `-std=c++14` on older MinGW toolchains and `-std=c++17` via CMake.)*

---

## Demo Session

```text
====================================
       MINI DATABASE SYSTEM
====================================

MiniDBMS> CREATE DATABASE college;
Database created successfully.

MiniDBMS> USE college;
Database selected successfully.

MiniDBMS(college)> CREATE TABLE students (
      ->     id INTEGER PRIMARY KEY,
      ->     name VARCHAR NOT NULL,
      ->     age INTEGER,
      ->     cgpa FLOAT
      -> );
Table created successfully.

MiniDBMS(college)> INSERT INTO students VALUES (1, 'Anurag', 21, 8.5);
1 row inserted.

MiniDBMS(college)> SELECT * FROM students;
+----+--------+-----+------+
| ID | NAME   | AGE | CGPA |
+----+--------+-----+------+
| 1  | Anurag | 21  | 8.5  |
+----+--------+-----+------+
1 row returned.

MiniDBMS(college)> EXPLAIN SELECT * FROM students WHERE id = 1;
+----------+-------------------+------------------------------------------------+
| TABLE    | STRATEGY          | DETAIL                                         |
+----------+-------------------+------------------------------------------------+
| students | B-TREE INDEX SEEK | Using PRIMARY KEY B-Tree index on 'id'.        |
+----------+-------------------+------------------------------------------------+
```

---

## Project Structure

```text
MiniDBMS/
├── include/               # Headers (Types, ErrorHandler, Lexer, Parser, IndexManager, ...)
├── src/                   # Implementations + main.cpp CLI REPL
├── data/                  # Persistent DB catalog, schemas, and .tbl files
├── tests/                 # Automated C++ test runner (persistence + B-Tree + errors)
├── docs/                  # Architecture, SQL docs, design decisions, interview prep
├── .github/workflows/     # GitHub Actions CMake CI
├── CMakeLists.txt
├── LICENSE                # MIT License
└── README.md
```

---

## License

MIT License — see [LICENSE](LICENSE).
