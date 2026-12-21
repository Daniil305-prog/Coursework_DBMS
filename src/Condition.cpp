#include "Condition.h"
// проверка условий при WHERE
bool ComparisonCondition::evaluate(const Schema &schema, const Record &record) const
{
    const Value &cell = record[schema.indexOf(column_)];
    if (cell.isNull() || value_.isNull())
        return false; // сравнение с NULL никогда не истинно

    int c = cell.compare(value_);
    switch (op_)
    {
    case CompareOp::Eq:
        return c == 0;
    case CompareOp::Ne:
        return c != 0;
    case CompareOp::Lt:
        return c < 0;
    case CompareOp::Le:
        return c <= 0;
    case CompareOp::Gt:
        return c > 0;
    case CompareOp::Ge:
        return c >= 0;
    }
    return false;
}
// паттерн компановщик - базовый класс возвращает на строку тру или фолс, и так каждое из условий, потом итог сливается