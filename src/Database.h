#pragma once
#include "Table.h"
#include <map>
#include <memory>
#include <string>
#include <vector>

// Набор таблиц. Владеет таблицами через unique_ptr.
class Database
{
public:
    Table &createTable(const std::string &name, Schema schema);
    void dropTable(const std::string &name);

    bool hasTable(const std::string &name) const { return tables_.count(name) > 0; }
    Table &table(const std::string &name);
    const Table &table(const std::string &name) const;
    std::vector<std::string> tableNames() const;

private:
    std::map<std::string, std::unique_ptr<Table>> tables_;
};
// иначе - хеш-таблица, но имена хранились бы вразнобой, или просто один массив, но для проверок нужно пробегать всё, а это долго