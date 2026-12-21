#include "Aggregate.h" //баховые функции: count, max/min, avg и sum
#include "Exceptions.h"
#include <optional>

namespace
{

    class CountAggregator : public Aggregator
    {
    public:
        void add(const Value &v) override
        {
            if (!v.isNull())
                ++count_;
        }
        Value result() const override { return Value::integer(count_); }

    private:
        std::int64_t count_ = 0;
    };

    // SUM: для INT результат INT, для DOUBLE результат DOUBLE; пустая выборка даёт NULL.
    class SumAggregator : public Aggregator
    {
    public:
        explicit SumAggregator(DataType t) : integral_(t == DataType::Int) {}
        void add(const Value &v) override
        {
            if (v.isNull())
                return;
            any_ = true;
            if (integral_)
                isum_ += v.asInt();
            else
                dsum_ += v.asDouble();
        }
        Value result() const override
        {
            if (!any_)
                return Value::null();
            return integral_ ? Value::integer(isum_) : Value::real(dsum_);
        }

    private:
        bool integral_;
        bool any_ = false;
        std::int64_t isum_ = 0;
        double dsum_ = 0;
    };

    class AvgAggregator : public Aggregator
    {
    public:
        void add(const Value &v) override
        {
            if (v.isNull())
                return;
            sum_ += v.asDouble();
            ++count_;
        }
        Value result() const override
        {
            if (count_ == 0)
                return Value::null();
            return Value::real(sum_ / static_cast<double>(count_));
        }

    private:
        double sum_ = 0;
        std::int64_t count_ = 0;
    };

    // MIN и MAX отличаются только направлением сравнения.
    class ExtremumAggregator : public Aggregator
    {
    public:
        explicit ExtremumAggregator(bool wantMax) : wantMax_(wantMax) {}
        void add(const Value &v) override
        {
            if (v.isNull())
                return;
            if (!best_)
            {
                best_ = v;
                return;
            }
            int c = v.compare(*best_);
            if (wantMax_ ? c > 0 : c < 0)
                best_ = v;
        }
        Value result() const override { return best_ ? *best_ : Value::null(); }

    private:
        bool wantMax_;
        std::optional<Value> best_;
    };

} // namespace

std::string aggName(AggFunc f)
{
    switch (f)
    {
    case AggFunc::Count:
        return "COUNT";
    case AggFunc::Sum:
        return "SUM";
    case AggFunc::Avg:
        return "AVG";
    case AggFunc::Min:
        return "MIN";
    case AggFunc::Max:
        return "MAX";
    }
    return "?";
}

std::unique_ptr<Aggregator> makeAggregator(AggFunc f, DataType argType)
{
    if ((f == AggFunc::Sum || f == AggFunc::Avg) && argType == DataType::Text)
        throw TypeMismatchError(aggName(f) + " применима только к числовым столбцам");
    switch (f)
    {
    case AggFunc::Count:
        return std::make_unique<CountAggregator>();
    case AggFunc::Sum:
        return std::make_unique<SumAggregator>(argType);
    case AggFunc::Avg:
        return std::make_unique<AvgAggregator>();
    case AggFunc::Min:
        return std::make_unique<ExtremumAggregator>(false);
    case AggFunc::Max:
        return std::make_unique<ExtremumAggregator>(true);
    }
    throw DbError("Неизвестная агрегатная функция");
}
