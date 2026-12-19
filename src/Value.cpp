#include "Value.h"
#include "Exceptions.h"
#include <sstream>

std::string typeToString(DataType type) {
    switch (type) {
        case DataType::Int: return "INT";
        case DataType::Double: return "DOUBLE";
        case DataType::Text: return "TEXT";
    }
    return "?";
}

Value Value::integer(std::int64_t v) { Value r; r.data_ = v; return r; }
Value Value::real(double v) { Value r; r.data_ = v; return r; }
Value Value::text(std::string v) { Value r; r.data_ = std::move(v); return r; }

DataType Value::type() const {
    switch (data_.index()) {
        case 1: return DataType::Int;
        case 2: return DataType::Double;
        case 3: return DataType::Text;
        default: throw TypeMismatchError("У значения NULL нет типа");
    }
}

std::int64_t Value::asInt() const {
    if (auto p = std::get_if<std::int64_t>(&data_)) return *p;
    throw TypeMismatchError("Значение не является INT");
}

double Value::asDouble() const {
    if (auto p = std::get_if<double>(&data_)) return *p;
    if (auto p = std::get_if<std::int64_t>(&data_)) return static_cast<double>(*p);
    throw TypeMismatchError("Значение не является числом");
}

const std::string& Value::asText() const {
    if (auto p = std::get_if<std::string>(&data_)) return *p;
    throw TypeMismatchError("Значение не является TEXT");
}

std::string Value::toString() const {
    if (isNull()) return "NULL";
    switch (type()) {
        case DataType::Int: return std::to_string(asInt());
        case DataType::Double: {
            std::ostringstream os;
            os.precision(10);
            os << asDouble();
            return os.str();
        }
        case DataType::Text: return asText();
    }
    return "";
}

Value Value::castTo(DataType target) const {
    if (isNull() || target == type()) return *this;
    if (target == DataType::Double && type() == DataType::Int) return real(asDouble());
    throw TypeMismatchError("Нельзя привести " + typeToString(type()) + " к " + typeToString(target));
}

int Value::compare(const Value& other) const {
    if (isNull() || other.isNull()) {
        if (isNull() && other.isNull()) return 0;
        return isNull() ? -1 : 1;
    }
    if (type() == DataType::Text || other.type() == DataType::Text) {
        if (type() != other.type())
            throw TypeMismatchError("Нельзя сравнивать " + typeToString(type()) +
                                    " и " + typeToString(other.type()));
        int c = asText().compare(other.asText());
        return (c > 0) - (c < 0);
    }
    if (type() == DataType::Int && other.type() == DataType::Int) {
        auto a = asInt(), b = other.asInt();
        return (a > b) - (a < b);
    }
    double a = asDouble(), b = other.asDouble();
    return (a > b) - (a < b);
}
