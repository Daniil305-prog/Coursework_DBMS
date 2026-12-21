#pragma once
#include "Condition.h"
#include "Index.h"
#include "Record.h"
#include "Schema.h"
#include <map>
#include <string>
#include <utility>
#include <vector>

class Table
{
public:
    Table(std::string name, Schema schema);

    const std::string &name() const { return name_; }
    const Schema &schema() const { return schema_; }
    std::size_t rowCount() const { return rows_.size(); }
    const Record &row(std::size_t i) const { return rows_.at(i); }

    // Добавление строки (с проверкой количества, типов и уникальности PK).
    void insert(std::vector<Value> values);

    // Номера строк, подходящих под условие (nullptr = все строки).
    // Если условие "столбец = значение" и есть индекс, поиск идёт по индексу.
    std::vector<std::size_t> findRows(const Condition *cond) const;

    std::size_t update(const std::vector<std::pair<std::string, Value>> &assignments,
                       const Condition *cond);
    std::size_t remove(const Condition *cond);

    void createIndex(const std::string &column);
    std::vector<std::string> indexedColumns() const;

private:
    void rebuildIndexes();

    std::string name_;
    Schema schema_;
    std::vector<Record> rows_;
    std::map<std::size_t, Index> indexes_; // номер столбца -> индекс
};
// обьединение файлов воедино:полноценная таблица с индексами, строками и ячейками. Проверка проавильности вставок строк