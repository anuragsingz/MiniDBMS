#ifndef MINIDBMS_QUERY_EXECUTOR_H
#define MINIDBMS_QUERY_EXECUTOR_H

#include "DatabaseManager.h"
#include "Parser.h"

#include <string>
#include <vector>

namespace minidb {

struct ExecutionResult {
    bool success;
    bool shouldExit;
    std::string output;
    size_t affectedRows;

    ExecutionResult() : success(true), shouldExit(false), affectedRows(0) {}
    ExecutionResult(bool ok, const std::string& out, size_t rows = 0, bool exitFlag = false)
        : success(ok), shouldExit(exitFlag), output(out), affectedRows(rows) {}
};

class QueryExecutor {
public:
    explicit QueryExecutor(DatabaseManager& dbManager);
    ExecutionResult execute(const ParsedStatement& stmt);

    static std::string formatTable(
        const std::vector<std::string>& headers,
        const std::vector<std::vector<std::string>>& rows);

private:
    DatabaseManager& dbManager_;

    std::string helpText() const;
};

} // namespace minidb

#endif // MINIDBMS_QUERY_EXECUTOR_H
