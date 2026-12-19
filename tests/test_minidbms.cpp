#include "DatabaseManager.h"
#include "ErrorHandler.h"
#include "IndexManager.h"
#include "QueryProcessor.h"

#include <cassert>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>

using namespace minidb;

static int passed = 0;

static void check(bool condition, const std::string& label) {
    if (!condition) {
        std::cerr << "[FAIL] " << label << "\n";
        std::exit(1);
    }
    std::cout << "[PASS] " << label << "\n";
    ++passed;
}

static void testBTreeDirectly() {
    BTreeIndex tree(3);
    // Insert 25 keys out of order to trigger multiple multi-level node splits
    int keys[] = {10, 20, 5, 6, 12, 30, 7, 17, 1, 2, 3, 4, 25, 15, 18, 22, 28, 35, 40, 8, 9, 11, 13, 14, 19};
    for (int i = 0; i < 25; ++i) {
        check(tree.insert(Value::makeInt(keys[i]), static_cast<size_t>(i)), "B-Tree insert key " + std::to_string(keys[i]));
    }
    check(!tree.insert(Value::makeInt(12), 99), "B-Tree rejects duplicate key 12");

    size_t rowId = 0;
    check(tree.find(Value::makeInt(17), rowId) && rowId == 7, "B-Tree finds key 17");
    check(!tree.find(Value::makeInt(999), rowId), "B-Tree returns false for missing key");

    std::vector<size_t> range;
    tree.rangeQuery(CompareOp::GT, Value::makeInt(25), range);
    check(range.size() == 4, "B-Tree range > 25 returns 4 keys (28,30,35,40)");

    tree.erase(Value::makeInt(17));
    check(!tree.find(Value::makeInt(17), rowId), "B-Tree erased key 17");
    check(tree.size() == 24, "B-Tree size decremented to 24");
}

