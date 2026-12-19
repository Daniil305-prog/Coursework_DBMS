#pragma once
#include "IDbStorage.h"

// Бинарный формат: "MDB2", затем таблицы (схема, индексы, строки).
// Числа пишутся в порядке байт текущей машины.
class BinaryStorage : public IDbStorage {
public:
    void save(const Database& db, const std::string& path) const override;
    void load(Database& db, const std::string& path) const override;
};
