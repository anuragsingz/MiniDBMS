# SQL Command Reference

All statements are case-insensitive for keywords and end with a semicolon (`;`). Multi-line statements are supported.

## Database Commands
```sql
CREATE DATABASE college;
SHOW DATABASES;
USE college;           -- also supports: USE DATABASE college;
DROP DATABASE college;
```

## Table Commands
Supported data types: `INTEGER` (`INT`), `FLOAT` (`DOUBLE`), `VARCHAR` (`VARCHAR(n)`, `TEXT`), `BOOLEAN` (`BOOL`).
Supported constraints: `PRIMARY KEY`, `UNIQUE`, `NOT NULL`.

```sql
CREATE TABLE students (
    id INTEGER PRIMARY KEY,
    name VARCHAR NOT NULL,
    email VARCHAR UNIQUE,
    age INTEGER,
    cgpa FLOAT,
    active BOOLEAN
);

SHOW TABLES;
DESCRIBE TABLE students;   -- also: DESCRIBE students; / DESC students;
SHOW INDEXES FROM students;
DROP TABLE students;
```

## CRUD Commands
```sql
-- Insert positional
INSERT INTO students VALUES (1, 'Anurag', 'anurag@ex.com', 21, 8.5, true);

-- Insert with explicit column list (omitted nullable cols default to NULL)
INSERT INTO students (id, name, age, cgpa, active) VALUES (2, 'Riya', 20, 9.1, true);

-- Select & filtering
SELECT * FROM students;
SELECT name, cgpa FROM students WHERE age >= 20 AND active = true;
SELECT * FROM students WHERE id > 1 ORDER BY cgpa DESC LIMIT 5;

-- Inspect query plan (B-Tree Seek / Range Scan / Hash Lookup / Full Scan)
EXPLAIN SELECT * FROM students WHERE id = 1;
EXPLAIN SELECT * FROM students WHERE email = 'anurag@ex.com';

-- Update & Delete
UPDATE students SET age = 22, cgpa = 8.8 WHERE id = 1;
DELETE FROM students WHERE id = 2;
```

## Operators
- Comparison: `=`, `!=`, `<>`, `<`, `<=`, `>`, `>=`
- Logical: `AND`, `OR`
- Literals: integers (`42`, `-7`), floats (`8.5`), strings (`'O''Brien'`), booleans (`true`/`false`), `NULL`
- Comments: `-- line comment`
