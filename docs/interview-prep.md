# MiniDBMS — SDE Interview Preparation Guide

## 2-Minute Project Pitch
> "I built **MiniDBMS**, a lightweight relational database engine in C++ from scratch to understand how systems like SQLite and PostgreSQL work under the hood. Instead of calling an existing library, I implemented the full pipeline across 10 modular classes: a **Lexer** that tokenizes raw SQL, a recursive-descent **Parser** that produces an AST, a **QueryExecutor** with an `EXPLAIN` planner, a **RecordManager** enforcing `PRIMARY KEY`, `UNIQUE`, `NOT NULL`, and type validation, an **IndexManager** combining a textbook **B-Tree** for primary-key point/range lookups with **Hash Indexes** for O(1) unique constraints, and a file-backed **StorageEngine** with versioned headers, delimiter escaping, and temp-file writes so all data and indexes survive restarts. I also wrote a standalone C++ test suite covering B-Tree splits, constraints, persistence across simulated restarts, and corrupted-file recovery."

---

## Core Concepts Used
- **C++ / OOP**: Encapsulation, RAII (`std::unique_ptr`, file streams), inheritance-based exception hierarchy (`MiniDBException`), const-correctness, STL containers (`unordered_map`, `vector`), lambdas (`std::sort`).
- **DSA**: B-Tree (order/min-degree `t = 3`, node splitting, pruned range scan), Hash Table (`unordered_map`), recursive-descent parsing, AST representation, dynamic array tombstoning.
- **DBMS Internals**: Query compilation pipeline (Lex → Parse → Plan → Execute), catalog metadata, schema-on-write validation, index seek vs range scan vs full table scan, persistence & recovery headers.

---

## 30 Technical Interview Questions & Answers

1. **What is the lifecycle of a SQL query in MiniDBMS?**
   Input buffer → `Lexer::tokenize()` → `Parser::parse()` (AST) → `QueryExecutor::execute()` → `Table` planner (`explainSelect`) → `RecordManager`/`IndexManager` → `StorageEngine` persistence → ASCII formatter.
2. **Why separate Lexer and Parser?**
   Single Responsibility Principle: the Lexer handles character-level rules (quotes, comments, numbers), while the Parser focuses purely on grammar rules and AST construction.
3. **What parsing technique did you use?**
   Hand-written **recursive-descent (LL(1)) parser** — readable, zero external parser-generator dependencies, and produces clear error messages with the unexpected token.
4. **Why use a B-Tree instead of a Hash Map for PRIMARY KEY?**
   Hash maps only answer equality (`=`) queries in O(1). A B-Tree keeps keys sorted, supporting both `=` in O(log n) and range queries (`>`, `>=`, `<`, `<=`) in O(log n + k).
5. **What is the minimum degree `t` in your B-Tree?**
   `t = 3`, so each non-root node stores between `2` and `5` keys (`t-1` to `2t-1`) and internal nodes have `3` to `6` children.
6. **How does B-Tree insertion handle a full node?**
   Proactive (single-pass) splitting: whenever descending into a child with `2t-1` keys, `splitChild()` promotes the median key to the parent and creates a right sibling before inserting.
7. **Why do you use Hash Indexes on `UNIQUE` columns?**
   Uniqueness checks during `INSERT`/`UPDATE` only need exact equality lookups — `std::unordered_map` gives O(1) average lookup.
8. **How do you compare `INTEGER` and `FLOAT` values safely?**
   In `Value::compare()`, numeric values widen to `double` and compare with an epsilon (`1e-9`) tolerance to avoid floating-point rounding bugs.
9. **What happens if a user omits a column in `INSERT`?**
   `RecordManager::buildRowValues()` fills omitted columns with `NULL`, then rejects the row with `ConstraintException` if any omitted column is `NOT NULL` or `PRIMARY KEY`.
