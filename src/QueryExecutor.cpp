#include "QueryExecutor.h"
#include "ErrorHandler.h"

#include <algorithm>
#include <sstream>

namespace minidb {

QueryExecutor::QueryExecutor(DatabaseManager& dbManager) : dbManager_(dbManager) {}

std::string QueryExecutor::formatTable(
    const std::vector<std::string>& headers,
    const std::vector<std::vector<std::string>>& rows) {
    if (headers.empty()) return "";

    std::vector<size_t> widths(headers.size(), 0);
    for (size_t c = 0; c < headers.size(); ++c) {
        widths[c] = headers[c].size();
    }
    for (size_t r = 0; r < rows.size(); ++r) {
        for (size_t c = 0; c < headers.size() && c < rows[r].size(); ++c) {
            widths[c] = std::max(widths[c], rows[r][c].size());
        }
    }

    auto border = [&widths]() {
        std::string line = "+";
        for (size_t c = 0; c < widths.size(); ++c) {
            line += std::string(widths[c] + 2, '-') + "+";
        }
        return line;
    };

    std::ostringstream oss;
    std::string b = border();
    oss << b << "\n|";
    for (size_t c = 0; c < headers.size(); ++c) {
        oss << " " << headers[c] << std::string(widths[c] - headers[c].size(), ' ') << " |";
    }
    oss << "\n" << b << "\n";

    for (size_t r = 0; r < rows.size(); ++r) {
        oss << "|";
        for (size_t c = 0; c < headers.size(); ++c) {
            std::string val = (c < rows[r].size()) ? rows[r][c] : "";
            oss << " " << val << std::string(widths[c] - val.size(), ' ') << " |";
        }
        oss << "\n";
    }
    oss << b;
    return oss.str();
}

std::string QueryExecutor::helpText() const {
    return "Supported SQL commands:\n"
           "  CREATE DATABASE <name>;\n"
           "  USE [DATABASE] <name>;\n"
           "  SHOW DATABASES;\n"
           "  DROP DATABASE <name>;\n"
           "  CREATE TABLE <name> (col TYPE [PRIMARY KEY] [UNIQUE] [NOT NULL], ...);\n"
           "    Types: INTEGER, FLOAT, VARCHAR, BOOLEAN\n"
           "  SHOW TABLES;\n"
           "  DESCRIBE [TABLE] <name>;\n"
           "  SHOW INDEXES [FROM <table>];\n"
           "  DROP TABLE <name>;\n"
           "  INSERT INTO <table> [(cols...)] VALUES (vals...);\n"
           "  SELECT * | col1, col2 FROM <table> [WHERE cond [AND|OR cond]] [ORDER BY col [ASC|DESC]] [LIMIT n];\n"
           "  UPDATE <table> SET col = val [, ...] [WHERE cond ...];\n"
           "  DELETE FROM <table> [WHERE cond ...];\n"
           "  EXPLAIN SELECT ...;\n"
           "  HELP;  |  EXIT;  |  QUIT;";
}

ExecutionResult QueryExecutor::execute(const ParsedStatement& stmt) {
    switch (stmt.type) {
        case StatementType::HELP:
            return ExecutionResult(true, helpText());

        case StatementType::EXIT:
            return ExecutionResult(true, "Goodbye!", 0, true);

        case StatementType::CREATE_DATABASE:
            dbManager_.createDatabase(stmt.dbName);
            return ExecutionResult(true, "Database created successfully.");

        case StatementType::USE_DATABASE:
            dbManager_.useDatabase(stmt.dbName);
            return ExecutionResult(true, "Database selected successfully.");

        case StatementType::DROP_DATABASE:
            dbManager_.dropDatabase(stmt.dbName);
            return ExecutionResult(true, "Database dropped successfully.");

        case StatementType::SHOW_DATABASES: {
            std::vector<std::string> dbs = dbManager_.listDatabases();
            if (dbs.empty()) return ExecutionResult(true, "(No databases found)", 0);
            std::vector<std::vector<std::string>> rows;
            for (size_t i = 0; i < dbs.size(); ++i) {
                std::vector<std::string> r;
                r.push_back(dbs[i]);
                rows.push_back(r);
            }
            return ExecutionResult(true, formatTable({"DATABASE"}, rows) + "\n" +
                                             std::to_string(dbs.size()) + " database(s).", dbs.size());
        }

        case StatementType::CREATE_TABLE:
            dbManager_.createTable(stmt.tableName, stmt.columns);
            return ExecutionResult(true, "Table created successfully.");

        case StatementType::DROP_TABLE:
            dbManager_.dropTable(stmt.tableName);
            return ExecutionResult(true, "Table dropped successfully.");

        case StatementType::SHOW_TABLES: {
            Database& db = dbManager_.activeDatabase();
            std::vector<std::string> tables = db.listTables();
            if (tables.empty()) return ExecutionResult(true, "(No tables in '" + db.name() + "')", 0);
            std::vector<std::vector<std::string>> rows;
            for (size_t i = 0; i < tables.size(); ++i) {
                std::vector<std::string> r;
                r.push_back(tables[i]);
                r.push_back(std::to_string(db.getTable(tables[i]).liveRowCount()));
                rows.push_back(r);
            }
            return ExecutionResult(true, formatTable({"TABLE", "ROWS"}, rows) + "\n" +
                                             std::to_string(tables.size()) + " table(s).", tables.size());
        }

        case StatementType::DESCRIBE_TABLE: {
            Table& t = dbManager_.activeDatabase().getTable(stmt.tableName);
            std::vector<std::vector<std::string>> rows;
            const std::vector<Column>& cols = t.columns();
            for (size_t i = 0; i < cols.size(); ++i) {
                std::string constraints;
                if (cols[i].isPrimaryKey) constraints += "PRIMARY KEY ";
                if (cols[i].isUnique && !cols[i].isPrimaryKey) constraints += "UNIQUE ";
                if (cols[i].isNotNull && !cols[i].isPrimaryKey) constraints += "NOT NULL";
                rows.push_back({cols[i].name, dataTypeToString(cols[i].type), constraints.empty() ? "-" : constraints});
            }
            return ExecutionResult(true, formatTable({"COLUMN", "TYPE", "CONSTRAINTS"}, rows), cols.size());
        }

        case StatementType::SHOW_INDEXES: {
            Database& db = dbManager_.activeDatabase();
            std::vector<std::vector<std::string>> rows;
            std::vector<std::string> tables = stmt.tableName.empty()
                                                  ? db.listTables()
                                                  : std::vector<std::string>{stmt.tableName};
            for (size_t i = 0; i < tables.size(); ++i) {
                const Table& t = db.getTable(tables[i]);
                std::vector<std::string> idxList = t.indexManager().describeIndexes(t.columns());
                for (size_t j = 0; j < idxList.size(); ++j) {
                    rows.push_back({t.name(), idxList[j]});
                }
            }
            if (rows.empty()) return ExecutionResult(true, "(No indexes found)", 0);
            return ExecutionResult(true, formatTable({"TABLE", "INDEX"}, rows), rows.size());
        }

        case StatementType::INSERT: {
            Database& db = dbManager_.activeDatabase();
            Table& t = db.getTable(stmt.tableName);
            t.insertRow(stmt.insertColumns, stmt.values);
            dbManager_.persistTableRows(t.name());
            return ExecutionResult(true, "1 row inserted.", 1);
        }

        case StatementType::SELECT: {
            Table& t = dbManager_.activeDatabase().getTable(stmt.tableName);
            std::vector<Row> matched = t.selectRows(
                stmt.whereConditions, stmt.hasOrderBy, stmt.orderByColumn, stmt.orderAsc,
                stmt.hasLimit, stmt.limitCount);

            std::vector<size_t> projIndices;
            std::vector<std::string> headers;
            if (stmt.selectAll) {
                for (size_t i = 0; i < t.columns().size(); ++i) {
                    projIndices.push_back(i);
                    headers.push_back(toUpperAscii(t.columns()[i].name));
                }
            } else {
                for (size_t i = 0; i < stmt.selectColumns.size(); ++i) {
                    size_t idx = t.columnIndex(stmt.selectColumns[i]);
                    projIndices.push_back(idx);
                    headers.push_back(toUpperAscii(t.columns()[idx].name));
                }
            }

            std::vector<std::vector<std::string>> tableRows;
            tableRows.reserve(matched.size());
            for (size_t r = 0; r < matched.size(); ++r) {
                std::vector<std::string> rowOut;
                rowOut.reserve(projIndices.size());
                for (size_t c = 0; c < projIndices.size(); ++c) {
                    rowOut.push_back(matched[r].values[projIndices[c]].toString());
                }
                tableRows.push_back(rowOut);
            }

            std::string out = formatTable(headers, tableRows) + "\n" +
                              std::to_string(matched.size()) +
                              (matched.size() == 1 ? " row returned." : " rows returned.");
            return ExecutionResult(true, out, matched.size());
        }

        case StatementType::EXPLAIN: {
            if (!stmt.inner || stmt.inner->type != StatementType::SELECT) {
                throw SyntaxException("EXPLAIN currently supports SELECT statements.");
            }
            Table& t = dbManager_.activeDatabase().getTable(stmt.inner->tableName);
            QueryPlan plan = t.explainSelect(stmt.inner->whereConditions);
            std::vector<std::vector<std::string>> rows = {{t.name(), plan.strategy, plan.detail}};
            return ExecutionResult(true, formatTable({"TABLE", "STRATEGY", "DETAIL"}, rows));
        }

        case StatementType::UPDATE: {
            Database& db = dbManager_.activeDatabase();
            Table& t = db.getTable(stmt.tableName);
            size_t count = t.updateRows(stmt.assignments, stmt.whereConditions);
            if (count > 0) dbManager_.persistTableRows(t.name());
            return ExecutionResult(true, std::to_string(count) +
                                             (count == 1 ? " row updated." : " rows updated."), count);
        }

        case StatementType::DELETE_STMT: {
            Database& db = dbManager_.activeDatabase();
            Table& t = db.getTable(stmt.tableName);
            size_t count = t.deleteRows(stmt.whereConditions);
            if (count > 0) dbManager_.persistTableRows(t.name());
            return ExecutionResult(true, std::to_string(count) +
                                             (count == 1 ? " row deleted." : " rows deleted."), count);
        }
    }
    throw SyntaxException("Unhandled statement type.");
}

} // namespace minidb
