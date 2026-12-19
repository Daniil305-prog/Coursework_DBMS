#pragma once
#include <string>
#include <vector>

struct SplitResult {
    std::vector<std::string> statements;  // завершённые команды (без ';' и комментариев)
    std::string pending;                  // недописанный хвост (пусто, если всё завершено)
};

// Делит текст на SQL-команды по ';'.
// Учитывает: строки в одинарных кавычках ('a;b', 'it''s'), комментарии "-- ..." и "/* ... */".
// Работает и для целого файла, и для накопленного ввода в консоли:
// если команда ещё не закончена (нет ';'), она возвращается в pending.
SplitResult splitStatements(const std::string& text);

// Убирает пробелы и переводы строк по краям.
std::string trimString(const std::string& s);