10. **How do you prevent a failing `UPDATE` from leaving partial corruption?**
    All target rows are validated into a `proposed` vector and checked for intra-batch and cross-row `PK`/`UNIQUE` conflicts *before* mutating `rows_`.
11. **What is a tombstone in `DELETE`?**
    Setting `row.deleted = true` instead of immediately shifting elements out of `std::vector<Row>` avoids O(n) memory shifts and preserves row IDs for existing indexes until compaction/rebuild.
12. **How does data survive restarts?**
    Every DDL/DML change calls `StorageEngine::save*()`, writing versioned `.meta`, `.schema`, and `.tbl` files. On startup, `DatabaseManager::loadAllFromDisk()` reloads all rows and rebuilds B-Tree and Hash indexes.
13. **Why not write raw C++ structs to disk using `fwrite`?**
    `std::string` contains heap pointers, not inline chars, and raw binary structs break across padding/alignment/endianness differences.
14. **How do you prevent delimiter injection inside `VARCHAR` fields?**
    `escapeField()` escapes `\`, `|`, `\n`, and `\r` (e.g., `|` → `\p`) before writing and `unescapeField()` restores them on load.
15. **Why write to a `.tmp` file then rename?**
    Minimizes the risk of truncating or corrupting the existing data file if a crash or disk error occurs mid-write.
16. **How do you detect corrupted storage files?**
    Each file starts with a magic header (`MINIDBMS_CATALOG_V1`, `MINIDBMS_DB_V1`, `MINIDBMS_SCHEMA_V1`, `MINIDBMS_DATA_V1`) plus strict field-count and value-tag checks; mismatches throw `StorageException`.
17. **What smart pointers did you use and why?**
    `std::unique_ptr` for exclusive ownership of `Database`, `Table`, `ParsedStatement`, and B-Tree `Node` trees — guaranteeing automatic deterministic cleanup with zero leaks (RAII).
18. **Why is `std::unique_ptr` better than raw `new`/`delete` here?**
    Exception safety! If parsing or insertion throws halfway through, stack unwinding automatically frees allocated nodes.
19. **What is the time complexity of `SELECT * FROM t WHERE id = 5`?**
    O(log n) using the B-Tree PRIMARY KEY index seek.
20. **What is the time complexity of `SELECT * FROM t WHERE age > 20`?**
    O(n) full table scan because `age` is not indexed.
21. **What is the time complexity of `INSERT` currently, and what's the bottleneck?**
    Memory insert is O(log n), **but** persisting rewrites the entire `.tbl` file, making durable `INSERT` O(n). A WAL or page-based engine reduces this to O(1) append.
22. **How does `ORDER BY` work?**
    Copies matched rows and runs `std::sort` with a lambda comparator (O(k log k)), then truncates to `LIMIT` if specified.
23. **How do `AND` / `OR` predicates evaluate?**
    Left-to-right boolean chaining in `RecordManager::matchesWhere()`; indexes are used when all predicates are joined by `AND`.
24. **How do you handle `NULL` comparisons?**
    `NULL = NULL` is true, `NULL != non-NULL` is true, and ordered comparisons (`<`, `>`, `<=`, `>=`) involving `NULL` evaluate to false.
25. **Why is `columnLookup_` an `unordered_map` of lowercase names?**
    Provides O(1) case-insensitive column name resolution instead of scanning `columns_` linearly on every query.
26. **What is `EXPLAIN` useful for?**
    Shows the query planner's chosen execution strategy (`B-TREE INDEX SEEK`, `B-TREE RANGE SCAN`, `HASH INDEX LOOKUP`, or `FULL TABLE SCAN`).
27. **How does your project handle invalid SQL without crashing?**
    `QueryProcessor::executeSQL()` catches `MiniDBException` subclasses and returns a clean `ExecutionResult(false, "Error: [Category] ...")`.
28. **How would you add `CREATE INDEX` on non-unique columns?**
    Store a `std::map<Value, std::vector<size_t>>` or non-unique B+Tree leaf bucket mapping each key to a list of row IDs.
29. **How would you add ACID transactions?**
    Implement a Write-Ahead Log (WAL) recording undo/redo records with LSNs, transaction IDs (`BEGIN`/`COMMIT`/`ROLLBACK`), and two-phase locking or MVCC snapshots.
30. **What makes this project different from a B+Tree in PostgreSQL/MySQL InnoDB?**
    Production engines use **B+Trees** stored on fixed **4KB–16KB disk pages** with a **Buffer Pool Manager**, keeping all row pointers in doubly linked leaf pages for ultra-fast sequential range scans, plus MVCC, WAL, and crash recovery.

---

## 15 Cross-Questioning Follow-Ups (Be Ready!)
1. *"Your `BTreeIndex::erase` rebuilds the tree in O(n) — why didn't you implement in-place B-Tree deletion with borrow/merge?"* (Be honest: prioritized guaranteed invariant correctness and readability; in-place underflow borrow/merge is the clear next optimization.)
2. *"Why rewrite the whole `.tbl` file on every `INSERT` instead of appending?"* (Handles updates/deletes uniformly; WAL + append-only log compaction would make inserts O(1).)
3. *"What happens if two users run MiniDBMS on the same `data/` folder simultaneously?"* (No file locking/concurrency control yet — last writer wins; would need POSIX `flock` or a client-server daemon with mutexes/2PL.)
4. *"How would you handle a table that is 50 GB on a 8 GB RAM machine?"* (Paged storage + LRU Buffer Pool Manager loading only hot pages into memory.)
5. *"In `WHERE age > 20 OR id = 1`, why didn't you use the PK index?"* (Because `OR` requires rows matching the non-indexed side too — unless doing an index union with a secondary index on `age`.)
6. *"What is the operator precedence of `AND` vs `OR` in standard SQL vs your implementation?"* (Standard SQL binds `AND` tighter than `OR`; ours evaluates left-to-right — good enhancement to add in the parser.)
7. *"Does your `rename` guarantee atomic durability against power loss?"* (Needs `fsync()` on the temp file and parent directory on POSIX; Windows `MoveFileEx` with `MOVEFILE_REPLACE_EXISTING` avoids the brief `remove -> rename` gap.)
8. *"Why does `Value` hold all fields (int/float/string/bool) instead of a `union`?"* (Portability and simplicity with `std::string` under C++14; C++17 `std::variant` reduces memory per cell.)
9. *"How does your B-Tree avoid skewed height like an unbalanced BST?"* (Every leaf sits at the exact same depth because height only grows at the root during splits.)
10. *"If `PK` is updated, could stale pointers remain in `HashIndex`?"* (No — `indexManager_.rebuild(rows_)` clears and re-indexes all live rows immediately after commit.)
11. *"Can `UNIQUE` columns hold multiple `NULL` values?"* (Yes — matching SQL standard, `HashIndex::insert()` ignores `NULL`.)
12. *"How would you implement `INNER JOIN`?"* (Nested-loop join O(n·m) baseline, hash join O(n + m) for equi-joins, or sort-merge join when both sides are indexed/sorted.)
13. *"What happens if a string contains `'`, `\`, `|`, or newlines?"* (Lexer handles `''` and `\n`/`\t`; StorageEngine escapes `\`, `|`, `\n`, `\r`.)
14. *"Why store `data/catalog.meta` instead of scanning directories?"* (Works identically across Windows/Linux/macOS with standard C++ streams and tracks corrupted catalogs explicitly.)
15. *"How did you verify persistence actually works across restarts?"* (In `tests/test_minidbms.cpp`, Session 1 destroys `DatabaseManager` completely at scope exit, and Session 2 instantiates a brand-new `DatabaseManager` from disk and verifies rows, updates, deletes, escaped strings, and rebuilt B-Tree PK constraints.)
