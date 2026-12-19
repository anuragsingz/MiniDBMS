#ifndef MINIDBMS_LEXER_H
#define MINIDBMS_LEXER_H

#include <string>
#include <vector>

namespace minidb {

enum class TokenType {
    IDENTIFIER,
    STRING_LITERAL,
    INT_LITERAL,
    FLOAT_LITERAL,
    STAR,
    COMMA,
    SEMICOLON,
    LPAREN,
    RPAREN,
    EQ,
    NEQ,
    LT,
    LTE,
    GT,
    GTE,
    END_OF_INPUT
};

struct Token {
    TokenType type;
    std::string text;
    size_t position;

    Token() : type(TokenType::END_OF_INPUT), text(""), position(0) {}
    Token(TokenType t, const std::string& s, size_t pos) : type(t), text(s), position(pos) {}
};

class Lexer {
public:
    explicit Lexer(const std::string& input);
    std::vector<Token> tokenize();

private:
    std::string input_;
    size_t pos_;

    void skipWhitespace();
    void skipComment();
    Token readString();
    Token readNumber();
    Token readIdentifier();
};

} // namespace minidb

#endif // MINIDBMS_LEXER_H
