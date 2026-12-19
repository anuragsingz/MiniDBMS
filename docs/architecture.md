# MiniDBMS — System Architecture & Internals

## 1. High-Level Architecture Diagram

```mermaid
flowchart TD
    User["CLI User / Test Runner"] --> QP["QueryProcessor (Facade)"]
    QP --> Lex["Lexer / Tokenizer\n(Raw SQL -> Tokens)"]
    Lex --> Par["Parser\n(Tokens -> ParsedStatement AST)"]
    Par --> Exec["QueryExecutor\n(Dispatch + ASCII Table Formatter)"]
    Exec --> DBM["DatabaseManager\n(Hash Map: dbName -> Database)"]
    DBM --> DB["Database\n(Hash Map: tableName -> Table)"]
    DB --> Tbl["Table\n(Schema + Rows Vector + Indexes)"]
    Tbl --> RM["RecordManager\n(Type Validation, Constraints, WHERE)"]
    Tbl --> IM["IndexManager\n(B-Tree PK + Hash UNIQUE Indexes)"]
    DBM --> SE["StorageEngine\n(Atomic Temp-Write Persistence)"]
    SE --> Disk[("data/\ncatalog.meta, db.meta,\n*.schema, *.tbl")]
```

## 2. Query Execution Lifecycle

1. **Input Buffering (`main.cpp`)**: Reads single- or multi-line SQL until `;` (or `EXIT`/`QUIT`/`HELP`).
2. **Lexical Analysis (`Lexer`)**: Scans characters into typed `Token`s (`IDENTIFIER`, `STRING_LITERAL`, `INT_LITERAL`, `FLOAT_LITERAL`, operators, punctuation), handling `--` comments, `''` doubled-quote escaping, and backslash escapes.
3. **Syntax Analysis (`Parser`)**: Recursive-descent parser validates grammar and emits a strongly typed `ParsedStatement` AST node.
4. **Execution & Planning (`QueryExecutor` + `Table`)**:
   - Validates active database, table existence, and column names.
   - `explainSelect()` picks the fastest access path:
     - `B-TREE INDEX SEEK` for `PK = val`
     - `B-TREE RANGE SCAN` for `PK < | <= | > | >= val`
     - `HASH INDEX LOOKUP` for `UNIQUE_COL = val`
     - `FULL TABLE SCAN` otherwise
   - Enforces `NOT NULL`, type compatibility (`INTEGER -> FLOAT` widening allowed), `PRIMARY KEY`, and `UNIQUE` constraints atomically before mutating rows.
5. **Auto-Persistence (`StorageEngine`)**: Any mutating command (`CREATE`/`DROP`, `INSERT`, `UPDATE`, `DELETE`) immediately writes changes via a `.tmp` file then replaces the target file.

## 3. On-Disk Storage Format

```text
data/
├── catalog.meta              # Header: MINIDBMS_CATALOG_V1 (list of DB names)
└── college/
    ├── db.meta               # Header: MINIDBMS_DB_V1 (list of table names)
    ├── students.schema       # Header: MINIDBMS_SCHEMA_V1 (name|TYPE|isPK|isUnique|isNotNull)
    └── students.tbl          # Header: MINIDBMS_DATA_V1 (typed pipe-delimited rows)
```

Value encoding inside `.tbl`:
- `N` → `NULL`
- `I:21` → `INTEGER`
- `F:8.5` → `FLOAT`
- `B:1` / `B:0` → `BOOLEAN`
- `S:A\pB 'Quote'` → `VARCHAR` (escapes `\`, `|`, `\n`, `\r` so delimiters never corrupt rows)

On startup, `DatabaseManager` verifies magic headers (`MINIDBMS_*_V1`), loads schemas and rows, and rebuilds B-Tree and Hash indexes cleanly in memory. Corrupted headers throw `StorageException` safely without crashing.

## 4. Time Complexity Analysis

Let `n` = number of rows in a table, `k` = number of matched rows, `m` = number of tables/databases, `t` = B-Tree minimum degree (`t = 3`).

| Operation | Strategy | Time Complexity |
|---|---|---|
| `CREATE/USE/DROP DATABASE` | `std::unordered_map` lookup | **O(1)** avg *(+ O(d) catalog write)* |
| `CREATE/DROP TABLE` | `std::unordered_map` lookup | **O(1)** avg *(+ O(t_count) meta write)* |
| `INSERT INTO` | Validate + B-Tree/Hash insert + persist | **O(log n)** index + **O(n)** full `.tbl` rewrite |
| `SELECT ... WHERE pk = x` | B-Tree index seek | **O(log n)** |
| `SELECT ... WHERE pk > x` | B-Tree pruned range scan | **O(log n + k)** |
| `SELECT ... WHERE unique = x` | Hash index lookup | **O(1)** avg |
| `SELECT ... WHERE col > x` | Full table scan | **O(n)** |
| `SELECT ... ORDER BY col` | `std::sort` on matched rows | **O(k log k)** |
| `UPDATE ... WHERE` | Index/scan + constraint check + index rebuild + persist | **O(n)** |
| `DELETE ... WHERE` | Index/scan + tombstone + index rebuild + persist | **O(n)** |

## 5. Memory Management & RAII
- `DatabaseManager` owns `std::unique_ptr<Database>`, `Database` owns `std::unique_ptr<Table>`, and `BTreeIndex` owns `std::unique_ptr<Node>` — zero manual `new`/`delete` or memory leaks.
- File streams (`std::ifstream` / `std::ofstream`) close automatically when leaving scope via RAII.

## 6. Current Limitations & Path to Production
MiniDBMS is an educational relational engine, **not** a production DBMS:
- **In-memory working set**: All rows live in `std::vector<Row>` in memory; huge tables exceeding RAM would require a **Buffer Pool Manager + 4KB slotted pages on disk**.
- **Full-file rewrite on mutation**: Every `INSERT`/`UPDATE`/`DELETE` rewrites `<table>.tbl` instead of appending to a **Write-Ahead Log (WAL)** and updating dirty pages.
- **No transactions / concurrency**: No `BEGIN`/`COMMIT`/`ROLLBACK`, MVCC, or row-level locks.
- **Single-table queries**: No `JOIN`, `GROUP BY`, aggregates (`COUNT`/`SUM`/`AVG`), or `CREATE INDEX` on arbitrary non-unique columns yet.
- **Soft deletes accumulate**: Tombstoned rows (`deleted = true`) are skipped on save and purged on restart, though in-session compaction (`VACUUM`) is a natural next step.
