#include "Lexer.h"
#include "ErrorHandler.h"

#include <cctype>

namespace minidb {

Lexer::Lexer(const std::string& input) : input_(input), pos_(0) {}

void Lexer::skipWhitespace() {
    while (pos_ < input_.size() && std::isspace(static_cast<unsigned char>(input_[pos_]))) {
        ++pos_;
    }
}

void Lexer::skipComment() {
    // Support SQL line comments starting with --
    if (pos_ + 1 < input_.size() && input_[pos_] == '-' && input_[pos_ + 1] == '-') {
        while (pos_ < input_.size() && input_[pos_] != '\n') {
            ++pos_;
        }
    }
}

Token Lexer::readString() {
    size_t start = pos_;
    char quote = input_[pos_++];
    std::string result;
    bool closed = false;

    while (pos_ < input_.size()) {
        char c = input_[pos_++];
        if (c == '\\' && pos_ < input_.size()) {
            char next = input_[pos_++];
            if (next == 'n') result.push_back('\n');
            else if (next == 't') result.push_back('\t');
            else if (next == 'r') result.push_back('\r');
            else result.push_back(next);
            continue;
        }
        if (c == quote) {
            // SQL doubled-quote escape ('')
            if (pos_ < input_.size() && input_[pos_] == quote) {
                result.push_back(quote);
                ++pos_;
                continue;
            }
            closed = true;
            break;
        }
        result.push_back(c);
    }

    if (!closed) {
        throw SyntaxException("Unterminated string literal at position " + std::to_string(start));
    }
    return Token(TokenType::STRING_LITERAL, result, start);
}

Token Lexer::readNumber() {
    size_t start = pos_;
    bool isFloat = false;

    if (input_[pos_] == '-') {
        ++pos_;
    }
    while (pos_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
        ++pos_;
    }
    if (pos_ < input_.size() && input_[pos_] == '.') {
        isFloat = true;
        ++pos_;
        bool hasFrac = false;
        while (pos_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
            hasFrac = true;
            ++pos_;
        }
        if (!hasFrac) {
            throw SyntaxException("Invalid numeric literal at position " + std::to_string(start));
        }
    }
    std::string text = input_.substr(start, pos_ - start);
    return Token(isFloat ? TokenType::FLOAT_LITERAL : TokenType::INT_LITERAL, text, start);
}

Token Lexer::readIdentifier() {
    size_t start = pos_;
    while (pos_ < input_.size() &&
           (std::isalnum(static_cast<unsigned char>(input_[pos_])) || input_[pos_] == '_')) {
        ++pos_;
    }
    return Token(TokenType::IDENTIFIER, input_.substr(start, pos_ - start), start);
}

std::vector<Token> Lexer::tokenize() {
    std::vector<Token> tokens;
    while (pos_ < input_.size()) {
        skipWhitespace();
        if (pos_ < input_.size() && input_[pos_] == '-' && pos_ + 1 < input_.size() && input_[pos_ + 1] == '-') {
            skipComment();
            continue;
        }
        if (pos_ >= input_.size()) break;

        char c = input_[pos_];
        size_t start = pos_;

        if (c == '\'' || c == '"') {
            tokens.push_back(readString());
        } else if (std::isdigit(static_cast<unsigned char>(c)) ||
                   (c == '-' && pos_ + 1 < input_.size() && std::isdigit(static_cast<unsigned char>(input_[pos_ + 1])))) {
            tokens.push_back(readNumber());
        } else if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
            tokens.push_back(readIdentifier());
        } else if (c == '*') {
            tokens.push_back(Token(TokenType::STAR, "*", start));
            ++pos_;
        } else if (c == ',') {
            tokens.push_back(Token(TokenType::COMMA, ",", start));
            ++pos_;
        } else if (c == ';') {
            tokens.push_back(Token(TokenType::SEMICOLON, ";", start));
            ++pos_;
        } else if (c == '(') {
            tokens.push_back(Token(TokenType::LPAREN, "(", start));
            ++pos_;
        } else if (c == ')') {
            tokens.push_back(Token(TokenType::RPAREN, ")", start));
            ++pos_;
        } else if (c == '=') {
            tokens.push_back(Token(TokenType::EQ, "=", start));
            ++pos_;
        } else if (c == '!' && pos_ + 1 < input_.size() && input_[pos_ + 1] == '=') {
            tokens.push_back(Token(TokenType::NEQ, "!=", start));
            pos_ += 2;
        } else if (c == '<') {
            if (pos_ + 1 < input_.size() && input_[pos_ + 1] == '=') {
                tokens.push_back(Token(TokenType::LTE, "<=", start));
                pos_ += 2;
            } else if (pos_ + 1 < input_.size() && input_[pos_ + 1] == '>') {
                tokens.push_back(Token(TokenType::NEQ, "<>", start));
                pos_ += 2;
            } else {
                tokens.push_back(Token(TokenType::LT, "<", start));
                ++pos_;
            }
        } else if (c == '>') {
            if (pos_ + 1 < input_.size() && input_[pos_ + 1] == '=') {
                tokens.push_back(Token(TokenType::GTE, ">=", start));
                pos_ += 2;
            } else {
                tokens.push_back(Token(TokenType::GT, ">", start));
                ++pos_;
            }
        } else {
            throw SyntaxException(std::string("Unexpected character '") + c +
                                  "' at position " + std::to_string(start));
        }
    }

    tokens.push_back(Token(TokenType::END_OF_INPUT, "", input_.size()));
    return tokens;
}

} // namespace minidb
