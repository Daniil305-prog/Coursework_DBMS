#include "Table.h"
#include <numeric>
#include <set>

Table::Table(std::string name, Schema schema) : name_(std::move(name)) {
    // Каждый столбец получает имя таблицы, чтобы работали ссылки "table.column".
    for (const auto& c : schema.columns()) {
        Column qualified = c;
        qualified.table = name_;
        schema_.addColumn(std::move(qualified));
    }
    // По первичному ключу индекс создаётся автоматически.
    if (auto pk = schema_.primaryKeyIndex()) indexes_.emplace(*pk, Index(*pk));
}

void Table::insert(std::vector<Value> values) {
    if (values.size() != schema_.size())
        throw DbError("Ожидалось значений: " + std::to_string(schema_.size()) +
                      ", получено: " + std::to_string(values.size()));
    for (std::size_t i = 0; i < values.size(); ++i) {
        values[i] = values[i].castTo(schema_.at(i).type);
        if (values[i].isNull() && schema_.at(i).notNull)
            throw ConstraintError("Столбец '" + schema_.at(i).name + "' не допускает NULL");
    }

    if (auto pk = schema_.primaryKeyIndex()) {
        if (!indexes_.at(*pk).find(values[*pk]).empty())
            throw ConstraintError("Нарушена уникальность первичного ключа: " +
                                  values[*pk].toString());
    }

    rows_.emplace_back(std::move(values));
    std::size_t id = rows_.size() - 1;
    for (auto& [col, idx] : indexes_) idx.add(rows_[id][col], id);
}

std::vector<std::size_t> Table::findRows(const Condition* cond) const {
    std::vector<std::size_t> result;
    if (!cond) {
        result.resize(rows_.size());
        std::iota(result.begin(), result.end(), std::size_t{0});
        return result;
    }

    // Оптимизация: условие вида "col = value" при наличии индекса.
    if (auto cmp = dynamic_cast<const ComparisonCondition*>(cond);
        cmp && cmp->op() == CompareOp::Eq) {
        std::size_t col = schema_.indexOf(cmp->column());
        auto it = indexes_.find(col);
        if (it != indexes_.end()) {
            if (cmp->value().isNull()) return result;  // "= NULL" никогда не истинно
            return it->second.find(cmp->value());
        }
    }

    for (std::size_t i = 0; i < rows_.size(); ++i)
        if (cond->evaluate(schema_, rows_[i])) result.push_back(i);
    return result;
}

std::size_t Table::update(const std::vector<std::pair<std::string, Value>>& assignments,
                          const Condition* cond) {
    std::vector<std::pair<std::size_t, Value>> resolved;
    for (const auto& [name, value] : assignments) {
        std::size_t c = schema_.indexOf(name);
        Value cast = value.castTo(schema_.at(c).type);
        if (cast.isNull() && schema_.at(c).notNull)
            throw ConstraintError("Столбец '" + name + "' не допускает NULL");
        resolved.emplace_back(c, std::move(cast));
    }

    auto ids = findRows(cond);

    // Работаем с копией, чтобы при ошибке таблица осталась нетронутой.
    std::vector<Record> updated = rows_;
    for (std::size_t id : ids)
        for (const auto& [c, v] : resolved) updated[id][c] = v;

    if (auto pk = schema_.primaryKeyIndex()) {
        std::set<Value> seen;
        for (const auto& r : updated)
            if (!seen.insert(r[*pk]).second)
                throw ConstraintError("Нарушена уникальность первичного ключа: " +
                                      r[*pk].toString());
    }

    rows_ = std::move(updated);
    rebuildIndexes();
    return ids.size();
}

std::size_t Table::remove(const Condition* cond) {
    auto ids = findRows(cond);
    std::vector<bool> doomed(rows_.size(), false);
    for (std::size_t id : ids) doomed[id] = true;

    std::vector<Record> kept;
    for (std::size_t i = 0; i < rows_.size(); ++i)
        if (!doomed[i]) kept.push_back(std::move(rows_[i]));

    rows_ = std::move(kept);
    rebuildIndexes();
    return ids.size();
}

void Table::createIndex(const std::string& column) {
    std::size_t c = schema_.indexOf(column);
    if (indexes_.count(c)) return;  // уже есть
    Index idx(c);
    idx.rebuild(rows_);
    indexes_.emplace(c, std::move(idx));
}

std::vector<std::string> Table::indexedColumns() const {
    std::vector<std::string> names;
    for (const auto& [c, idx] : indexes_) names.push_back(schema_.at(c).name);
    return names;
}

void Table::rebuildIndexes() {
    for (auto& [c, idx] : indexes_) idx.rebuild(rows_);
}
