# Key Design Decisions

1. **Tagged `Value` struct instead of `std::variant` / `std::optional`**
   - Compiles cleanly on older MinGW GCC 6.3 (`-std=c++14`) **and** modern C++17/20 compilers via CMake without external dependencies.
   - Encapsulates NULL semantics and cross-numeric (`INTEGER` ↔ `FLOAT`) comparisons cleanly in one place (`Types.cpp`).

2. **Both B-Tree AND Hash Indexing**
   - `PRIMARY KEY` uses a real **B-Tree (`t = 3`)** so both point lookups (`WHERE id = 5`) and range queries (`WHERE id > 10`) run efficiently without scanning the entire table.
   - `UNIQUE` columns use an **`std::unordered_map` Hash Index** for O(1) average duplicate detection and equality lookups.

3. **Explicit Catalog & Escaped Text Format over Raw Binary Structs**
   - Raw `fwrite(&row, ...)` breaks across architectures/endianness and cannot serialize `std::string` safely.
   - Versioned headers (`MINIDBMS_CATALOG_V1`, `MINIDBMS_SCHEMA_V1`, `MINIDBMS_DATA_V1`) + typed prefixes (`I:`, `F:`, `B:`, `S:`, `N`) + delimiter escaping make files human-debuggable, portable, and corruption-detectable.

4. **Atomic-Style Write (`temp -> remove -> rename`)**
   - Prevents half-written corrupted table files if an error occurs mid-flush.

5. **Atomic Multi-Row `UPDATE` Validation**
   - Proposed row changes are validated for `NOT NULL`, types, intra-batch duplicates, and cross-row `PK`/`UNIQUE` conflicts *before* mutating `rows_`, ensuring failed updates leave the table consistent.

6. **Custom Exception Hierarchy (`MiniDBException`)**
   - Separating `SyntaxException`, `DatabaseException`, `TableException`, `ConstraintException`, `TypeException`, and `StorageException` prevents crashes and delivers clear diagnostics to users.
