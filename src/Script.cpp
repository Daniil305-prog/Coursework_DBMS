#include "Script.h"

std::string trimString(const std::string& s) {
    auto b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return "";
    auto e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

SplitResult splitStatements(const std::string& text) {
    enum class State { Normal, String, LineComment, BlockComment };

    SplitResult result;
    State state = State::Normal;
    std::string current;      // текст текущей команды без комментариев
    std::size_t start = 0;    // где текущая команда начинается в исходном тексте
    const std::size_t n = text.size();

    auto finishStatement = [&] {
        std::string t = trimString(current);
        if (!t.empty()) result.statements.push_back(std::move(t));
        current.clear();
    };

    for (std::size_t i = 0; i < n; ++i) {
        char c = text[i];
        char next = i + 1 < n ? text[i + 1] : '\0';

        switch (state) {
            case State::Normal:
                if (c == '\'') { state = State::String; current += c; }
                else if (c == '-' && next == '-') { state = State::LineComment; ++i; }
                else if (c == '/' && next == '*') { state = State::BlockComment; ++i; }
                else if (c == ';') { finishStatement(); start = i + 1; }
                else current += c;
                break;

            case State::String:
                current += c;
                if (c == '\'') {
                    if (next == '\'') { current += next; ++i; }   // '' внутри строки
                    else state = State::Normal;
                }
                break;

            case State::LineComment:
                if (c == '\n') { state = State::Normal; current += '\n'; }
                break;

            case State::BlockComment:
                if (c == '*' && next == '/') { state = State::Normal; current += ' '; ++i; }
                break;
        }
    }

    // Хвост считается недописанным, если в нём есть текст команды
    // либо остался незакрытый литерал или блочный комментарий.
    bool open = state == State::String || state == State::BlockComment;
    if (open || !trimString(current).empty()) result.pending = text.substr(start);
    return result;
}
