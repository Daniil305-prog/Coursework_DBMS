// Юнит-тесты MiniDB. Внешние библиотеки не нужны: ниже минимальный тестовый каркас.
#include "BinaryStorage.h"
#include "Command.h"
#include "Database.h"
#include "Exceptions.h"
#include "Lexer.h"
#include "Parser.h"
#include "Script.h"

#include <cmath>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <string>
#include <vector>

// windows.h подключаем последним, чтобы его имена не конфликтовали с нашими.
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

// ===================== Мини-фреймворк =====================
namespace {

struct TestCase { std::string name; std::function<void()> body; };

std::vector<TestCase>& registry() {
    static std::vector<TestCase> tests;
    return tests;
}

struct Registrar {
    Registrar(const std::string& name, std::function<void()> body) {
        registry().push_back({name, std::move(body)});
    }
};

struct CheckFailure { std::string message; };

}  // namespace

#define TEST(name)                                                  \
    static void test_##name();                                      \
    static Registrar registrar_##name(#name, test_##name);          \
    static void test_##name()

#define CHECK(cond)                                                                      \
    do {                                                                                 \
        if (!(cond))                                                                     \
            throw CheckFailure{std::string("CHECK(" #cond ") в строке ") +               \
                               std::to_string(__LINE__)};                                \
    } while (0)

#define CHECK_EQ(actual, expected)                                                       \
    do {                                                                                 \
        auto a_ = (actual);                                                              \
        auto e_ = (expected);                                                            \
        if (!(a_ == e_))                                                                 \
            throw CheckFailure{std::string("строка ") + std::to_string(__LINE__) +       \
                               ": ожидалось '" + toStr(e_) + "', получено '" +           \
                               toStr(a_) + "'"};                                         \
    } while (0)

#define CHECK_THROWS(expr, ExType)                                                       \
    do {                                                                                 \
        bool thrown_ = false;                                                            \
        try { expr; } catch (const ExType&) { thrown_ = true; }                          \
        if (!thrown_)                                                                    \
            throw CheckFailure{std::string("ожидалось исключение " #ExType               \
                                           " в строке ") + std::to_string(__LINE__)};    \
    } while (0)

namespace {
std::string toStr(const std::string& s) { return s; }
std::string toStr(const char* s) { return s; }
std::string toStr(std::size_t v) { return std::to_string(v); }

// ===================== Вспомогательные функции =====================

Parser parser;

// Выполнить любой запрос и вернуть текстовый ответ
std::string run(Database& db, const std::string& sql) {
    return parser.parse(sql)->execute(db);
}

// Выполнить SELECT и получить структурированный результат
ResultSet select(Database& db, const std::string& sql) {
    auto cmd = parser.parse(sql);
    auto* sel = dynamic_cast<SelectCommand*>(cmd.get());
    if (!sel) throw CheckFailure{"это не SELECT: " + sql};
    return sel->query(db);
}

// Ячейка результата как строка
std::string cell(const ResultSet& rs, std::size_t row, std::size_t col) {
    return rs.rows.at(row)[col].toString();
}

// БД с отделами и сотрудниками для тестов JOIN и агрегатов
Database makeCompanyDb() {
    Database db;
    run(db, "CREATE TABLE departments (id INT PRIMARY KEY, title TEXT NOT NULL)");
    run(db, "CREATE TABLE employees (id INT PRIMARY KEY, name TEXT NOT NULL, "
            "dept_id INT, salary DOUBLE)");
    run(db, "INSERT INTO departments VALUES (1, 'Dev')");
    run(db, "INSERT INTO departments VALUES (2, 'QA')");
    run(db, "INSERT INTO departments VALUES (3, 'Design')");
    run(db, "INSERT INTO employees VALUES (1, 'Alina', 1, 120000)");
    run(db, "INSERT INTO employees VALUES (2, 'Egor', 1, 100000)");
    run(db, "INSERT INTO employees VALUES (3, 'Darya', 2, 80000)");
    run(db, "INSERT INTO employees VALUES (4, 'Artem', 2, NULL)");
    run(db, "INSERT INTO employees VALUES (5, 'Kirill', NULL, 90000)");
    return db;
}

}  // namespace

// ===================== Value =====================

TEST(value_compare_numbers_and_text) {
    CHECK(Value::integer(1).compare(Value::integer(2)) < 0);
    CHECK(Value::integer(2).compare(Value::real(2.0)) == 0);
    CHECK(Value::real(2.5).compare(Value::integer(2)) > 0);
    CHECK(Value::text("a").compare(Value::text("b")) < 0);
    CHECK_THROWS(Value::integer(1).compare(Value::text("1")), TypeMismatchError);
}

TEST(value_null_behaviour) {
    CHECK(Value::null().isNull());
    CHECK(!Value::integer(0).isNull());
    CHECK_EQ(Value::null().toString(), "NULL");
    CHECK(Value::null().compare(Value::null()) == 0);
    CHECK(Value::null().compare(Value::integer(-5)) < 0);   // NULL меньше всего
    CHECK(Value::text("x").compare(Value::null()) > 0);
    CHECK(Value::null().castTo(DataType::Int).isNull());
    CHECK_THROWS(Value::null().type(), TypeMismatchError);
}

TEST(value_cast) {
    CHECK(Value::integer(3).castTo(DataType::Double).type() == DataType::Double);
    CHECK_THROWS(Value::real(3.5).castTo(DataType::Int), TypeMismatchError);
    CHECK_THROWS(Value::text("a").castTo(DataType::Int), TypeMismatchError);
}

// ===================== Lexer / Parser =====================

TEST(lexer_basic_tokens) {
    auto t = Lexer("SELECT a.b, 'it''s', -3.5 FROM t;").tokenize();
    CHECK_EQ(t[0].text, "SELECT");
    CHECK_EQ(t[1].text, "a");
    CHECK_EQ(t[2].text, ".");
    CHECK_EQ(t[3].text, "b");
    CHECK_EQ(t[5].text, "it's");                 // '' внутри строки = одна кавычка
    CHECK(t[7].type == TokenType::Real);
    CHECK_EQ(t[7].text, "-3.5");
    CHECK(t.back().type == TokenType::End);
}

TEST(lexer_errors) {
    CHECK_THROWS(Lexer("SELECT 'abc").tokenize(), SyntaxError);
    CHECK_THROWS(Lexer("SELECT #").tokenize(), SyntaxError);
}

TEST(parser_syntax_errors) {
    Database db;
    CHECK_THROWS(parser.parse(""), SyntaxError);
    CHECK_THROWS(parser.parse("SELEC * FROM t"), SyntaxError);
    CHECK_THROWS(parser.parse("SELECT * t"), SyntaxError);
    CHECK_THROWS(parser.parse("SELECT * FROM t WHERE"), SyntaxError);
    CHECK_THROWS(parser.parse("SELECT * FROM t extra extra"), SyntaxError);
    CHECK_THROWS(parser.parse("CREATE TABLE t (a BLOB)"), SyntaxError);
    CHECK_THROWS(parser.parse("SELECT SUM(*) FROM t"), SyntaxError);
    CHECK_THROWS(parser.parse("SELECT FOO(a) FROM t"), SyntaxError);
}

// ===================== Таблицы и ограничения =====================

TEST(create_insert_select_roundtrip) {
    Database db;
    run(db, "CREATE TABLE t (id INT PRIMARY KEY, name TEXT, price DOUBLE)");
    run(db, "INSERT INTO t VALUES (1, 'a', 2.5)");
    run(db, "INSERT INTO t VALUES (2, 'b', 3)");   // INT -> DOUBLE
    auto rs = select(db, "SELECT * FROM t");
    CHECK_EQ(rs.rows.size(), std::size_t{2});
    CHECK_EQ(cell(rs, 1, 2), "3");
    CHECK_EQ(rs.columns[1], "name");
}

TEST(primary_key_must_be_unique) {
    Database db;
    run(db, "CREATE TABLE t (id INT PRIMARY KEY, v TEXT)");
    run(db, "INSERT INTO t VALUES (1, 'a')");
    CHECK_THROWS(run(db, "INSERT INTO t VALUES (1, 'b')"), ConstraintError);
    CHECK_EQ(db.table("t").rowCount(), std::size_t{1});
}

TEST(not_null_constraint) {
    Database db;
    run(db, "CREATE TABLE t (id INT PRIMARY KEY, name TEXT NOT NULL, note TEXT)");
    run(db, "INSERT INTO t VALUES (1, 'a', NULL)");               // note можно NULL
    CHECK_THROWS(run(db, "INSERT INTO t VALUES (2, NULL, 'x')"), ConstraintError);
    CHECK_THROWS(run(db, "INSERT INTO t VALUES (NULL, 'x', 'y')"), ConstraintError);  // PK
    CHECK_THROWS(run(db, "UPDATE t SET name = NULL WHERE id = 1"), ConstraintError);
    CHECK_EQ(db.table("t").rowCount(), std::size_t{1});
}

TEST(insert_validates_shape_and_types) {
    Database db;
    run(db, "CREATE TABLE t (id INT, name TEXT)");
    CHECK_THROWS(run(db, "INSERT INTO t VALUES (1)"), DbError);
    CHECK_THROWS(run(db, "INSERT INTO t VALUES ('x', 'y')"), TypeMismatchError);
    CHECK_THROWS(run(db, "INSERT INTO nope VALUES (1)"), TableNotFoundError);
}

TEST(duplicate_table_and_column) {
    Database db;
    run(db, "CREATE TABLE t (id INT)");
    CHECK_THROWS(run(db, "CREATE TABLE t (id INT)"), TableExistsError);
    CHECK_THROWS(run(db, "CREATE TABLE u (a INT, a TEXT)"), DbError);
    CHECK_THROWS(run(db, "CREATE TABLE v (a INT PRIMARY KEY, b INT PRIMARY KEY)"), DbError);
}

TEST(drop_table) {
    Database db;
    run(db, "CREATE TABLE t (id INT)");
    run(db, "DROP TABLE t");
    CHECK(!db.hasTable("t"));
    CHECK_THROWS(run(db, "DROP TABLE t"), TableNotFoundError);
}

TEST(update_and_delete) {
    Database db;
    run(db, "CREATE TABLE t (id INT PRIMARY KEY, v INT)");
    for (int i = 1; i <= 5; ++i)
        run(db, "INSERT INTO t VALUES (" + std::to_string(i) + ", " + std::to_string(i * 10) + ")");
    CHECK_EQ(run(db, "UPDATE t SET v = 0 WHERE id >= 4"), "Обновлено строк: 2");
    CHECK_EQ(select(db, "SELECT * FROM t WHERE v = 0").rows.size(), std::size_t{2});
    CHECK_EQ(run(db, "DELETE FROM t WHERE id < 3"), "Удалено строк: 2");
    CHECK_EQ(db.table("t").rowCount(), std::size_t{3});
    CHECK_EQ(run(db, "DELETE FROM t"), "Удалено строк: 3");
}

TEST(update_primary_key_collision_is_atomic) {
    Database db;
    run(db, "CREATE TABLE t (id INT PRIMARY KEY, v INT)");
    run(db, "INSERT INTO t VALUES (1, 10)");
    run(db, "INSERT INTO t VALUES (2, 20)");
    CHECK_THROWS(run(db, "UPDATE t SET id = 1 WHERE id = 2"), ConstraintError);
    auto rs = select(db, "SELECT id FROM t ORDER BY id");   // ничего не изменилось
    CHECK_EQ(cell(rs, 0, 0), "1");
    CHECK_EQ(cell(rs, 1, 0), "2");
}

// ===================== WHERE / NULL =====================

TEST(where_and_or_parentheses) {
    Database db;
    run(db, "CREATE TABLE t (id INT PRIMARY KEY, a INT, b INT)");
    run(db, "INSERT INTO t VALUES (1, 1, 1)");
    run(db, "INSERT INTO t VALUES (2, 1, 2)");
    run(db, "INSERT INTO t VALUES (3, 2, 1)");
    run(db, "INSERT INTO t VALUES (4, 2, 2)");
    // AND сильнее OR: a=1 OR (a=2 AND b=2)  -> id 1,2,4
    CHECK_EQ(select(db, "SELECT id FROM t WHERE a = 1 OR a = 2 AND b = 2").rows.size(),
             std::size_t{3});
    // со скобками: (a=1 OR a=2) AND b=2 -> id 2,4
    CHECK_EQ(select(db, "SELECT id FROM t WHERE (a = 1 OR a = 2) AND b = 2").rows.size(),
             std::size_t{2});
    CHECK_EQ(select(db, "SELECT id FROM t WHERE a <> 1").rows.size(), std::size_t{2});
}

TEST(null_comparisons_are_never_true) {
    Database db;
    run(db, "CREATE TABLE t (id INT PRIMARY KEY, v INT)");
    run(db, "INSERT INTO t VALUES (1, NULL)");
    run(db, "INSERT INTO t VALUES (2, 5)");
    CHECK_EQ(select(db, "SELECT * FROM t WHERE v = NULL").rows.size(), std::size_t{0});
    CHECK_EQ(select(db, "SELECT * FROM t WHERE v != 5").rows.size(), std::size_t{0});
    CHECK_EQ(select(db, "SELECT * FROM t WHERE v < 100").rows.size(), std::size_t{1});
    CHECK_EQ(select(db, "SELECT * FROM t WHERE v IS NULL").rows.size(), std::size_t{1});
    CHECK_EQ(select(db, "SELECT * FROM t WHERE v IS NOT NULL").rows.size(), std::size_t{1});
}

TEST(null_with_index_lookup) {
    Database db;
    run(db, "CREATE TABLE t (id INT PRIMARY KEY, v INT)");
    run(db, "INSERT INTO t VALUES (1, NULL)");
    run(db, "INSERT INTO t VALUES (2, 7)");
    run(db, "CREATE INDEX ON t (v)");
    CHECK_EQ(select(db, "SELECT * FROM t WHERE v = NULL").rows.size(), std::size_t{0});
    CHECK_EQ(select(db, "SELECT * FROM t WHERE v = 7").rows.size(), std::size_t{1});
}

TEST(nulls_sort_first_ascending) {
    Database db;
    run(db, "CREATE TABLE t (id INT PRIMARY KEY, v INT)");
    run(db, "INSERT INTO t VALUES (1, 5)");
    run(db, "INSERT INTO t VALUES (2, NULL)");
    run(db, "INSERT INTO t VALUES (3, 1)");
    auto asc = select(db, "SELECT id FROM t ORDER BY v");
    CHECK_EQ(cell(asc, 0, 0), "2");
    CHECK_EQ(cell(asc, 2, 0), "1");
    auto desc = select(db, "SELECT id FROM t ORDER BY v DESC");
    CHECK_EQ(cell(desc, 0, 0), "1");
    CHECK_EQ(cell(desc, 2, 0), "2");
}

TEST(update_set_null) {
    Database db;
    run(db, "CREATE TABLE t (id INT PRIMARY KEY, v INT)");
    run(db, "INSERT INTO t VALUES (1, 5)");
    run(db, "UPDATE t SET v = NULL WHERE id = 1");
    CHECK_EQ(select(db, "SELECT * FROM t WHERE v IS NULL").rows.size(), std::size_t{1});
}

// ===================== Индексы =====================

TEST(index_gives_same_result_as_scan) {
    Database db;
    run(db, "CREATE TABLE t (id INT PRIMARY KEY, grp INT)");
    for (int i = 0; i < 50; ++i)
        run(db, "INSERT INTO t VALUES (" + std::to_string(i) + ", " + std::to_string(i % 5) + ")");
    auto before = select(db, "SELECT id FROM t WHERE grp = 3").rows.size();
    run(db, "CREATE INDEX ON t (grp)");
    CHECK_EQ(select(db, "SELECT id FROM t WHERE grp = 3").rows.size(), before);
    run(db, "DELETE FROM t WHERE id < 10");   // индекс должен перестроиться
    CHECK_EQ(select(db, "SELECT id FROM t WHERE grp = 3").rows.size(), std::size_t{8});
    CHECK_THROWS(run(db, "CREATE INDEX ON t (nope)"), ColumnNotFoundError);
}

// ===================== ORDER BY =====================

TEST(order_by_multiple_keys_and_hidden_column) {
    Database db;
    run(db, "CREATE TABLE t (id INT PRIMARY KEY, grp INT, name TEXT)");
    run(db, "INSERT INTO t VALUES (1, 2, 'b')");
    run(db, "INSERT INTO t VALUES (2, 1, 'z')");
    run(db, "INSERT INTO t VALUES (3, 2, 'a')");
    run(db, "INSERT INTO t VALUES (4, 1, 'c')");
    auto rs = select(db, "SELECT name FROM t ORDER BY grp, name DESC");
    CHECK_EQ(cell(rs, 0, 0), "z");   // grp=1: z, c
    CHECK_EQ(cell(rs, 1, 0), "c");
    CHECK_EQ(cell(rs, 2, 0), "b");   // grp=2: b, a
    CHECK_EQ(cell(rs, 3, 0), "a");   // сортировка по grp, которого нет в SELECT
}

// ===================== Агрегаты и GROUP BY =====================

TEST(aggregates_ignore_nulls) {
    Database db = makeCompanyDb();
    auto rs = select(db, "SELECT COUNT(*), COUNT(salary), SUM(salary), AVG(salary), "
                         "MIN(salary), MAX(salary) FROM employees");
    CHECK_EQ(rs.rows.size(), std::size_t{1});
    CHECK_EQ(cell(rs, 0, 0), "5");
    CHECK_EQ(cell(rs, 0, 1), "4");
    CHECK_EQ(cell(rs, 0, 2), "390000");
    CHECK_EQ(cell(rs, 0, 3), "97500");
    CHECK_EQ(cell(rs, 0, 4), "80000");
    CHECK_EQ(cell(rs, 0, 5), "120000");
}

TEST(aggregates_on_empty_table) {
    Database db;
    run(db, "CREATE TABLE t (id INT, v INT)");
    auto rs = select(db, "SELECT COUNT(*), SUM(v), AVG(v), MIN(v), MAX(v) FROM t");
    CHECK_EQ(rs.rows.size(), std::size_t{1});          // одна строка даже без данных
    CHECK_EQ(cell(rs, 0, 0), "0");
    CHECK(rs.rows[0][1].isNull());
    CHECK(rs.rows[0][2].isNull());
    CHECK(rs.rows[0][3].isNull());
    CHECK(rs.rows[0][4].isNull());
    // а с GROUP BY на пустой таблице групп нет
    CHECK_EQ(select(db, "SELECT id, COUNT(*) FROM t GROUP BY id").rows.size(), std::size_t{0});
}

TEST(sum_of_int_stays_int_and_min_max_on_text) {
    Database db;
    run(db, "CREATE TABLE t (n INT, s TEXT)");
    run(db, "INSERT INTO t VALUES (1, 'pear')");
    run(db, "INSERT INTO t VALUES (2, 'apple')");
    auto rs = select(db, "SELECT SUM(n), MIN(s), MAX(s) FROM t");
    CHECK(rs.rows[0][0].type() == DataType::Int);
    CHECK_EQ(cell(rs, 0, 1), "apple");
    CHECK_EQ(cell(rs, 0, 2), "pear");
    CHECK_THROWS(select(db, "SELECT SUM(s) FROM t"), TypeMismatchError);
    CHECK_THROWS(select(db, "SELECT AVG(s) FROM t"), TypeMismatchError);
}

TEST(group_by_with_null_group_and_alias_order) {
    Database db = makeCompanyDb();
    auto rs = select(db, "SELECT dept_id, COUNT(*) AS cnt, AVG(salary) AS avg_s "
                         "FROM employees GROUP BY dept_id ORDER BY cnt DESC, dept_id");
    CHECK_EQ(rs.columns[1], "cnt");
    CHECK_EQ(rs.rows.size(), std::size_t{3});          // dept 1, dept 2, и группа NULL
    CHECK_EQ(cell(rs, 0, 1), "2");
    CHECK(rs.rows[2][0].toString() == "1" || rs.rows[2][0].isNull());
    // средняя зарплата отдела 2 считается только по известным значениям (80000)
    for (const auto& r : rs.rows)
        if (r[0].toString() == "2") CHECK_EQ(r[2].toString(), "80000");
}

TEST(order_by_aggregate_without_alias) {
    Database db = makeCompanyDb();
    auto rs = select(db, "SELECT dept_id, COUNT(*) FROM employees GROUP BY dept_id "
                         "ORDER BY COUNT(*), dept_id DESC");
    CHECK_EQ(cell(rs, 0, 1), "1");
    CHECK_THROWS(select(db, "SELECT dept_id FROM employees GROUP BY dept_id ORDER BY COUNT(*)"),
                 DbError);
}

TEST(group_by_validation) {
    Database db = makeCompanyDb();
    CHECK_THROWS(select(db, "SELECT name, COUNT(*) FROM employees GROUP BY dept_id"), DbError);
    CHECK_THROWS(select(db, "SELECT name, COUNT(*) FROM employees"), DbError);
    CHECK_THROWS(select(db, "SELECT * FROM employees GROUP BY dept_id"), DbError);
}

TEST(where_applies_before_grouping) {
    Database db = makeCompanyDb();
    auto rs = select(db, "SELECT COUNT(*) FROM employees WHERE dept_id = 1");
    CHECK_EQ(cell(rs, 0, 0), "2");
}

// ===================== JOIN =====================

TEST(inner_join) {
    Database db = makeCompanyDb();
    auto rs = select(db, "SELECT e.name, d.title FROM employees e "
                         "JOIN departments d ON e.dept_id = d.id ORDER BY e.name");
    CHECK_EQ(rs.rows.size(), std::size_t{4});          // Kirill без отдела пропал
    CHECK_EQ(cell(rs, 0, 0), "Alina");
    CHECK_EQ(cell(rs, 0, 1), "Dev");
    CHECK_EQ(rs.columns[0], "e.name");
}

TEST(left_join_keeps_unmatched_rows) {
    Database db = makeCompanyDb();
    auto rs = select(db, "SELECT e.name, d.title FROM employees e "
                         "LEFT JOIN departments d ON e.dept_id = d.id ORDER BY e.name");
    CHECK_EQ(rs.rows.size(), std::size_t{5});
    CHECK_EQ(cell(rs, 4, 0), "Kirill");
    CHECK(rs.rows[4][1].isNull());
}

TEST(join_condition_order_does_not_matter) {
    Database db = makeCompanyDb();
    auto a = select(db, "SELECT e.id FROM employees e JOIN departments d ON e.dept_id = d.id");
    auto b = select(db, "SELECT e.id FROM employees e JOIN departments d ON d.id = e.dept_id");
    CHECK_EQ(a.rows.size(), b.rows.size());
}

TEST(join_without_aliases_uses_table_names) {
    Database db = makeCompanyDb();
    auto rs = select(db, "SELECT employees.name, departments.title FROM employees "
                         "JOIN departments ON employees.dept_id = departments.id");
    CHECK_EQ(rs.rows.size(), std::size_t{4});
}

TEST(join_with_where_and_star) {
    Database db = makeCompanyDb();
    auto rs = select(db, "SELECT * FROM employees e JOIN departments d ON e.dept_id = d.id "
                         "WHERE d.title = 'Dev'");
    CHECK_EQ(rs.rows.size(), std::size_t{2});
    CHECK_EQ(rs.columns.size(), std::size_t{6});
    CHECK_EQ(rs.columns[0], "e.id");
    CHECK_EQ(rs.columns[4], "d.id");
}

TEST(left_join_with_group_by_counts_zero_for_empty_department) {
    Database db = makeCompanyDb();
    auto rs = select(db, "SELECT d.title, COUNT(e.id) AS staff, SUM(e.salary) AS total "
                         "FROM departments d LEFT JOIN employees e ON d.id = e.dept_id "
                         "GROUP BY d.title ORDER BY staff DESC, d.title");
    CHECK_EQ(rs.rows.size(), std::size_t{3});
    CHECK_EQ(cell(rs, 0, 0), "Dev");
    CHECK_EQ(cell(rs, 0, 2), "220000");
    CHECK_EQ(cell(rs, 2, 0), "Design");
    CHECK_EQ(cell(rs, 2, 1), "0");                     // COUNT не считает NULL
    CHECK(rs.rows[2][2].isNull());                     // SUM по пустому набору = NULL
}

TEST(self_join_with_aliases) {
    Database db = makeCompanyDb();
    // коллеги Alina: все сотрудники того же отдела (включая её саму)
    auto rs = select(db, "SELECT a.name, b.name FROM employees a "
                         "JOIN employees b ON a.dept_id = b.dept_id "
                         "WHERE a.name = 'Alina' ORDER BY b.name");
    CHECK_EQ(rs.rows.size(), std::size_t{2});
    CHECK_EQ(cell(rs, 0, 1), "Alina");
    CHECK_EQ(cell(rs, 1, 1), "Egor");
}

TEST(join_errors) {
    Database db = makeCompanyDb();
    // неоднозначный столбец id
    CHECK_THROWS(select(db, "SELECT id FROM employees e JOIN departments d ON e.dept_id = d.id"),
                 DbError);
    // одинаковые алиасы
    CHECK_THROWS(select(db, "SELECT * FROM employees e JOIN departments e ON e.dept_id = e.id"),
                 DbError);
    // self-join без алиасов
    CHECK_THROWS(select(db, "SELECT * FROM employees JOIN employees ON employees.id = employees.id"),
                 DbError);
    // неизвестная таблица / столбец
    CHECK_THROWS(select(db, "SELECT * FROM employees e JOIN nope n ON e.id = n.id"),
                 TableNotFoundError);
    CHECK_THROWS(select(db, "SELECT * FROM employees e JOIN departments d ON e.zzz = d.id"),
                 ColumnNotFoundError);
    // сравнение несовместимых типов в ON
    CHECK_THROWS(select(db, "SELECT * FROM employees e JOIN departments d ON e.name = d.id"),
                 TypeMismatchError);
}

TEST(null_join_keys_do_not_match) {
    Database db;
    run(db, "CREATE TABLE a (id INT PRIMARY KEY, k INT)");
    run(db, "CREATE TABLE b (id INT PRIMARY KEY, k INT)");
    run(db, "INSERT INTO a VALUES (1, NULL)");
    run(db, "INSERT INTO b VALUES (1, NULL)");
    CHECK_EQ(select(db, "SELECT * FROM a JOIN b ON a.k = b.k").rows.size(), std::size_t{0});
    CHECK_EQ(select(db, "SELECT * FROM a LEFT JOIN b ON a.k = b.k").rows.size(), std::size_t{1});
}

TEST(three_table_join) {
    Database db = makeCompanyDb();
    run(db, "CREATE TABLE projects (id INT PRIMARY KEY, dept_id INT, title TEXT)");
    run(db, "INSERT INTO projects VALUES (1, 1, 'Compiler')");
    run(db, "INSERT INTO projects VALUES (2, 2, 'Autotests')");
    auto rs = select(db, "SELECT e.name, d.title, p.title FROM employees e "
                         "JOIN departments d ON e.dept_id = d.id "
                         "JOIN projects p ON p.dept_id = d.id WHERE e.name = 'Egor'");
    CHECK_EQ(rs.rows.size(), std::size_t{1});
    CHECK_EQ(cell(rs, 0, 2), "Compiler");
}

// ===================== Хранилище =====================

TEST(storage_roundtrip_with_nulls_and_indexes) {
    namespace fs = std::filesystem;
    auto path = (fs::temp_directory_path() / "minidb_test_roundtrip.dat").string();

    Database original = makeCompanyDb();
    run(original, "CREATE INDEX ON employees (dept_id)");

    BinaryStorage storage;
    IDbStorage& iface = storage;
    iface.save(original, path);

    Database loaded;
    iface.load(loaded, path);
    CHECK_EQ(loaded.tableNames().size(), std::size_t{2});
    CHECK_EQ(loaded.table("employees").rowCount(), std::size_t{5});

    auto rs = select(loaded, "SELECT * FROM employees WHERE salary IS NULL");
    CHECK_EQ(rs.rows.size(), std::size_t{1});
    CHECK_EQ(cell(rs, 0, 1), "Artem");
    CHECK(loaded.table("employees").schema().at(1).notNull);          // NOT NULL сохранился
    CHECK_THROWS(run(loaded, "INSERT INTO employees VALUES (9, NULL, 1, 1)"), ConstraintError);

    auto idx = loaded.table("employees").indexedColumns();
    CHECK(std::find(idx.begin(), idx.end(), "dept_id") != idx.end()); // индекс восстановлен
    fs::remove(path);
}

TEST(storage_rejects_bad_files) {
    namespace fs = std::filesystem;
    BinaryStorage storage;
    Database db;
    CHECK_THROWS(storage.load(db, "/definitely/not/here.dat"), StorageError);

    auto path = (fs::temp_directory_path() / "minidb_test_garbage.dat").string();
    {
        std::ofstream f(path, std::ios::binary);
        f << "this is not a database";
    }
    CHECK_THROWS(storage.load(db, path), StorageError);

    // Обрезанный файл: сохраняем нормальную БД и отрезаем хвост
    Database original = makeCompanyDb();
    storage.save(original, path);
    auto size = fs::file_size(path);
    fs::resize_file(path, size / 2);
    CHECK_THROWS(storage.load(db, path), StorageError);
    fs::remove(path);
}

TEST(failed_load_keeps_current_database) {
    namespace fs = std::filesystem;
    auto path = (fs::temp_directory_path() / "minidb_test_keep.dat").string();
    BinaryStorage storage;
    Database good = makeCompanyDb();
    storage.save(good, path);
    fs::resize_file(path, fs::file_size(path) / 2);

    Database db = makeCompanyDb();
    CHECK_THROWS(storage.load(db, path), StorageError);
    CHECK_EQ(db.table("employees").rowCount(), std::size_t{5});       // БД не пострадала
    fs::remove(path);
}

// ===================== Прочие команды =====================

TEST(show_tables_and_describe) {
    Database db = makeCompanyDb();
    auto out = run(db, "SHOW TABLES");
    CHECK(out.find("employees") != std::string::npos);
    CHECK(out.find("departments") != std::string::npos);
    auto d = run(db, "DESCRIBE employees");
    CHECK(d.find("PRIMARY KEY") != std::string::npos);
    CHECK(d.find("NOT NULL") != std::string::npos);
    CHECK_THROWS(run(db, "DESCRIBE nope"), TableNotFoundError);
}

// ===================== Разбиение скриптов =====================

TEST(split_multiple_statements_and_multiline) {
    auto r = splitStatements("SELECT *\n  FROM t;\nDELETE FROM t;  \n");
    CHECK_EQ(r.statements.size(), std::size_t{2});
    CHECK_EQ(r.statements[0], "SELECT *\n  FROM t");
    CHECK_EQ(r.statements[1], "DELETE FROM t");
    CHECK_EQ(r.pending, "");
}

TEST(split_semicolon_inside_string_and_escaped_quote) {
    auto r = splitStatements("INSERT INTO t VALUES ('a;b', 'it''s; ok'); SELECT 1;");
    CHECK_EQ(r.statements.size(), std::size_t{2});
    CHECK_EQ(r.statements[0], "INSERT INTO t VALUES ('a;b', 'it''s; ok')");
}

TEST(split_ignores_comments) {
    auto r = splitStatements("-- comment; with semicolon\nSELECT 1; /* a; b */ SELECT 2; -- tail");
    CHECK_EQ(r.statements.size(), std::size_t{2});
    CHECK_EQ(r.statements[0], "SELECT 1");
    CHECK_EQ(r.statements[1], "SELECT 2");
    CHECK_EQ(r.pending, "");
}

TEST(split_keeps_unfinished_statement_pending) {
    auto r = splitStatements("SELECT 1; SELECT *\nFROM t");
    CHECK_EQ(r.statements.size(), std::size_t{1});
    CHECK_EQ(trimString(r.pending), "SELECT *\nFROM t");

    auto open = splitStatements("INSERT INTO t VALUES ('abc");      // незакрытая строка
    CHECK_EQ(open.statements.size(), std::size_t{0});
    CHECK(!open.pending.empty());

    auto block = splitStatements("SELECT 1 /* не закрыт");
    CHECK(!block.pending.empty());

    auto empty = splitStatements("  \n -- только комментарий\n");
    CHECK_EQ(empty.statements.size(), std::size_t{0});
    CHECK_EQ(empty.pending, "");
}

TEST(split_incremental_input_like_console) {
    std::string buffer;
    std::vector<std::string> executed;
    for (std::string line : {"SELECT *", "FROM t", "WHERE id = 1;", "DROP TABLE t;"}) {
        buffer += line + "\n";
        auto r = splitStatements(buffer);
        for (auto& st : r.statements) executed.push_back(st);
        buffer = r.pending;
    }
    CHECK_EQ(executed.size(), std::size_t{2});
    CHECK_EQ(executed[0], "SELECT *\nFROM t\nWHERE id = 1");
    CHECK_EQ(buffer, "");
}

TEST(multiline_statement_executes) {
    Database db;
    for (const auto& st : splitStatements(
             "CREATE TABLE t (\n  id INT PRIMARY KEY,\n  name TEXT\n);\n"
             "INSERT INTO t VALUES (1,\n 'a');").statements)
        run(db, st);
    CHECK_EQ(db.table("t").rowCount(), std::size_t{1});
}

// ===================== Запуск =====================

int main() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);  // чтобы кириллица выводилась нормально
#endif
    int failed = 0;
    for (const auto& t : registry()) {
        try {
            t.body();
            std::cout << "[ OK ] " << t.name << "\n";
        } catch (const CheckFailure& f) {
            ++failed;
            std::cout << "[FAIL] " << t.name << ": " << f.message << "\n";
        } catch (const std::exception& e) {
            ++failed;
            std::cout << "[FAIL] " << t.name << ": неожиданное исключение: " << e.what() << "\n";
        }
    }
    std::cout << "\nТестов: " << registry().size() << ", провалено: " << failed << "\n";
    return failed == 0 ? 0 : 1;
}
