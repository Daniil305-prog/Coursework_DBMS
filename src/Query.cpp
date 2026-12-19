#include "Query.h"
#include "Exceptions.h"
#include <algorithm>
#include <map>
#include <set>

namespace {

// Промежуточное отношение: схема + строки. И обычная таблица, и результат JOIN
// представляются одинаково, поэтому WHERE работает с ними без изменений.
struct Relation {
    Schema schema;
    std::vector<Record> rows;
};

// Копия схемы, где все столбцы получают данный квалификатор (имя таблицы или алиас).
Schema qualifiedSchema(const Schema& src, const std::string& qualifier) {
    Schema out;
    for (const auto& c : src.columns()) {
        Column n = c;
        n.table = qualifier;
        n.primaryKey = false;  // в результате JOIN может быть несколько "ключей"
        n.notNull = false;
        out.addColumn(std::move(n));
    }
    return out;
}

Relation loadRelation(const Table& t, const std::string& alias,
                      const std::vector<std::size_t>* ids = nullptr) {
    Relation r;
    r.schema = qualifiedSchema(t.schema(), alias.empty() ? t.name() : alias);
    if (ids) {
        for (auto id : *ids) r.rows.push_back(t.row(id));
    } else {
        for (std::size_t i = 0; i < t.rowCount(); ++i) r.rows.push_back(t.row(i));
    }
    return r;
}

Record concat(const Record& a, const Record& b) {
    std::vector<Value> v;
    v.reserve(a.size() + b.size());
    for (std::size_t i = 0; i < a.size(); ++i) v.push_back(a[i]);
    for (std::size_t i = 0; i < b.size(); ++i) v.push_back(b[i]);
    return Record(std::move(v));
}

// Hash join по равенству: хеш-таблица строится по правой таблице,
// затем каждая строка левой ищет совпадения. NULL-ключи ни с чем не совпадают.
Relation joinRelations(const Relation& left, const Relation& right, const JoinClause& j) {
    // Алиасы не должны повторяться (для self-join нужны разные алиасы)
    std::set<std::string> used;
    for (const auto& c : left.schema.columns()) used.insert(c.table);
    for (const auto& c : right.schema.columns())
        if (used.count(c.table))
            throw DbError("Имя или алиас '" + c.table +
                          "' уже используется в запросе; задайте другой алиас");

    // Определяем, какая часть условия ON относится к какой таблице
    std::size_t li, ri;
    try {
        li = left.schema.indexOf(j.a.text());
        ri = right.schema.indexOf(j.b.text());
    } catch (const ColumnNotFoundError&) {
        li = left.schema.indexOf(j.b.text());
        ri = right.schema.indexOf(j.a.text());
    }

    std::map<Value, std::vector<std::size_t>> hash;
    for (std::size_t i = 0; i < right.rows.size(); ++i) {
        const Value& key = right.rows[i][ri];
        if (!key.isNull()) hash[key].push_back(i);
    }

    Relation out;
    for (const auto& c : left.schema.columns()) out.schema.addColumn(c);
    for (const auto& c : right.schema.columns()) out.schema.addColumn(c);

    const Record nulls{std::vector<Value>(right.schema.size())};  // все NULL

    for (const auto& lrow : left.rows) {
        const Value& key = lrow[li];
        bool matched = false;
        if (!key.isNull()) {
            auto it = hash.find(key);
            if (it != hash.end()) {
                matched = true;
                for (auto idx : it->second) out.rows.push_back(concat(lrow, right.rows[idx]));
            }
        }
        if (!matched && j.left) out.rows.push_back(concat(lrow, nulls));
    }
    return out;
}

// Описание одного столбца результата.
struct OutCol {
    std::string label;
    std::optional<AggFunc> func;
    bool star = false;                // COUNT(*)
    std::optional<std::size_t> src;   // индекс столбца в исходном отношении
};

struct SortKey {
    bool fromSource;   // брать значение из исходной строки (а не из результата)
    std::size_t index;
    bool descending;
};

}  // namespace

