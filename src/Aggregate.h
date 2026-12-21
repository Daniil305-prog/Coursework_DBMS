#pragma once
#include "Value.h"
#include <memory>
#include <string>

enum class AggFunc
{
    Count,
    Sum,
    Avg,
    Min,
    Max
};

std::string aggName(AggFunc f); // "COUNT", "SUM", ...

// Накопитель агрегатной функции. Значения подаются по одному через add(),
// итог возвращает result(). NULL-значения агрегаты игнорируют (как в SQL).
// Для каждой функции свой наследник (полиморфизм).
class Aggregator
{
public:
    virtual ~Aggregator() = default;
    virtual void add(const Value &v) = 0; // значение из выборки + накопитель
    virtual Value result() const = 0;
}; // ответ в обьекте Value

// argType: тип аргумента (для COUNT(*) не важен). SUM/AVG для TEXT бросают TypeMismatchError.
std::unique_ptr<Aggregator> makeAggregator(AggFunc f, DataType argType);
