#pragma once
#include <stdexcept>
#include <string>

// Базовое исключение СУБД. Все остальные наследуются от него,
// поэтому в main() достаточно одного catch (const DbError&).
class DbError : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

class SyntaxError : public DbError
{
public:
    using DbError::DbError;
};
class TypeMismatchError : public DbError
{
public:
    using DbError::DbError;
};
class TableNotFoundError : public DbError
{
public:
    using DbError::DbError;
};
class TableExistsError : public DbError
{
public:
    using DbError::DbError;
};
class ColumnNotFoundError : public DbError
{
public:
    using DbError::DbError;
};
class ConstraintError : public DbError
{
public:
    using DbError::DbError;
};
class StorageError : public DbError
{
public:
    using DbError::DbError;
};
// иначе - просто уведомление об ошибке, но непонятно тогда чем она вызвана