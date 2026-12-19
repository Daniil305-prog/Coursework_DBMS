-- Базовый сценарий: таблица, данные, индекс, запросы, ошибки
-- Запуск: ./minidb demo.dat < examples/demo.sql   или в консоли: .read examples/demo.sql

CREATE TABLE students (id INT PRIMARY KEY, name TEXT, age INT, gpa DOUBLE);

INSERT INTO students VALUES (1, 'Алина', 19, 4.5);
INSERT INTO students VALUES (2, 'Егор', 20, 3.8);
INSERT INTO students VALUES (3, 'Дарья', 19, 4.9);
INSERT INTO students VALUES (4, 'Артём', 21, 3.2);
INSERT INTO students VALUES (2, 'Дубликат', 20, 3.0);   -- ошибка: ключ 2 уже есть

CREATE INDEX ON students (age);

SELECT * FROM students;

SELECT name, gpa
FROM students
WHERE age = 19
ORDER BY gpa DESC;

SELECT * FROM students
WHERE (age > 19 AND gpa < 4) OR name = 'Алина';

UPDATE students SET gpa = 5 WHERE id = 3;
DELETE FROM students WHERE age >= 21;

SELECT * FROM students WHERE age = 'abc';   -- ошибка типов
SELECT * FROM nope;                         -- ошибка: нет таблицы
SELEC * FROM students;                      -- ошибка синтаксиса

DESCRIBE students;
SHOW TABLES;
