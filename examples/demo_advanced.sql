-- NULL, JOIN, агрегаты, GROUP BY
-- Запуск: ./minidb adv.dat < examples/demo_advanced.sql   или в консоли: .read examples/demo_advanced.sql

CREATE TABLE departments (
    id    INT PRIMARY KEY,
    title TEXT NOT NULL
);

CREATE TABLE employees (
    id      INT PRIMARY KEY,
    name    TEXT NOT NULL,
    dept_id INT,
    salary  DOUBLE
);

INSERT INTO departments VALUES (1, 'Разработка');
INSERT INTO departments VALUES (2, 'Тестирование');
INSERT INTO departments VALUES (3, 'Дизайн');

INSERT INTO employees VALUES (1, 'Алина', 1, 120000);
INSERT INTO employees VALUES (2, 'Егор', 1, 100000);
INSERT INTO employees VALUES (3, 'Дарья', 2, 80000);
INSERT INTO employees VALUES (4, 'Артём', 2, NULL);
INSERT INTO employees VALUES (5, 'Кирилл', NULL, 90000);

/* ----- NULL ----- */
DESCRIBE employees;
SELECT * FROM employees WHERE salary IS NULL;
SELECT name FROM employees WHERE dept_id IS NOT NULL ORDER BY name;
SELECT * FROM employees WHERE dept_id = NULL;      -- ничего: сравнение с NULL не бывает истинным
INSERT INTO employees VALUES (6, NULL, 1, 1);      -- ошибка: name NOT NULL

/* ----- агрегаты ----- */
SELECT COUNT(*), COUNT(salary), SUM(salary), AVG(salary), MIN(salary), MAX(salary)
FROM employees;

/* ----- GROUP BY ----- */
SELECT dept_id, COUNT(*) AS cnt, AVG(salary) AS avg_salary
FROM employees
GROUP BY dept_id
ORDER BY cnt DESC;

SELECT name, COUNT(*) FROM employees GROUP BY dept_id;   -- ошибка: name вне GROUP BY

/* ----- JOIN ----- */
SELECT e.name, d.title
FROM employees e
JOIN departments d ON e.dept_id = d.id
ORDER BY e.name;

SELECT e.name, d.title
FROM employees e
LEFT JOIN departments d ON e.dept_id = d.id
ORDER BY e.name;

SELECT d.title, COUNT(e.id) AS staff, SUM(e.salary) AS total
FROM departments d
LEFT JOIN employees e ON d.id = e.dept_id
GROUP BY d.title
ORDER BY staff DESC;

SELECT * FROM employees e JOIN departments d ON e.dept_id = d.id
WHERE d.title = 'Разработка';

SELECT id FROM employees e JOIN departments d ON e.dept_id = d.id;   -- ошибка: id неоднозначен
