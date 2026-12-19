#ifndef MINIDBMS_QUERY_PROCESSOR_H
#define MINIDBMS_QUERY_PROCESSOR_H

#include "DatabaseManager.h"
#include "QueryExecutor.h"

#include <string>

namespace minidb {

// High-level facade wiring: Lexer -> Parser -> QueryExecutor
class QueryProcessor {
public:
    explicit QueryProcessor(DatabaseManager& dbManager);
    ExecutionResult executeSQL(const std::string& sql);

private:
    QueryExecutor executor_;
};

} // namespace minidb

#endif // MINIDBMS_QUERY_PROCESSOR_H
