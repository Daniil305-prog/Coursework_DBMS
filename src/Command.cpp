#include "Command.h" //все навыки СУБД
#include <algorithm>

namespace
{

    // Длина строки в символах (а не байтах), чтобы кириллица не ломала выравнивание.
    std::size_t displayWidth(const std::string &s)
    {
        std::size_t n = 0;
        for (unsigned char c : s)
            if ((c & 0xC0) != 0x80)
                ++n;
        return n;
    }

    std::string pad(const std::string &s, std::size_t width)
    {
        return s + std::string(width - displayWidth(s), ' ');
    }

    std::string formatTable(const std::vector<std::string> &header,
                            const std::vector<std::vector<std::string>> &rows)
    {
        std::vector<std::size_t> w(header.size());
        for (std::size_t i = 0; i < header.size(); ++i)
            w[i] = displayWidth(header[i]);
        for (const auto &r : rows)
            for (std::size_t i = 0; i < r.size(); ++i)
                w[i] = std::max(w[i], displayWidth(r[i]));

        auto line = [&]
        {
            std::string s = "+";
            for (auto width : w)
                s += std::string(width + 2, '-') + "+";
            return s + "\n";
        };
        auto row = [&](const std::vector<std::string> &cells)
        {
            std::string s = "|";
            for (std::size_t i = 0; i < cells.size(); ++i)
                s += " " + pad(cells[i], w[i]) + " |";
            return s + "\n";
        };

        std::string out = line() + row(header) + line();
        for (const auto &r : rows)
            out += row(r);
        out += line();
        return out;
    }

} // namespace

std::string CreateTableCommand::execute(Database &db) const
{
    db.createTable(table_, schema_);
    return "Таблица '" + table_ + "' создана";
}

std::string DropTableCommand::execute(Database &db) const
{
    db.dropTable(table_);
    return "Таблица '" + table_ + "' удалена";
}

std::string CreateIndexCommand::execute(Database &db) const
{
    db.table(table_).createIndex(column_);
    return "Индекс по " + table_ + "(" + column_ + ") создан";
}

std::string InsertCommand::execute(Database &db) const
{
    db.table(table_).insert(values_);
    return "Добавлена 1 строка";
}

std::string SelectCommand::execute(Database &db) const
{
    ResultSet rs = query(db);
    std::vector<std::vector<std::string>> rows;
    for (const auto &r : rs.rows)
    {
        std::vector<std::string> cells;
        for (std::size_t i = 0; i < r.size(); ++i)
            cells.push_back(r[i].toString());
        rows.push_back(std::move(cells));
    }
    return formatTable(rs.columns, rows) + "Строк: " + std::to_string(rows.size());
}

std::string UpdateCommand::execute(Database &db) const
{
    std::size_t n = db.table(table_).update(assignments_, where_.get());
    return "Обновлено строк: " + std::to_string(n);
}

std::string DeleteCommand::execute(Database &db) const
{
    std::size_t n = db.table(table_).remove(where_.get());
    return "Удалено строк: " + std::to_string(n);
}

std::string ShowTablesCommand::execute(Database &db) const
{
    std::vector<std::vector<std::string>> rows;
    for (const auto &name : db.tableNames())
        rows.push_back({name, std::to_string(db.table(name).rowCount())});
    return formatTable({"table", "rows"}, rows) + "Таблиц: " + std::to_string(rows.size());
}

std::string DescribeCommand::execute(Database &db) const
{
    const Table &t = db.table(table_);
    auto indexed = t.indexedColumns();
    std::vector<std::vector<std::string>> rows;
    for (const auto &c : t.schema().columns())
    {
        bool hasIdx = std::find(indexed.begin(), indexed.end(), c.name) != indexed.end();
        rows.push_back({c.name, typeToString(c.type), c.primaryKey ? "PRIMARY KEY" : (c.notNull ? "NOT NULL" : ""),
                        hasIdx ? "indexed" : ""});
    }
    return formatTable({"column", "type", "key", "index"}, rows);
}
