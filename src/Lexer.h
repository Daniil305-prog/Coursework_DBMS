#pragma once
#include <string>
#include <vector>

enum class TokenType { Identifier, Integer, Real, String, Symbol, End };

struct Token {
    TokenType type;
    std::string text;
};

// Разбивает строку запроса на токены. В конец всегда добавляется токен End.
class Lexer {
public:
    explicit Lexer(std::string source) : src_(std::move(source)) {}
    std::vector<Token> tokenize() const;

private:
    std::string src_;
};
