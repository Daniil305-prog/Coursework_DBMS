#include "Parser.h"
#include "Exceptions.h"
#include "Lexer.h"
#include <algorithm>
#include <cctype>
#include <set>

namespace {

std::string upper(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}

// Обёртка над списком токенов с удобными методами для разбора.
class TokenStream {
public:
    explicit TokenStream(std::vector<Token> tokens) : tokens_(std::move(tokens)) {}

    const Token& peek() const { return tokens_[pos_]; }
    const Token& peekAt(std::size_t offset) const {
        return tokens_[std::min(pos_ + offset, tokens_.size() - 1)];
    }
    bool atEnd() const { return peek().type == TokenType::End; }

    Token next() {
        Token t = tokens_[pos_];
        if (pos_ + 1 < tokens_.size()) ++pos_;
        return t;
    }

    bool isKeyword(const std::string& kw) const {
        return peek().type == TokenType::Identifier && upper(peek().text) == kw;
    }
    bool acceptKeyword(const std::string& kw) {
        if (!isKeyword(kw)) return false;
        next();
        return true;
    }
    void expectKeyword(const std::string& kw) {
        if (!acceptKeyword(kw)) fail("'" + kw + "'");
    }

    bool isSymbol(const std::string& s) const {
        return peek().type == TokenType::Symbol && peek().text == s;
    }
    bool acceptSymbol(const std::string& s) {
        if (!isSymbol(s)) return false;
        next();
        return true;
    }
    void expectSymbol(const std::string& s) {
        if (!acceptSymbol(s)) fail("'" + s + "'");
    }

    std::string expectIdentifier(const std::string& what) {
        if (peek().type != TokenType::Identifier) fail(what);
        return next().text;
    }

