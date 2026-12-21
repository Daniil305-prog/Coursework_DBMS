#pragma once
#include "Value.h"
#include <vector>

// Одна строка таблицы.
class Record
{
public:
    Record() = default;
    explicit Record(std::vector<Value> values) : values_(std::move(values)) {}

    std::size_t size() const { return values_.size(); }
    const Value &operator[](std::size_t i) const { return values_[i]; }
    Value &operator[](std::size_t i) { return values_[i]; }

private:
    std::vector<Value> values_;
};
// инкапсулируем её