#include "Lexer.h"
#include "Exceptions.h"
#include <cctype>

namespace
{
    bool isIdentStart(char c) { return std::isalpha(static_cast<unsigned char>(c)) || c == '_'; }
    bool isIdentPart(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }
    bool isDigit(char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; }
} // namespace

std::vector<Token> Lexer::tokenize() const
{
    std::vector<Token> tokens;
    std::size_t i = 0;
    const std::size_t n = src_.size();

    while (i < n)
    {
        char c = src_[i];

        if (std::isspace(static_cast<unsigned char>(c)))
        {
            ++i;
            continue;
        }

        if (isIdentStart(c))
        {
            std::size_t start = i;
            while (i < n && isIdentPart(src_[i]))
                ++i;
            tokens.push_back({TokenType::Identifier, src_.substr(start, i - start)});
            continue;
        }

        // Число (возможен ведущий минус: -5, -3.14)
        if (isDigit(c) || (c == '-' && i + 1 < n && isDigit(src_[i + 1])))
        {
            std::size_t start = i++;
            bool real = false;
            while (i < n && (isDigit(src_[i]) || (src_[i] == '.' && !real)))
            {
                if (src_[i] == '.')
                    real = true;
                ++i;
            }
            tokens.push_back({real ? TokenType::Real : TokenType::Integer,
                              src_.substr(start, i - start)});
            continue;
        }

        // Строка в одинарных кавычках; '' внутри строки = одна кавычка
        if (c == '\'')
        {
            std::string value;
            ++i;
            bool closed = false;
            while (i < n)
            {
                if (src_[i] == '\'')
                {
                    if (i + 1 < n && src_[i + 1] == '\'')
                    {
                        value += '\'';
                        i += 2;
                        continue;
                    }
                    closed = true;
                    ++i;
                    break;
                }
                value += src_[i++];
            }
            if (!closed)
                throw SyntaxError("Незакрытая строковая константа");
            tokens.push_back({TokenType::String, value});
            continue;
        }

        // Двухсимвольные операторы
        if (i + 1 < n)
        {
            std::string two = src_.substr(i, 2);
            if (two == "<=" || two == ">=" || two == "!=")
            {
                tokens.push_back({TokenType::Symbol, two});
                i += 2;
                continue;
            }
            if (two == "<>")
            {
                tokens.push_back({TokenType::Symbol, "!="});
                i += 2;
                continue;
            }
        }

        if (std::string("(),*;=<>.").find(c) != std::string::npos)
        {
            tokens.push_back({TokenType::Symbol, std::string(1, c)});
            ++i;
            continue;
        }

        throw SyntaxError(std::string("Недопустимый символ: '") + c + "'");
    }

    tokens.push_back({TokenType::End, ""});
    return tokens;
}
// иначе - через регулярки или просто сразу в парсере. первое не точно и сложно, второе запутанно и не по канону.