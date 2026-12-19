#include "Parser.h"
#include "ErrorHandler.h"

#include <cstdlib>

namespace minidb {

Parser::Parser(const std::vector<Token>& tokens) : tokens_(tokens), pos_(0) {}

const Token& Parser::peek() const {
    if (pos_ >= tokens_.size()) return tokens_.back();
    return tokens_[pos_];
}

const Token& Parser::advance() {
    const Token& tok = peek();
    if (pos_ < tokens_.size() && tok.type != TokenType::END_OF_INPUT) {
        ++pos_;
    }
    return tok;
}

bool Parser::isAtEnd() const {
    return peek().type == TokenType::END_OF_INPUT;
}

bool Parser::matchKeyword(const std::string& kw) {
    if (peek().type == TokenType::IDENTIFIER && toUpperAscii(peek().text) == kw) {
        advance();
        return true;
    }
    return false;
}

void Parser::expectKeyword(const std::string& kw) {
    if (!matchKeyword(kw)) {
        throw SyntaxException("Expected keyword '" + kw + "', got '" +
                              (peek().text.empty() ? "end of input" : peek().text) + "'.");
    }
}

void Parser::expectType(TokenType type, const std::string& errMsg) {
    if (peek().type != type) {
        throw SyntaxException(errMsg + " (got '" +
                              (peek().text.empty() ? "end of input" : peek().text) + "').");
    }
    advance();
}

std::string Parser::expectIdentifier(const std::string& what) {
    if (peek().type != TokenType::IDENTIFIER) {
        throw SyntaxException("Expected " + what + ", got '" +
                              (peek().text.empty() ? "end of input" : peek().text) + "'.");
    }
    return advance().text;
}

Value Parser::parseLiteralValue() {
    const Token& tok = peek();
    if (tok.type == TokenType::STRING_LITERAL) {
        advance();
        return Value::makeString(tok.text);
    }
    if (tok.type == TokenType::INT_LITERAL) {
        advance();
        try {
            return Value::makeInt(std::stoll(tok.text));
        } catch (const std::exception&) {
            throw SyntaxException("Integer literal out of range: " + tok.text);
        }
    }
    if (tok.type == TokenType::FLOAT_LITERAL) {
        advance();
        try {
            return Value::makeFloat(std::stod(tok.text));
        } catch (const std::exception&) {
            throw SyntaxException("Float literal out of range: " + tok.text);
        }
    }
    if (tok.type == TokenType::IDENTIFIER) {
        std::string u = toUpperAscii(tok.text);
        if (u == "TRUE") {
            advance();
            return Value::makeBool(true);
        }
        if (u == "FALSE") {
            advance();
            return Value::makeBool(false);
        }
        if (u == "NULL") {
            advance();
            return Value::makeNull();
        }
    }
    throw SyntaxException("Expected literal value (number, 'string', true/false, or NULL), got '" +
                          (tok.text.empty() ? "end of input" : tok.text) + "'.");
}

std::vector<WhereCondition> Parser::parseWhereClause() {
    std::vector<WhereCondition> conditions;
    while (true) {
        WhereCondition cond;
        cond.columnName = expectIdentifier("column name in WHERE clause");

        const Token& opTok = peek();
        switch (opTok.type) {
            case TokenType::EQ:  cond.op = CompareOp::EQ;  advance(); break;
            case TokenType::NEQ: cond.op = CompareOp::NEQ; advance(); break;
            case TokenType::LT:  cond.op = CompareOp::LT;  advance(); break;
            case TokenType::LTE: cond.op = CompareOp::LTE; advance(); break;
            case TokenType::GT:  cond.op = CompareOp::GT;  advance(); break;
            case TokenType::GTE: cond.op = CompareOp::GTE; advance(); break;
            default:
                throw SyntaxException("Expected comparison operator (=, !=, <, <=, >, >=), got '" +
                                      opTok.text + "'.");
        }
        cond.value = parseLiteralValue();

        if (matchKeyword("AND")) {
            cond.logicalNext = "AND";
            conditions.push_back(cond);
            continue;
        }
        if (matchKeyword("OR")) {
            cond.logicalNext = "OR";
            conditions.push_back(cond);
            continue;
        }
        conditions.push_back(cond);
        break;
    }
    return conditions;
}

std::unique_ptr<ParsedStatement> Parser::parseCreate() {
    std::unique_ptr<ParsedStatement> stmt(new ParsedStatement());
    if (matchKeyword("DATABASE")) {
        stmt->type = StatementType::CREATE_DATABASE;
        stmt->dbName = expectIdentifier("database name");
        return stmt;
    }
    if (matchKeyword("TABLE")) {
        stmt->type = StatementType::CREATE_TABLE;
        stmt->tableName = expectIdentifier("table name");
        expectType(TokenType::LPAREN, "Expected '(' after table name");

        while (true) {
            std::string colName = expectIdentifier("column name");
            std::string typeName = expectIdentifier("column data type");
            DataType dt = stringToDataType(typeName);

            // Optional VARCHAR(length) syntax support
            if (dt == DataType::VARCHAR && peek().type == TokenType::LPAREN) {
                advance();
                expectType(TokenType::INT_LITERAL, "Expected length integer inside VARCHAR(...)");
                expectType(TokenType::RPAREN, "Expected ')' after VARCHAR length");
            }

            bool pk = false;
            bool uq = false;
            bool nn = false;
            while (peek().type == TokenType::IDENTIFIER) {
                std::string kw = toUpperAscii(peek().text);
                if (kw == "PRIMARY") {
                    advance();
                    expectKeyword("KEY");
                    pk = true;
                } else if (kw == "UNIQUE") {
                    advance();
                    uq = true;
                } else if (kw == "NOT") {
                    advance();
                    expectKeyword("NULL");
                    nn = true;
                } else {
                    break;
                }
            }
            stmt->columns.push_back(Column(colName, dt, pk, uq, nn));

            if (peek().type == TokenType::COMMA) {
                advance();
                continue;
            }
            break;
        }
        expectType(TokenType::RPAREN, "Expected ')' to close CREATE TABLE column definitions");
        return stmt;
    }
    throw SyntaxException("Expected DATABASE or TABLE after CREATE.");
}

std::unique_ptr<ParsedStatement> Parser::parseDrop() {
    std::unique_ptr<ParsedStatement> stmt(new ParsedStatement());
    if (matchKeyword("DATABASE")) {
        stmt->type = StatementType::DROP_DATABASE;
        stmt->dbName = expectIdentifier("database name");
        return stmt;
    }
    if (matchKeyword("TABLE")) {
        stmt->type = StatementType::DROP_TABLE;
        stmt->tableName = expectIdentifier("table name");
        return stmt;
    }
    throw SyntaxException("Expected DATABASE or TABLE after DROP.");
}

std::unique_ptr<ParsedStatement> Parser::parseShow() {
    std::unique_ptr<ParsedStatement> stmt(new ParsedStatement());
    if (matchKeyword("DATABASES")) {
        stmt->type = StatementType::SHOW_DATABASES;
        return stmt;
    }
    if (matchKeyword("TABLES")) {
        stmt->type = StatementType::SHOW_TABLES;
        return stmt;
    }
    if (matchKeyword("INDEXES") || matchKeyword("INDEX")) {
        stmt->type = StatementType::SHOW_INDEXES;
        if (matchKeyword("FROM")) {
            stmt->tableName = expectIdentifier("table name");
        }
        return stmt;
    }
    throw SyntaxException("Expected DATABASES, TABLES, or INDEXES after SHOW.");
}

std::unique_ptr<ParsedStatement> Parser::parseUse() {
    std::unique_ptr<ParsedStatement> stmt(new ParsedStatement());
    stmt->type = StatementType::USE_DATABASE;
    matchKeyword("DATABASE"); // Optional: supports both USE db; and USE DATABASE db;
    stmt->dbName = expectIdentifier("database name");
    return stmt;
}

std::unique_ptr<ParsedStatement> Parser::parseDescribe() {
    std::unique_ptr<ParsedStatement> stmt(new ParsedStatement());
    stmt->type = StatementType::DESCRIBE_TABLE;
    matchKeyword("TABLE"); // Optional: supports DESCRIBE t; and DESCRIBE TABLE t;
    stmt->tableName = expectIdentifier("table name");
    return stmt;
}

std::unique_ptr<ParsedStatement> Parser::parseInsert() {
    std::unique_ptr<ParsedStatement> stmt(new ParsedStatement());
    stmt->type = StatementType::INSERT;
    expectKeyword("INTO");
    stmt->tableName = expectIdentifier("table name");

    // Optional column list: INSERT INTO t (col1, col2) VALUES (...)
    if (peek().type == TokenType::LPAREN) {
        advance();
        while (true) {
            stmt->insertColumns.push_back(expectIdentifier("column name"));
            if (peek().type == TokenType::COMMA) {
                advance();
                continue;
            }
            break;
        }
        expectType(TokenType::RPAREN, "Expected ')' after column list");
    }

    expectKeyword("VALUES");
    expectType(TokenType::LPAREN, "Expected '(' after VALUES");
    while (true) {
        stmt->values.push_back(parseLiteralValue());
        if (peek().type == TokenType::COMMA) {
            advance();
            continue;
        }
        break;
    }
    expectType(TokenType::RPAREN, "Expected ')' after VALUES list");
    return stmt;
}

std::unique_ptr<ParsedStatement> Parser::parseSelect() {
    std::unique_ptr<ParsedStatement> stmt(new ParsedStatement());
    stmt->type = StatementType::SELECT;

    if (peek().type == TokenType::STAR) {
        advance();
        stmt->selectAll = true;
    } else {
        while (true) {
            stmt->selectColumns.push_back(expectIdentifier("column name"));
            if (peek().type == TokenType::COMMA) {
                advance();
                continue;
            }
            break;
        }
    }

    expectKeyword("FROM");
    stmt->tableName = expectIdentifier("table name");

    if (matchKeyword("WHERE")) {
        stmt->whereConditions = parseWhereClause();
    }
    if (matchKeyword("ORDER")) {
        expectKeyword("BY");
        stmt->hasOrderBy = true;
        stmt->orderByColumn = expectIdentifier("column name after ORDER BY");
        if (matchKeyword("DESC")) {
            stmt->orderAsc = false;
        } else {
            matchKeyword("ASC");
            stmt->orderAsc = true;
        }
    }
    if (matchKeyword("LIMIT")) {
        if (peek().type != TokenType::INT_LITERAL) {
            throw SyntaxException("Expected non-negative integer after LIMIT.");
        }
        long long n = std::stoll(advance().text);
        if (n < 0) throw SyntaxException("LIMIT cannot be negative.");
        stmt->hasLimit = true;
        stmt->limitCount = static_cast<size_t>(n);
    }
    return stmt;
}

std::unique_ptr<ParsedStatement> Parser::parseUpdate() {
    std::unique_ptr<ParsedStatement> stmt(new ParsedStatement());
    stmt->type = StatementType::UPDATE;
    stmt->tableName = expectIdentifier("table name");
    expectKeyword("SET");

    while (true) {
        std::string col = expectIdentifier("column name in SET");
        expectType(TokenType::EQ, "Expected '=' in SET assignment");
        Value val = parseLiteralValue();
        stmt->assignments.push_back(std::make_pair(col, val));
        if (peek().type == TokenType::COMMA) {
            advance();
            continue;
        }
        break;
    }

    if (matchKeyword("WHERE")) {
        stmt->whereConditions = parseWhereClause();
    }
    return stmt;
}

std::unique_ptr<ParsedStatement> Parser::parseDelete() {
    std::unique_ptr<ParsedStatement> stmt(new ParsedStatement());
    stmt->type = StatementType::DELETE_STMT;
    expectKeyword("FROM");
    stmt->tableName = expectIdentifier("table name");
    if (matchKeyword("WHERE")) {
        stmt->whereConditions = parseWhereClause();
    }
    return stmt;
}

std::unique_ptr<ParsedStatement> Parser::parse() {
    if (isAtEnd()) {
        throw SyntaxException("Empty query.");
    }

    std::unique_ptr<ParsedStatement> stmt;
    if (matchKeyword("CREATE")) {
        stmt = parseCreate();
    } else if (matchKeyword("DROP")) {
        stmt = parseDrop();
    } else if (matchKeyword("SHOW")) {
        stmt = parseShow();
    } else if (matchKeyword("USE")) {
        stmt = parseUse();
    } else if (matchKeyword("DESCRIBE") || matchKeyword("DESC")) {
        stmt = parseDescribe();
    } else if (matchKeyword("INSERT")) {
        stmt = parseInsert();
    } else if (matchKeyword("SELECT")) {
        stmt = parseSelect();
    } else if (matchKeyword("UPDATE")) {
        stmt = parseUpdate();
    } else if (matchKeyword("DELETE")) {
        stmt = parseDelete();
    } else if (matchKeyword("EXPLAIN")) {
        expectKeyword("SELECT");
        stmt.reset(new ParsedStatement());
        stmt->type = StatementType::EXPLAIN;
        stmt->inner = parseSelect();
    } else if (matchKeyword("HELP")) {
        stmt.reset(new ParsedStatement());
        stmt->type = StatementType::HELP;
    } else if (matchKeyword("EXIT") || matchKeyword("QUIT")) {
        stmt.reset(new ParsedStatement());
        stmt->type = StatementType::EXIT;
    } else {
        throw SyntaxException("Unknown command: '" + peek().text + "'. Type HELP; for supported commands.");
    }

    // Consume optional trailing semicolon
    if (peek().type == TokenType::SEMICOLON) {
        advance();
    }
    if (!isAtEnd()) {
        throw SyntaxException("Unexpected token '" + peek().text + "' after end of statement.");
    }
    return stmt;
}

} // namespace minidb
