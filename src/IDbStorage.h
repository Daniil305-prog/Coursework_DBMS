#pragma once
#include "Database.h"
#include <string>

// Интерфейс хранилища. Можно сделать BinaryStorage, CsvStorage, JsonStorage
// и подменять их, не трогая остальной код (абстракция + полиморфизм).
class IDbStorage
{
public:
    virtual ~IDbStorage() = default;
    virtual void save(const Database &db, const std::string &path) const = 0;
    virtual void load(Database &db, const std::string &path) const = 0;
};
// по сути просто условие для классов. теперь нет привязки к формату файла, обработает хоть что
