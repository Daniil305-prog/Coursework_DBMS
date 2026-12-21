#pragma once
#include "Record.h"
#include "Schema.h"
#include <memory>
#include <string>

// Абстрактное условие WHERE. Конкретные условия строятся в дерево (паттерн Composite).
// Логика двузначная: сравнение с NULL даёт "ложь" (как "неизвестно" в SQL при фильтрации).
class Condition
{
public:
    virtual ~Condition() = default;
    virtual bool evaluate(const Schema &schema, const Record &record) const = 0;
};

enum class CompareOp
{
    Eq,
    Ne,
    Lt,
    Le,
    Gt,
    Ge
};

// column <op> value
class ComparisonCondition : public Condition
{
public:
    ComparisonCondition(std::string column, CompareOp op, Value value)
        : column_(std::move(column)), op_(op), value_(std::move(value)) {}

    bool evaluate(const Schema &schema, const Record &record) const override;

    const std::string &column() const { return column_; }
    CompareOp op() const { return op_; }
    const Value &value() const { return value_; }

private:
    std::string column_;
    CompareOp op_;
    Value value_;
};

// column IS NULL / column IS NOT NULL
class IsNullCondition : public Condition
{
public:
    IsNullCondition(std::string column, bool negated)
        : column_(std::move(column)), negated_(negated) {}

    bool evaluate(const Schema &schema, const Record &record) const override
    {
        return record[schema.indexOf(column_)].isNull() != negated_;
    }

private:
    std::string column_;
    bool negated_;
};

class AndCondition : public Condition
{
public:
    AndCondition(std::unique_ptr<Condition> l, std::unique_ptr<Condition> r)
        : left_(std::move(l)), right_(std::move(r)) {}
    bool evaluate(const Schema &s, const Record &r) const override
    {
        return left_->evaluate(s, r) && right_->evaluate(s, r);
    }

private:
    std::unique_ptr<Condition> left_, right_;
};

class OrCondition : public Condition
{
public:
    OrCondition(std::unique_ptr<Condition> l, std::unique_ptr<Condition> r)
        : left_(std::move(l)), right_(std::move(r)) {}
    bool evaluate(const Schema &s, const Record &r) const override
    {
        return left_->evaluate(s, r) || right_->evaluate(s, r);
    }

private:
    std::unique_ptr<Condition> left_, right_;
};
// иное решение: хранить условия в массиве, а не в дереве, но тогда не выйдет построение сложных условий. Или сделать через стек, но тогда выйдет еще сложнее расширять и работать с кодом