    [[noreturn]] void fail(const std::string& expected) const {
        std::string found = atEnd() ? "конец запроса" : "'" + peek().text + "'";
        throw SyntaxError("Ожидалось " + expected + ", найдено " + found);
    }

private:
    std::vector<Token> tokens_;
    std::size_t pos_ = 0;
};

// ---------- Значения и условия ----------

Value parseLiteral(TokenStream& ts) {
    if (ts.acceptKeyword("NULL")) return Value::null();
    const Token& t = ts.peek();
    try {
        switch (t.type) {
            case TokenType::Integer: return Value::integer(std::stoll(ts.next().text));
            case TokenType::Real: return Value::real(std::stod(ts.next().text));
            case TokenType::String: return Value::text(ts.next().text);
            default: break;
        }
    } catch (const std::out_of_range&) {
        throw SyntaxError("Число слишком большое: " + t.text);
    }
    ts.fail("значение (число, строка или NULL)");
}

// name или table.name
ColumnRef parseColumnRef(TokenStream& ts) {
    ColumnRef ref;
    std::string first = ts.expectIdentifier("имя столбца");
    if (ts.acceptSymbol(".")) {
        ref.table = first;
        ref.name = ts.expectIdentifier("имя столбца");
    } else {
        ref.name = first;
    }
    return ref;
}

CompareOp parseCompareOp(TokenStream& ts) {
    static const std::pair<const char*, CompareOp> ops[] = {
        {"=", CompareOp::Eq}, {"!=", CompareOp::Ne}, {"<", CompareOp::Lt},
        {"<=", CompareOp::Le}, {">", CompareOp::Gt}, {">=", CompareOp::Ge}};
    for (const auto& [text, op] : ops)
        if (ts.acceptSymbol(text)) return op;
    ts.fail("оператор сравнения");
}

std::unique_ptr<Condition> parseOr(TokenStream& ts);

std::unique_ptr<Condition> parsePrimaryCondition(TokenStream& ts) {
    if (ts.acceptSymbol("(")) {
        auto inner = parseOr(ts);
        ts.expectSymbol(")");
        return inner;
    }
    std::string column = parseColumnRef(ts).text();
    if (ts.acceptKeyword("IS")) {
        bool negated = ts.acceptKeyword("NOT");
        ts.expectKeyword("NULL");
        return std::make_unique<IsNullCondition>(std::move(column), negated);
    }
    CompareOp op = parseCompareOp(ts);
    Value value = parseLiteral(ts);
    return std::make_unique<ComparisonCondition>(std::move(column), op, std::move(value));
}

std::unique_ptr<Condition> parseAnd(TokenStream& ts) {
    auto left = parsePrimaryCondition(ts);
    while (ts.acceptKeyword("AND"))
        left = std::make_unique<AndCondition>(std::move(left), parsePrimaryCondition(ts));
    return left;
}

// OR имеет меньший приоритет, чем AND
std::unique_ptr<Condition> parseOr(TokenStream& ts) {
    auto left = parseAnd(ts);
    while (ts.acceptKeyword("OR"))
        left = std::make_unique<OrCondition>(std::move(left), parseAnd(ts));
    return left;
}

std::unique_ptr<Condition> parseOptionalWhere(TokenStream& ts) {
    if (ts.acceptKeyword("WHERE")) return parseOr(ts);
    return nullptr;
}

// ---------- CREATE / INSERT / UPDATE / DELETE ----------

DataType parseType(TokenStream& ts) {
    std::string t = upper(ts.expectIdentifier("тип данных"));
    if (t == "INT" || t == "INTEGER") return DataType::Int;
    if (t == "DOUBLE" || t == "REAL" || t == "FLOAT") return DataType::Double;
    if (t == "TEXT" || t == "STRING" || t == "VARCHAR") return DataType::Text;
    throw SyntaxError("Неизвестный тип данных: " + t);
}

std::unique_ptr<Command> parseCreate(TokenStream& ts) {
    if (ts.acceptKeyword("TABLE")) {
        std::string name = ts.expectIdentifier("имя таблицы");
        ts.expectSymbol("(");
        Schema schema;
        do {
            Column col;
            col.name = ts.expectIdentifier("имя столбца");
            col.type = parseType(ts);
            while (true) {  // модификаторы: PRIMARY KEY, NOT NULL
                if (ts.acceptKeyword("PRIMARY")) {
                    ts.expectKeyword("KEY");
                    col.primaryKey = true;
                } else if (ts.acceptKeyword("NOT")) {
                    ts.expectKeyword("NULL");
                    col.notNull = true;
                } else {
                    break;
                }
            }
            schema.addColumn(std::move(col));
        } while (ts.acceptSymbol(","));
        ts.expectSymbol(")");
        return std::make_unique<CreateTableCommand>(std::move(name), std::move(schema));
    }
    if (ts.acceptKeyword("INDEX")) {
        ts.expectKeyword("ON");
        std::string table = ts.expectIdentifier("имя таблицы");
        ts.expectSymbol("(");
        std::string column = ts.expectIdentifier("имя столбца");
        ts.expectSymbol(")");
        return std::make_unique<CreateIndexCommand>(std::move(table), std::move(column));
    }
    ts.fail("TABLE или INDEX");
}

std::unique_ptr<Command> parseInsert(TokenStream& ts) {
    ts.expectKeyword("INTO");
    std::string table = ts.expectIdentifier("имя таблицы");
    ts.expectKeyword("VALUES");
    ts.expectSymbol("(");
    std::vector<Value> values;
    do { values.push_back(parseLiteral(ts)); } while (ts.acceptSymbol(","));
    ts.expectSymbol(")");
    return std::make_unique<InsertCommand>(std::move(table), std::move(values));
}

std::unique_ptr<Command> parseUpdate(TokenStream& ts) {
    std::string table = ts.expectIdentifier("имя таблицы");
    ts.expectKeyword("SET");
    std::vector<std::pair<std::string, Value>> assignments;
    do {
        std::string col = ts.expectIdentifier("имя столбца");
        ts.expectSymbol("=");
        assignments.emplace_back(std::move(col), parseLiteral(ts));
    } while (ts.acceptSymbol(","));
    return std::make_unique<UpdateCommand>(std::move(table), std::move(assignments),
                                           parseOptionalWhere(ts));
}

std::unique_ptr<Command> parseDelete(TokenStream& ts) {
    ts.expectKeyword("FROM");
    std::string table = ts.expectIdentifier("имя таблицы");
    return std::make_unique<DeleteCommand>(std::move(table), parseOptionalWhere(ts));
}

// ---------- SELECT ----------

std::optional<AggFunc> aggFromName(const std::string& upperName) {
    if (upperName == "COUNT") return AggFunc::Count;
    if (upperName == "SUM") return AggFunc::Sum;
    if (upperName == "AVG") return AggFunc::Avg;
    if (upperName == "MIN") return AggFunc::Min;
    if (upperName == "MAX") return AggFunc::Max;
    return std::nullopt;
}

bool isReservedWord(const std::string& w) {
    static const std::set<std::string> reserved = {
        "SELECT", "FROM", "WHERE", "JOIN", "INNER", "LEFT", "OUTER", "ON",
        "GROUP", "ORDER", "BY", "AS", "AND", "OR", "SET", "VALUES", "IS", "NOT"};
    return reserved.count(w) > 0;
}

// столбец | AGG(столбец) | COUNT(*)  [AS alias]
SelectItem parseSelectItem(TokenStream& ts, bool allowAlias) {
    SelectItem item;
    bool call = ts.peek().type == TokenType::Identifier &&
                ts.peekAt(1).type == TokenType::Symbol && ts.peekAt(1).text == "(";
    if (call) {
        Token name = ts.next();
        ts.next();  // '('
        item.func = aggFromName(upper(name.text));
        if (!item.func) throw SyntaxError("Неизвестная функция: " + name.text);
        if (ts.acceptSymbol("*")) {
            if (*item.func != AggFunc::Count)
                throw SyntaxError("'*' допускается только в COUNT(*)");
            item.star = true;
        } else {
            item.column = parseColumnRef(ts);
        }
        ts.expectSymbol(")");
    } else {
        item.column = parseColumnRef(ts);
    }
    if (allowAlias && ts.acceptKeyword("AS")) item.alias = ts.expectIdentifier("псевдоним");
    return item;
}

// Необязательный алиас таблицы: "students s" или "students AS s"
std::string parseOptionalAlias(TokenStream& ts) {
    if (ts.acceptKeyword("AS")) return ts.expectIdentifier("псевдоним");
    if (ts.peek().type == TokenType::Identifier && !isReservedWord(upper(ts.peek().text)))
        return ts.next().text;
    return "";
}

std::unique_ptr<Command> parseSelect(TokenStream& ts) {
    SelectStatement stmt;

    if (ts.acceptSymbol("*")) {
        SelectItem all;
        all.star = true;
        stmt.items.push_back(all);
    } else {
        do { stmt.items.push_back(parseSelectItem(ts, true)); } while (ts.acceptSymbol(","));
    }

    ts.expectKeyword("FROM");
    stmt.table = ts.expectIdentifier("имя таблицы");
    stmt.alias = parseOptionalAlias(ts);

    // [INNER | LEFT [OUTER]] JOIN t [alias] ON a = b
    while (true) {
        bool left = false;
        if (ts.acceptKeyword("INNER")) {
        } else if (ts.acceptKeyword("LEFT")) {
            left = true;
            ts.acceptKeyword("OUTER");
        } else if (!ts.isKeyword("JOIN")) {
            break;
        }
        ts.expectKeyword("JOIN");
        JoinClause j;
        j.left = left;
        j.table = ts.expectIdentifier("имя таблицы");
        j.alias = parseOptionalAlias(ts);
        ts.expectKeyword("ON");
        j.a = parseColumnRef(ts);
        ts.expectSymbol("=");
        j.b = parseColumnRef(ts);
        stmt.joins.push_back(std::move(j));
    }

    stmt.where = parseOptionalWhere(ts);

    if (ts.acceptKeyword("GROUP")) {
        ts.expectKeyword("BY");
        do { stmt.groupBy.push_back(parseColumnRef(ts)); } while (ts.acceptSymbol(","));
    }

    if (ts.acceptKeyword("ORDER")) {
        ts.expectKeyword("BY");
        do {
            OrderItem o;
            o.item = parseSelectItem(ts, false);
            if (ts.acceptKeyword("DESC")) o.descending = true;
            else ts.acceptKeyword("ASC");
            stmt.orderBy.push_back(std::move(o));
        } while (ts.acceptSymbol(","));
    }

    return std::make_unique<SelectCommand>(std::move(stmt));
}

}  // namespace

