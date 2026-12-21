#pragma once
#include "Database.h"
#include "Record.h"
#include "SelectStatement.h"
#include <string>
#include <vector>

// Результат SELECT: заголовки и строки значений.
struct ResultSet
{
    std::vector<std::string> columns;
    std::vector<Record> rows;
};

// Исполнитель SELECT. Конвейер:
//   FROM -> JOIN* -> WHERE -> (GROUP BY + агрегаты | проекция) -> ORDER BY
ResultSet executeSelect(const Database &db, const SelectStatement &stmt);
// hash join - склейка двух таблиц по общему столбцу: в первой таблице берем айди человека(ключ) и номер строк(значение), во второй таблице и там берем айди, сразу находим нудного человека