static void testEndToEndAndPersistence() {
    std::string testDir = "test_minidbms_data";

    // Session 1: Create DB, table, constraints, CRUD, indexes, EXPLAIN
    {
        DatabaseManager mgr(testDir);
        QueryProcessor qp(mgr);

        check(qp.executeSQL("CREATE DATABASE college;").success, "CREATE DATABASE college");
        check(!qp.executeSQL("CREATE DATABASE college;").success, "Reject duplicate CREATE DATABASE");
        check(qp.executeSQL("SHOW DATABASES;").output.find("college") != std::string::npos, "SHOW DATABASES lists college");
        check(qp.executeSQL("USE college;").success, "USE college");

        ExecutionResult ct = qp.executeSQL(
            "CREATE TABLE students ("
            "  id INTEGER PRIMARY KEY,"
            "  name VARCHAR NOT NULL,"
            "  email VARCHAR UNIQUE,"
            "  age INTEGER,"
            "  cgpa FLOAT,"
            "  active BOOLEAN"
            ");"
        );
        check(ct.success, "CREATE TABLE students with PK, UNIQUE, NOT NULL, 4 types");
        check(qp.executeSQL("DESCRIBE TABLE students;").output.find("PRIMARY KEY") != std::string::npos, "DESCRIBE TABLE shows PK");

        // Inserts
        check(qp.executeSQL("INSERT INTO students VALUES (1, 'Anurag', 'anurag@ex.com', 21, 8.5, true);").success, "INSERT row 1");
        check(qp.executeSQL("INSERT INTO students VALUES (2, 'Riya', 'riya@ex.com', 20, 9.1, true);").success, "INSERT row 2");
        check(qp.executeSQL("INSERT INTO students VALUES (3, 'Karan', 'karan@ex.com', 22, 7.8, false);").success, "INSERT row 3");
        check(qp.executeSQL("INSERT INTO students (id, name, age, cgpa, active) VALUES (4, 'Neha', 19, 8, true);").success, "INSERT with column list & NULL UNIQUE & int->float widening");

        // Constraint & type rejections
        check(!qp.executeSQL("INSERT INTO students VALUES (1, 'Dup', 'd@ex.com', 21, 8.0, true);").success, "Reject duplicate PRIMARY KEY");
        check(!qp.executeSQL("INSERT INTO students VALUES (5, 'DupEmail', 'anurag@ex.com', 21, 8.0, true);").success, "Reject duplicate UNIQUE email");
        check(!qp.executeSQL("INSERT INTO students VALUES (5, NULL, 'n@ex.com', 21, 8.0, true);").success, "Reject NULL for NOT NULL column");
        check(!qp.executeSQL("INSERT INTO students VALUES ('oops', 'Bad', 'b@ex.com', 21, 8.0, true);").success, "Reject wrong INTEGER type");
        check(!qp.executeSQL("INSERT INTO students VALUES (5, 'Short');").success, "Reject wrong column count");

        // Escaping pipes/quotes test
        check(qp.executeSQL("INSERT INTO students VALUES (5, 'A|B ''Quote''', 'q@ex.com', 23, 8.9, true);").success, "INSERT with pipe and escaped quotes");

        // SELECT, WHERE, AND/OR, ORDER BY, LIMIT, EXPLAIN
        ExecutionResult selAll = qp.executeSQL("SELECT * FROM students;");
        check(selAll.success && selAll.affectedRows == 5, "SELECT * returns 5 rows");

        ExecutionResult selGt = qp.executeSQL("SELECT name, age FROM students WHERE age > 20 ORDER BY age DESC LIMIT 2;");
        check(selGt.success && selGt.affectedRows == 2 && selGt.output.find("A|B") != std::string::npos, "SELECT with WHERE, ORDER BY DESC, LIMIT");

        ExecutionResult explainPk = qp.executeSQL("EXPLAIN SELECT * FROM students WHERE id = 2;");
        check(explainPk.success && explainPk.output.find("B-TREE INDEX SEEK") != std::string::npos, "EXPLAIN uses B-Tree index seek on PK");

        ExecutionResult explainUq = qp.executeSQL("EXPLAIN SELECT * FROM students WHERE email = 'riya@ex.com';");
        check(explainUq.success && explainUq.output.find("HASH INDEX LOOKUP") != std::string::npos, "EXPLAIN uses Hash index on UNIQUE column");

        ExecutionResult explainScan = qp.executeSQL("EXPLAIN SELECT * FROM students WHERE age > 20;");
        check(explainScan.success && explainScan.output.find("FULL TABLE SCAN") != std::string::npos, "EXPLAIN uses full table scan on non-indexed column");

        // UPDATE & constraint enforcement
        check(qp.executeSQL("UPDATE students SET age = 22 WHERE id = 1;").affectedRows == 1, "UPDATE row 1 age=22");
        check(!qp.executeSQL("UPDATE students SET id = 2 WHERE id = 1;").success, "Reject UPDATE causing duplicate PK");

        // DELETE
        check(qp.executeSQL("DELETE FROM students WHERE id = 3;").affectedRows == 1, "DELETE row 3");
        check(qp.executeSQL("SELECT * FROM students;").affectedRows == 4, "4 rows remain after DELETE");

        // Syntax & missing object errors
        check(!qp.executeSQL("SELEC * FROM students;").success, "Reject invalid SQL keyword");
        check(!qp.executeSQL("SELECT * FROM nonexistent;").success, "Reject missing table");
        check(!qp.executeSQL("SELECT badcol FROM students;").success, "Reject invalid column name");
        check(!qp.executeSQL("USE ghostdb;").success, "Reject missing database");
    }

    // Session 2: Simulate FULL APPLICATION RESTART — reload purely from disk!
    {
        DatabaseManager restarted(testDir);
        QueryProcessor qp(restarted);

        check(qp.executeSQL("USE college;").success, "After restart: USE college succeeds");
        ExecutionResult persisted = qp.executeSQL("SELECT * FROM students WHERE id = 1;");
        check(persisted.success && persisted.affectedRows == 1 && persisted.output.find("22") != std::string::npos,
              "After restart: updated age=22 persisted");
        check(qp.executeSQL("SELECT * FROM students WHERE id = 3;").affectedRows == 0,
              "After restart: deleted row 3 stays deleted");
        check(qp.executeSQL("SELECT * FROM students WHERE id = 5;").output.find("A|B 'Quote'") != std::string::npos,
              "After restart: pipe and escaped quote decoded faithfully");
        check(qp.executeSQL("SELECT * FROM students;").affectedRows == 4,
              "After restart: total 4 rows loaded");
        check(!qp.executeSQL("INSERT INTO students VALUES (1, 'DupAfterRestart', 'x@ex.com', 20, 7.0, true);").success,
              "After restart: rebuilt B-Tree index still rejects duplicate PK");

        // Drop table and database cleanup
        check(qp.executeSQL("DROP TABLE students;").success, "DROP TABLE students");
        check(qp.executeSQL("SHOW TABLES;").output.find("No tables") != std::string::npos, "SHOW TABLES empty after drop");
        check(qp.executeSQL("DROP DATABASE college;").success, "DROP DATABASE college");
    }

    // Corruption handling check
    {
        std::ofstream bad((testDir + "/catalog.meta").c_str());
        bad << "INVALID_HEADER\n";
        bad.close();

        bool caught = false;
        try {
            DatabaseManager corruptMgr(testDir);
        } catch (const StorageException&) {
            caught = true;
        }
        check(caught, "Corrupted catalog.meta safely throws StorageException");
        std::remove((testDir + "/catalog.meta").c_str());
    }
}

int main() {
    std::cout << "=== Running MiniDBMS Test Suite ===\n";
    testBTreeDirectly();
    testEndToEndAndPersistence();
    std::cout << "=== ALL " << passed << " TESTS PASSED ===\n";
    return 0;
}
