#include "QueryProcessor.h"
#include "ErrorHandler.h"
#include "Lexer.h"
#include "Parser.h"

namespace minidb {

QueryProcessor::QueryProcessor(DatabaseManager& dbManager) : executor_(dbManager) {}

ExecutionResult QueryProcessor::executeSQL(const std::string& sql) {
    try {
        Lexer lexer(sql);
        std::vector<Token> tokens = lexer.tokenize();
        Parser parser(tokens);
        std::unique_ptr<ParsedStatement> stmt = parser.parse();
        return executor_.execute(*stmt);
    } catch (const MiniDBException& ex) {
        return ExecutionResult(false, "Error: " + ex.formatted(), 0);
    } catch (const std::exception& ex) {
        return ExecutionResult(false, std::string("Error: [Unexpected] ") + ex.what(), 0);
    }
}

} // namespace minidb
