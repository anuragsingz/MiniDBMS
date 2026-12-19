#ifndef MINIDBMS_PARSER_H
#define MINIDBMS_PARSER_H

#include "Lexer.h"
#include "Types.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace minidb {

enum class StatementType {
    CREATE_DATABASE,
    USE_DATABASE,
    SHOW_DATABASES,
    DROP_DATABASE,
    CREATE_TABLE,
    DROP_TABLE,
    SHOW_TABLES,
    DESCRIBE_TABLE,
    SHOW_INDEXES,
    INSERT,
    SELECT,
    UPDATE,
    DELETE_STMT,
    EXPLAIN,
    HELP,
    EXIT
};

struct ParsedStatement {
    StatementType type;
    std::string dbName;
    std::string tableName;

    // CREATE TABLE
    std::vector<Column> columns;

    // INSERT
    std::vector<std::string> insertColumns;
    std::vector<Value> values;

    // SELECT
    bool selectAll;
    std::vector<std::string> selectColumns;
    bool hasOrderBy;
    std::string orderByColumn;
    bool orderAsc;
    bool hasLimit;
    size_t limitCount;

    // UPDATE
    std::vector<std::pair<std::string, Value>> assignments;

    // WHERE clause (SELECT / UPDATE / DELETE)
    std::vector<WhereCondition> whereConditions;

    // EXPLAIN inner query
    std::unique_ptr<ParsedStatement> inner;

    ParsedStatement()
        : type(StatementType::HELP),
          selectAll(false),
          hasOrderBy(false),
          orderAsc(true),
          hasLimit(false),
          limitCount(0) {}
};

class Parser {
public:
    explicit Parser(const std::vector<Token>& tokens);
    std::unique_ptr<ParsedStatement> parse();

private:
    const std::vector<Token>& tokens_;
    size_t pos_;

    const Token& peek() const;
    const Token& advance();
    bool isAtEnd() const;
    bool matchKeyword(const std::string& kw);
    void expectKeyword(const std::string& kw);
    void expectType(TokenType type, const std::string& errMsg);
    std::string expectIdentifier(const std::string& what);
    Value parseLiteralValue();
    std::vector<WhereCondition> parseWhereClause();

    std::unique_ptr<ParsedStatement> parseCreate();
    std::unique_ptr<ParsedStatement> parseDrop();
    std::unique_ptr<ParsedStatement> parseShow();
    std::unique_ptr<ParsedStatement> parseUse();
    std::unique_ptr<ParsedStatement> parseDescribe();
    std::unique_ptr<ParsedStatement> parseInsert();
    std::unique_ptr<ParsedStatement> parseSelect();
    std::unique_ptr<ParsedStatement> parseUpdate();
    std::unique_ptr<ParsedStatement> parseDelete();
};

} // namespace minidb

#endif // MINIDBMS_PARSER_H
