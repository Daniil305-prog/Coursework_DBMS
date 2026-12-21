#pragma once
#include "Command.h"
#include <memory>
#include <string>

// Превращает текст запроса в объект Command.
//
// Поддерживаемый синтаксис:
//   CREATE TABLE t (id INT PRIMARY KEY, name TEXT NOT NULL, price DOUBLE)
//   DROP TABLE t
//   CREATE INDEX ON t (col)
//   INSERT INTO t VALUES (1, 'abc', NULL)
//   SELECT * | item, ... FROM t [alias]
//       [[INNER | LEFT [OUTER]] JOIN t2 [alias] ON a.x = b.y]...
//       [WHERE cond] [GROUP BY col, ...] [ORDER BY item [ASC|DESC], ...]
//     item: col | t.col | COUNT(*) | COUNT|SUM|AVG|MIN|MAX(col)  [AS alias]
//   UPDATE t SET a = 1, b = NULL [WHERE cond]
//   DELETE FROM t [WHERE cond]
//   SHOW TABLES
//   DESCRIBE t
// cond: сравнения (=, !=, <>, <, <=, >, >=), IS [NOT] NULL, AND, OR, скобки.
class Parser
{
public:
    std::unique_ptr<Command> parse(const std::string &query) const;
};
// метод рекурсивного спуска - видим селект, вызываем одну функцию, из неё другие