#pragma once
#include "Exceptions.h"
#include "Value.h"
#include <optional>
#include <string>
#include <vector>
// работа с таблицей, проверка на однозначность ключа и на уникальность имен столбцов
struct Column
{
    std::string name;
    DataType type = DataType::Int;
    bool primaryKey = false;
    bool notNull = false;
    // Имя таблицы (или алиас) для квалифицированных ссылок вида "table.column".
    // У таблицы заполняется автоматически, у результатов JOIN хранит алиасы.
    std::string table;
};

// Описание структуры: упорядоченный набор столбцов.
class Schema
{
public:
    void addColumn(Column col)
    {
        for (const auto &c : columns_)
            if (c.name == col.name && c.table == col.table)
                throw DbError("Столбец '" + col.name + "' объявлен дважды");
        if (col.primaryKey)
        {
            if (primaryKeyIndex())
                throw DbError("Первичный ключ может быть только один");
            col.notNull = true; // первичный ключ не бывает NULL
        }
        columns_.push_back(std::move(col));
    }

    std::size_t size() const { return columns_.size(); }
    const Column &at(std::size_t i) const { return columns_.at(i); }
    const std::vector<Column> &columns() const { return columns_; }

    // Ищет столбец по ссылке "name" или "table.name".
    // Если имя без таблицы встречается несколько раз (после JOIN), это ошибка.
    std::size_t indexOf(const std::string &ref) const
    {
        std::string qualifier, name = ref;
        if (auto dot = ref.find('.'); dot != std::string::npos)
        {
            qualifier = ref.substr(0, dot);
            name = ref.substr(dot + 1);
        }
        std::optional<std::size_t> found;
        for (std::size_t i = 0; i < columns_.size(); ++i)
        {
            if (columns_[i].name != name)
                continue;
            if (!qualifier.empty() && columns_[i].table != qualifier)
                continue;
            if (found)
                throw DbError("Неоднозначный столбец '" + ref +
                              "': укажите таблицу (таблица.столбец)");
            found = i;
        }
        if (!found)
            throw ColumnNotFoundError("Столбец '" + ref + "' не найден");
        return *found;
    }

    bool has(const std::string &ref) const
    {
        try
        {
            indexOf(ref);
            return true;
        }
        catch (const DbError &)
        {
            return false;
        }
    }

    std::optional<std::size_t> primaryKeyIndex() const
    {
        for (std::size_t i = 0; i < columns_.size(); ++i)
            if (columns_[i].primaryKey)
                return i;
        return std::nullopt;
    }

private:
    std::vector<Column> columns_;
};
