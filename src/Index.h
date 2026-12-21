#pragma once
#include "Record.h"
#include <map>
#include <vector>

// Индекс по одному столбцу: значение -> номера строк. Ускоряет поиск по равенству до O(log n).
class Index
{
public:
    explicit Index(std::size_t column) : column_(column) {}

    std::size_t column() const { return column_; }

    void clear() { map_.clear(); }
    void add(const Value &key, std::size_t row) { map_[key].push_back(row); }

    void rebuild(const std::vector<Record> &rows)
    {
        map_.clear();
        for (std::size_t i = 0; i < rows.size(); ++i)
            add(rows[i][column_], i);
    }

    std::vector<std::size_t> find(const Value &key) const
    {
        auto it = map_.find(key);
        return it == map_.end() ? std::vector<std::size_t>{} : it->second;
    }

private:
    std::size_t column_;
    std::map<Value, std::vector<std::size_t>> map_;
};
// иначе - хеш-таблица, но так проще в будущем модифицировать код