ResultSet executeSelect(const Database& db, const SelectStatement& stmt) {
    // ---------- FROM + JOIN ----------
    const Table& base = db.table(stmt.table);
    Relation rel;
    bool whereApplied = false;

    if (stmt.joins.empty() && stmt.alias.empty()) {
        // Быстрый путь: одна таблица, условие можно отдать таблице (она использует индекс)
        auto ids = base.findRows(stmt.where.get());
        rel = loadRelation(base, "", &ids);
        whereApplied = true;
    } else {
        rel = loadRelation(base, stmt.alias);
        for (const auto& j : stmt.joins)
            rel = joinRelations(rel, loadRelation(db.table(j.table), j.alias), j);
    }

    // ---------- WHERE ----------
    if (stmt.where && !whereApplied) {
        std::vector<Record> kept;
        for (auto& r : rel.rows)
            if (stmt.where->evaluate(rel.schema, r)) kept.push_back(std::move(r));
        rel.rows = std::move(kept);
    }

    // ---------- Список выходных столбцов ----------
    const bool hasJoins = !stmt.joins.empty();
    std::vector<OutCol> cols;
    for (const auto& item : stmt.items) {
        if (item.star && !item.func) {  // SELECT *
            for (std::size_t i = 0; i < rel.schema.size(); ++i) {
                const Column& c = rel.schema.at(i);
                cols.push_back({hasJoins ? c.table + "." + c.name : c.name, std::nullopt, false, i});
            }
            continue;
        }
        OutCol oc;
        oc.label = item.alias.empty() ? item.label() : item.alias;
        oc.func = item.func;
        oc.star = item.star;
        if (!item.star) oc.src = rel.schema.indexOf(item.column.text());
        cols.push_back(std::move(oc));
    }

    const bool grouped =
        !stmt.groupBy.empty() ||
        std::any_of(cols.begin(), cols.end(), [](const OutCol& c) { return c.func.has_value(); });

    std::vector<Record> out;
    std::vector<std::size_t> origin;  // для каждой выходной строки: номер исходной строки

    if (!grouped) {
        // ---------- Обычная проекция ----------
        for (std::size_t r = 0; r < rel.rows.size(); ++r) {
            std::vector<Value> v;
            for (const auto& c : cols) v.push_back(rel.rows[r][*c.src]);
            out.emplace_back(std::move(v));
            origin.push_back(r);
        }
    } else {
        // ---------- GROUP BY + агрегаты ----------
        std::vector<std::size_t> groupIdx;
        for (const auto& g : stmt.groupBy) groupIdx.push_back(rel.schema.indexOf(g.text()));

        for (const auto& c : cols) {
            if (!c.func && (!c.src || std::find(groupIdx.begin(), groupIdx.end(), *c.src) ==
                                          groupIdx.end()))
                throw DbError("Столбец '" + c.label +
                              "' должен входить в GROUP BY или использоваться внутри агрегата");
        }

        std::map<std::vector<Value>, std::vector<std::size_t>> groups;
        if (groupIdx.empty()) groups[std::vector<Value>{}];  // агрегат без GROUP BY: всегда ровно одна группа
        for (std::size_t r = 0; r < rel.rows.size(); ++r) {
            std::vector<Value> key;
            for (auto g : groupIdx) key.push_back(rel.rows[r][g]);
            groups[key].push_back(r);
        }

        for (const auto& [key, rowIds] : groups) {
            std::vector<Value> v;
            for (const auto& c : cols) {
                if (!c.func) {
                    v.push_back(rel.rows[rowIds.front()][*c.src]);
                    continue;
                }
                DataType argType = c.star ? DataType::Int : rel.schema.at(*c.src).type;
                auto agg = makeAggregator(*c.func, argType);
                for (auto r : rowIds)
                    agg->add(c.star ? Value::integer(1) : rel.rows[r][*c.src]);
                v.push_back(agg->result());
            }
            out.emplace_back(std::move(v));
            origin.push_back(rowIds.empty() ? 0 : rowIds.front());
        }
    }

    // ---------- ORDER BY ----------
    if (!stmt.orderBy.empty()) {
        std::vector<SortKey> keys;
        for (const auto& o : stmt.orderBy) {
            const SelectItem& it = o.item;
            std::optional<std::size_t> found;

            if (it.func) {
                std::optional<std::size_t> src;
                if (!it.star) src = rel.schema.indexOf(it.column.text());
                for (std::size_t i = 0; i < cols.size(); ++i)
                    if (cols[i].func == it.func && cols[i].star == it.star && cols[i].src == src)
                        found = i;
                if (!found)
                    throw DbError("ORDER BY: агрегат " + it.label() +
                                  " должен присутствовать в списке SELECT");
                keys.push_back({false, *found, o.descending});
                continue;
            }

            // 1) совпадение с именем или алиасом выходного столбца
            if (it.column.table.empty())
                for (std::size_t i = 0; i < cols.size(); ++i)
                    if (cols[i].label == it.column.name) { found = i; break; }
            if (found) { keys.push_back({false, *found, o.descending}); continue; }

            // 2) столбец исходной таблицы
            std::size_t s = rel.schema.indexOf(it.column.text());
            for (std::size_t i = 0; i < cols.size(); ++i)
                if (!cols[i].func && cols[i].src == s) { found = i; break; }
            if (found) keys.push_back({false, *found, o.descending});
            else if (!grouped) keys.push_back({true, s, o.descending});
            else throw DbError("ORDER BY: столбец '" + it.column.text() +
                               "' должен быть в списке SELECT или в GROUP BY");
        }

        std::vector<std::size_t> order(out.size());
        for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
        auto valueOf = [&](std::size_t row, const SortKey& k) -> const Value& {
            return k.fromSource ? rel.rows[origin[row]][k.index] : out[row][k.index];
        };
        std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
            for (const auto& k : keys) {
                int c = valueOf(a, k).compare(valueOf(b, k));
                if (c != 0) return k.descending ? c > 0 : c < 0;
            }
            return false;
        });

        std::vector<Record> sorted;
        sorted.reserve(out.size());
        for (auto i : order) sorted.push_back(std::move(out[i]));
        out = std::move(sorted);
    }

    ResultSet result;
    for (const auto& c : cols) result.columns.push_back(c.label);
    result.rows = std::move(out);
    return result;
}
