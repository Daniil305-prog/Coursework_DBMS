#pragma once
#include <cstdint>
#include <string>
#include <variant>
// одна ячейка таблицы
enum class DataType
{
    Int,
    Double,
    Text
};

std::string typeToString(DataType type);

// Значение одной ячейки: NULL, INT, DOUBLE или TEXT.
class Value
{
public:
    Value() : data_(std::monostate{}) {} // по умолчанию NULL

    static Value null() { return Value(); }
    static Value integer(std::int64_t v);
    static Value real(double v);
    static Value text(std::string v);

    bool isNull() const { return std::holds_alternative<std::monostate>(data_); }

    // У NULL типа нет: вызов type() для NULL бросает исключение.
    DataType type() const;

    std::int64_t asInt() const;
    double asDouble() const; // INT автоматически расширяется до DOUBLE
    const std::string &asText() const;

    std::string toString() const; // для NULL возвращает "NULL"

    // Приведение к типу столбца (допустимо только INT -> DOUBLE; NULL остаётся NULL).
    Value castTo(DataType target) const;

    // Возвращает <0, 0, >0. NULL считается меньше любого значения (нужно для
    // сортировки и группировки). Числа сравниваются между собой, текст только с текстом.
    // Семантику "NULL никогда не равен ничему" реализуют условия WHERE, а не этот метод.
    int compare(const Value &other) const;

    bool operator==(const Value &o) const { return compare(o) == 0; }
    bool operator<(const Value &o) const { return compare(o) < 0; }

private:
    std::variant<std::monostate, std::int64_t, double, std::string> data_;
};
