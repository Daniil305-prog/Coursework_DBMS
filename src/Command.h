#pragma once
#include "Condition.h"
#include "Database.h"
#include "Query.h"
#include "SelectStatement.h"
#include <memory>
#include <string>
#include <utility>
#include <vector> //работа с таблицей:создание, удаление, редактирование(удаление строк) через базовый класс с обязательным требованием execute-выполнение

// Абстрактная команда. Парсер создаёт объект нужного наследника, а выполнение запроса сводится к вызову execute() (паттерн Command)
class Command
{
public:
    virtual ~Command() = default;
    virtual std::string execute(Database &db) const = 0;
};

class CreateTableCommand : public Command
{
public:
    CreateTableCommand(std::string table, Schema schema)
        : table_(std::move(table)), schema_(std::move(schema)) {}
    std::string execute(Database &db) const override;

private:
    std::string table_;
    Schema schema_;
};

class DropTableCommand : public Command
{
public:
    explicit DropTableCommand(std::string table) : table_(std::move(table)) {}
    std::string execute(Database &db) const override;

private:
    std::string table_;
};

class CreateIndexCommand : public Command
{
public:
    CreateIndexCommand(std::string table, std::string column)
        : table_(std::move(table)), column_(std::move(column)) {}
    std::string execute(Database &db) const override;

private:
    std::string table_, column_;
};

class InsertCommand : public Command
{
public:
    InsertCommand(std::string table, std::vector<Value> values)
        : table_(std::move(table)), values_(std::move(values)) {}
    std::string execute(Database &db) const override;

private:
    std::string table_;
    std::vector<Value> values_;
};

class SelectCommand : public Command
{
public:
    explicit SelectCommand(SelectStatement stmt) : stmt_(std::move(stmt)) {}
    std::string execute(Database &db) const override;
    // Результат в виде структуры (удобно для тестов и повторного использования)
    ResultSet query(const Database &db) const { return executeSelect(db, stmt_); }

private:
    SelectStatement stmt_;
};

class UpdateCommand : public Command
{
public:
    UpdateCommand(std::string table, std::vector<std::pair<std::string, Value>> assignments,
                  std::unique_ptr<Condition> where)
        : table_(std::move(table)), assignments_(std::move(assignments)),
          where_(std::move(where)) {}
    std::string execute(Database &db) const override;

private:
    std::string table_;
    std::vector<std::pair<std::string, Value>> assignments_;
    std::unique_ptr<Condition> where_;
};

class DeleteCommand : public Command
{
public:
    DeleteCommand(std::string table, std::unique_ptr<Condition> where)
        : table_(std::move(table)), where_(std::move(where)) {}
    std::string execute(Database &db) const override;

private:
    std::string table_;
    std::unique_ptr<Condition> where_;
};

class ShowTablesCommand : public Command
{
public:
    std::string execute(Database &db) const override;
};

class DescribeCommand : public Command
{
public:
    explicit DescribeCommand(std::string table) : table_(std::move(table)) {}
    std::string execute(Database &db) const override;

private:
    std::string table_;
};
