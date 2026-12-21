#include "BinaryStorage.h" //сохранение информации в файл и загузке обратно
#include "Exceptions.h"
#include <cstdint>
#include <fstream>

namespace
{

    constexpr char kMagic[4] = {'M', 'D', 'B', '2'};
    constexpr std::uint32_t kMaxStringSize = 1u << 28;

    void writeU32(std::ostream &o, std::uint32_t v) { o.write(reinterpret_cast<const char *>(&v), sizeof v); }
    void writeI64(std::ostream &o, std::int64_t v) { o.write(reinterpret_cast<const char *>(&v), sizeof v); }
    void writeF64(std::ostream &o, double v) { o.write(reinterpret_cast<const char *>(&v), sizeof v); }
    void writeStr(std::ostream &o, const std::string &s)
    {
        writeU32(o, static_cast<std::uint32_t>(s.size()));
        o.write(s.data(), static_cast<std::streamsize>(s.size()));
    }

    template <typename T>
    T readPod(std::istream &i)
    {
        T v;
        i.read(reinterpret_cast<char *>(&v), sizeof v);
        if (!i)
            throw StorageError("Файл повреждён: неожиданный конец данных");
        return v;
    }
    std::uint32_t readU32(std::istream &i) { return readPod<std::uint32_t>(i); }

    std::string readStr(std::istream &i)
    {
        std::uint32_t n = readU32(i);
        if (n > kMaxStringSize)
            throw StorageError("Файл повреждён: слишком длинная строка");
        std::string s(n, '\0');
        i.read(s.data(), n);
        if (!i)
            throw StorageError("Файл повреждён: неожиданный конец данных");
        return s;
    }

    void writeU8(std::ostream &o, std::uint8_t v) { o.write(reinterpret_cast<const char *>(&v), sizeof v); }

    void writeValue(std::ostream &o, const Value &v)
    {
        writeU8(o, v.isNull() ? 0 : 1); // флаг: 0 = NULL, 1 = есть значение
        if (v.isNull())
            return;
        switch (v.type())
        {
        case DataType::Int:
            writeI64(o, v.asInt());
            break;
        case DataType::Double:
            writeF64(o, v.asDouble());
            break;
        case DataType::Text:
            writeStr(o, v.asText());
            break;
        }
    }

    Value readValue(std::istream &i, DataType t)
    {
        if (readPod<std::uint8_t>(i) == 0)
            return Value::null();
        switch (t)
        {
        case DataType::Int:
            return Value::integer(readPod<std::int64_t>(i));
        case DataType::Double:
            return Value::real(readPod<double>(i));
        case DataType::Text:
            return Value::text(readStr(i));
        }
        throw StorageError("Неизвестный тип данных");
    }

} // namespace

void BinaryStorage::save(const Database &db, const std::string &path) const
{
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out)
        throw StorageError("Не удалось открыть файл для записи: " + path);

    out.write(kMagic, sizeof kMagic);
    auto names = db.tableNames();
    writeU32(out, static_cast<std::uint32_t>(names.size()));

    for (const auto &name : names)
    {
        const Table &t = db.table(name);
        const Schema &s = t.schema();

        writeStr(out, t.name());
        writeU32(out, static_cast<std::uint32_t>(s.size()));
        for (const auto &c : s.columns())
        {
            writeStr(out, c.name);
            writeU32(out, static_cast<std::uint32_t>(c.type));
            writeU32(out, c.primaryKey ? 1 : 0);
            writeU32(out, c.notNull ? 1 : 0);
        }

        auto idxCols = t.indexedColumns();
        writeU32(out, static_cast<std::uint32_t>(idxCols.size()));
        for (const auto &c : idxCols)
            writeStr(out, c);

        writeU32(out, static_cast<std::uint32_t>(t.rowCount()));
        for (std::size_t r = 0; r < t.rowCount(); ++r)
            for (std::size_t c = 0; c < s.size(); ++c)
                writeValue(out, t.row(r)[c]);
    }
    if (!out)
        throw StorageError("Ошибка записи в файл: " + path);
}

void BinaryStorage::load(Database &db, const std::string &path) const
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
        throw StorageError("Не удалось открыть файл: " + path);

    char magic[4];
    in.read(magic, sizeof magic);
    if (!in || !std::equal(magic, magic + 4, kMagic))
        throw StorageError("Неверный формат файла (ожидался MDB2)");

    Database loaded; // грузим во временную БД, чтобы при ошибке не испортить текущую
    std::uint32_t tableCount = readU32(in);

    for (std::uint32_t t = 0; t < tableCount; ++t)
    {
        std::string name = readStr(in);

        Schema schema;
        std::uint32_t colCount = readU32(in);
        for (std::uint32_t c = 0; c < colCount; ++c)
        {
            Column col;
            col.name = readStr(in);
            std::uint32_t type = readU32(in);
            if (type > 2)
                throw StorageError("Файл повреждён: неизвестный тип столбца");
            col.type = static_cast<DataType>(type);
            col.primaryKey = readU32(in) != 0;
            col.notNull = readU32(in) != 0;
            schema.addColumn(std::move(col));
        }

        std::vector<std::string> idxCols;
        std::uint32_t idxCount = readU32(in);
        for (std::uint32_t i = 0; i < idxCount; ++i)
            idxCols.push_back(readStr(in));

        Table &table = loaded.createTable(name, schema);
        std::uint32_t rowCount = readU32(in);
        for (std::uint32_t r = 0; r < rowCount; ++r)
        {
            std::vector<Value> row;
            for (std::size_t c = 0; c < schema.size(); ++c)
                row.push_back(readValue(in, schema.at(c).type));
            table.insert(std::move(row));
        }
        for (const auto &c : idxCols)
            table.createIndex(c);
    }
    db = std::move(loaded);
}
// свой формат, при загрущке БД если файл поврежден, то ттекущая БД не сломается, если файл норм, то произойдет замена