std::unique_ptr<Command> Parser::parse(const std::string& query) const {
    TokenStream ts(Lexer(query).tokenize());
    if (ts.atEnd()) throw SyntaxError("Пустой запрос");

    std::string keyword = upper(ts.expectIdentifier("команда"));
    std::unique_ptr<Command> cmd;

    if (keyword == "CREATE") cmd = parseCreate(ts);
    else if (keyword == "DROP") {
        ts.expectKeyword("TABLE");
        cmd = std::make_unique<DropTableCommand>(ts.expectIdentifier("имя таблицы"));
    }
    else if (keyword == "INSERT") cmd = parseInsert(ts);
    else if (keyword == "SELECT") cmd = parseSelect(ts);
    else if (keyword == "UPDATE") cmd = parseUpdate(ts);
    else if (keyword == "DELETE") cmd = parseDelete(ts);
    else if (keyword == "SHOW") {
        ts.expectKeyword("TABLES");
        cmd = std::make_unique<ShowTablesCommand>();
    }
    else if (keyword == "DESCRIBE") {
        cmd = std::make_unique<DescribeCommand>(ts.expectIdentifier("имя таблицы"));
    }
    else throw SyntaxError("Неизвестная команда: " + keyword);

    ts.acceptSymbol(";");
    if (!ts.atEnd()) ts.fail("конец запроса");
    return cmd;
}
