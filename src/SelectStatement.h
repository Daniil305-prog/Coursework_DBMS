#pragma once
#include "Aggregate.h"
#include "Condition.h"
#include <memory>
#include <optional>
#include <string>
#include <vector>

// Ссылка на столбец: "name" или "table.name" (table может быть алиасом).
struct ColumnRef
{
    std::string table;
    std::string name;
    std::string text() const { return table.empty() ? name : table + "." + name; }
};

// Элемент списка SELECT или ORDER BY: столбец, '*', либо агрегат.
struct SelectItem
{
    std::optional<AggFunc> func; // nullopt = обычный столбец
    bool star = false;           // '*' или COUNT(*)
    ColumnRef column;
    std::string alias; // AS alias

    std::string label() const
    { // заголовок по умолчанию
        std::string arg = star ? "*" : column.text();
        return func ? aggName(*func) + "(" + arg + ")" : arg;
    }
};

struct JoinClause
{
    bool left = false; // false = INNER, true = LEFT
    std::string table, alias;
    ColumnRef a, b; // ON a = b (порядок любой)
};

struct OrderItem
{
    SelectItem item;
    bool descending = false;
};

// Разобранный запрос SELECT (AST). Создаётся парсером, выполняется в Query.cpp.
struct SelectStatement
{
    std::string table, alias;
    std::vector<JoinClause> joins;
    std::vector<SelectItem> items;
    std::unique_ptr<Condition> where;
    std::vector<ColumnRef> groupBy;
    std::vector<OrderItem> orderBy;
};
// парсер заполняет эти поля, указывая, какую информацию и где брать