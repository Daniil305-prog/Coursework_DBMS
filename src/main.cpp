#include "BinaryStorage.h"
#include "Database.h"
#include "Exceptions.h"
#include "Parser.h"
#include "Script.h"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

// windows.h подключаем последним, чтобы его имена не конфликтовали с нашими.
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <io.h>
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace {

const char* kHelp =
    "SQL-команды (каждая заканчивается точкой с запятой, можно писать в несколько строк):\n"
    "  CREATE TABLE t (id INT PRIMARY KEY, name TEXT NOT NULL, price DOUBLE);\n"
    "  DROP TABLE t;\n"
    "  CREATE INDEX ON t (col);\n"
    "  INSERT INTO t VALUES (1, 'abc', NULL);\n"
    "  SELECT * | col, COUNT(*), SUM(col) AS s FROM t [alias]\n"
    "         [INNER|LEFT JOIN t2 [alias] ON a.x = b.y]\n"
    "         [WHERE ...] [GROUP BY col, ...] [ORDER BY col [ASC|DESC], ...];\n"
    "  UPDATE t SET a = 1 [WHERE ...];\n"
    "  DELETE FROM t [WHERE ...];\n"
    "  SHOW TABLES;   DESCRIBE t;\n"
    "Условия: = != < <= > >=, IS [NOT] NULL, AND, OR, скобки\n"
    "Агрегаты: COUNT, SUM, AVG, MIN, MAX\n"
    "Комментарии: -- до конца строки и /* ... */\n"
    "Служебные команды (без ';'):\n"
    "  .read файл.sql   выполнить все команды из файла\n"
    "  .save [файл]     .load [файл]     .cancel (сбросить недописанную команду)\n"
    "  .help            .exit\n";

bool inputIsInteractive() {
#ifdef _WIN32
    return _isatty(_fileno(stdin)) != 0;
#else
    return isatty(0) != 0;
#endif
}

struct ScriptStats { int ok = 0; int failed = 0; };

// Выполняет одну команду. echo = true печатает саму команду (удобно при чтении из файла).
bool runStatement(Database& db, const Parser& parser, const std::string& sql, bool echo) {
    if (echo) std::cout << "> " << sql << "\n";
    try {
        std::cout << parser.parse(sql)->execute(db) << "\n";
        return true;
    } catch (const DbError& e) {
        std::cout << "Ошибка: " << e.what() << "\n";
        return false;
    }
}

// Выполняет весь текст как скрипт: команды по очереди, ошибка одной не останавливает остальные.
ScriptStats runScript(Database& db, const Parser& parser, const std::string& text) {
    ScriptStats stats;
    SplitResult parts = splitStatements(text);
    if (!trimString(parts.pending).empty()) {  // последняя команда без ';' тоже выполняется
        auto tail = splitStatements(parts.pending + ";");
        for (auto& s : tail.statements) parts.statements.push_back(std::move(s));
    }
    for (const auto& s : parts.statements)
        (runStatement(db, parser, s, true) ? stats.ok : stats.failed)++;
    return stats;
}

}  // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif
    std::string file = argc > 1 ? argv[1] : "minidb.dat";

    Database db;
    BinaryStorage binary;
    IDbStorage& storage = binary;  // работаем через интерфейс
    Parser parser;

    if (std::filesystem::exists(file)) {
        try {
            storage.load(db, file);
            std::cout << "База загружена из " << file << "\n";
        } catch (const DbError& e) {
            std::cout << "Ошибка загрузки: " << e.what() << "\n";
        }
    }

    const bool interactive = inputIsInteractive();
    if (interactive) std::cout << "MiniDB. Команды заканчиваются на ';'. Справка: .help\n";

    std::string buffer;  // накопленный текст ещё не завершённой команды
    std::string line;
    bool quit = false;

    while (!quit) {
        if (interactive) std::cout << (buffer.empty() ? "minidb> " : "   ...> ") << std::flush;
        if (!std::getline(std::cin, line)) break;

        std::string trimmed = trimString(line);
        if (trimmed == ".cancel") {
            buffer.clear();
            continue;
        }

        // Служебные команды распознаём только в начале новой команды
        if (buffer.empty() && !trimmed.empty() && trimmed[0] == '.') {
            std::istringstream in(trimmed);
            std::string cmd;
            in >> cmd;
            std::string arg;
            std::getline(in, arg);
            arg = trimString(arg);
            try {
                if (cmd == ".exit" || cmd == ".quit") quit = true;
                else if (cmd == ".help") std::cout << kHelp;
                else if (cmd == ".save") {
                    storage.save(db, arg.empty() ? file : arg);
                    std::cout << "Сохранено\n";
                } else if (cmd == ".load") {
                    storage.load(db, arg.empty() ? file : arg);
                    std::cout << "Загружено\n";
                } else if (cmd == ".read") {
                    if (arg.empty()) {
                        std::cout << "Укажите файл: .read файл.sql\n";
                    } else {
                        std::ifstream f(arg);
                        if (!f) {
                            std::cout << "Ошибка: не удалось открыть файл " << arg << "\n";
                        } else {
                            std::stringstream ss;
                            ss << f.rdbuf();
                            ScriptStats st = runScript(db, parser, ss.str());
                            std::cout << "Выполнено команд: " << st.ok
                                      << ", с ошибками: " << st.failed << "\n";
                        }
                    }
                } else std::cout << "Неизвестная служебная команда. См. .help\n";
            } catch (const DbError& e) {
                std::cout << "Ошибка: " << e.what() << "\n";
            }
            continue;
        }

        buffer += line + "\n";
        SplitResult parts = splitStatements(buffer);
        for (const auto& s : parts.statements) runStatement(db, parser, s, !interactive);
        buffer = parts.pending;
    }

    // Конец ввода: последняя команда без ';' тоже выполняется
    if (!trimString(buffer).empty()) {
        auto tail = splitStatements(buffer + ";");
        for (const auto& s : tail.statements) runStatement(db, parser, s, !interactive);
    }

    try {
        storage.save(db, file);
        std::cout << "\nБаза сохранена в " << file << "\n";
    } catch (const DbError& e) {
        std::cout << "Ошибка сохранения: " << e.what() << "\n";
    }
    return 0;
}
