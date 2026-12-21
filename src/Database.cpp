#include "Database.h"
#include "Exceptions.h"
// почти как Command, но теперь уже хранит не одну таблицу, а всё. используем map для сортировки имен таблиц
Table &Database::createTable(const std::string &name, Schema schema)
{
    if (hasTable(name))
        throw TableExistsError("Таблица '" + name + "' уже существует");
    if (schema.size() == 0)
        throw DbError("В таблице должен быть хотя бы один столбец");
    auto &slot = tables_[name];
    slot = std::make_unique<Table>(name, std::move(schema));
    return *slot;
}

void Database::dropTable(const std::string &name)
{
    if (tables_.erase(name) == 0)
        throw TableNotFoundError("Таблица '" + name + "' не найдена");
}

Table &Database::table(const std::string &name)
{
    auto it = tables_.find(name);
    if (it == tables_.end())
        throw TableNotFoundError("Таблица '" + name + "' не найдена");
    return *it->second;
}

const Table &Database::table(const std::string &name) const
{
    auto it = tables_.find(name);
    if (it == tables_.end())
        throw TableNotFoundError("Таблица '" + name + "' не найдена");
    return *it->second;
}

std::vector<std::string> Database::tableNames() const
{
    std::vector<std::string> names;
    for (const auto &[name, t] : tables_)
        names.push_back(name);
    return names;
}
