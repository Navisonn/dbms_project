// Parser.cpp
#include "parser/Parser.h"
#include "utils/Json.h"
#include "core/TaskManager.h"
#include "auth/AuthManager.h"
#include "utils/PatternMatcher.h"
#include "parser/SqlLexer.h"
#include "parser/SqlAstParser.h"
#include <sstream>
#include <iostream>
#include <cctype>
#include <stdexcept>

using namespace std;

// -------------------- ВСПОМОГАТЕЛЬНЫЕ --------------------

static string trim(const string& s) {
    size_t start = s.find_first_not_of(" \t\n\r");
    size_t end = s.find_last_not_of(" \t\n\r");
    return (start == string::npos) ? "" : s.substr(start, end - start + 1);
}

static string toUpper(string s) {
    for (auto& c : s) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
    return s;
}

static Type parseType(const string& t) {
    string u = toUpper(t);
    if (u == "INT") return Type::INT;
    if (u == "STRING") return Type::STRING;
    throw runtime_error("Unknown type: " + t);
}

static bool isNumber(const string& s) {
    if (s.empty()) return false;
    size_t i = 0;
    if (s[0] == '-') i = 1;
    if (i >= s.size()) return false;
    for (; i < s.size(); ++i)
        if (!isdigit(static_cast<unsigned char>(s[i]))) return false;
    return true;
}

static string unquote(const string& s) {
    if (s.size() >= 2 && s.front() == '"' && s.back() == '"')
        return s.substr(1, s.size() - 2);
    return s;
}

static Value parseValue(const string& token) {
    string t = trim(token);
    if (toUpper(t) == "NULL") return nullptr;
    if (isNumber(t)) return stoi(t);
    return StringPool::intern(unquote(t));
}


static vector<string> tokenizeSql(const string& input) {
    SqlLexer lexer(input);
    vector<SqlToken> richTokens = lexer.tokenize();
    vector<string> out;
    for (const SqlToken& token : richTokens) {
        if (token.kind == SqlTokenKind::End) break;
        out.push_back(token.text);
    }
    return out;
}

static string joinTokens(const vector<string>& tokens, size_t begin, size_t end) {
    string result;
    for (size_t i = begin; i < end && i < tokens.size(); ++i) {
        const string& tok = tokens[i];
        bool noSpaceBefore = tok == ")" || tok == "," || tok == ";";
        bool noSpaceAfterPrev = !result.empty() && (result.back() == '(');
        if (!result.empty() && !noSpaceBefore && !noSpaceAfterPrev) result += ' ';
        result += tok;
    }
    return result;
}

static vector<string> splitTopLevel(const string& text, char delimiter) {
    vector<string> parts;
    int depth = 0;
    bool inString = false;
    size_t start = 0;

    for (size_t i = 0; i < text.size(); ++i) {
        char c = text[i];
        if (c == '"' && (i == 0 || text[i - 1] != '\\')) inString = !inString;
        if (inString) continue;
        if (c == '(') ++depth;
        else if (c == ')') --depth;
        else if (c == delimiter && depth == 0) {
            parts.push_back(trim(text.substr(start, i - start)));
            start = i + 1;
        }
    }
    parts.push_back(trim(text.substr(start)));
    return parts;
}

static size_t findTopLevelKeyword(const vector<string>& tokens, const string& keyword, size_t start = 0) {
    int depth = 0;
    for (size_t i = start; i < tokens.size(); ++i) {
        if (tokens[i] == "(") ++depth;
        else if (tokens[i] == ")") --depth;
        else if (depth == 0 && toUpper(tokens[i]) == keyword) return i;
    }
    return string::npos;
}

static bool isIdentifier(const string& s) {
    if (s.empty()) return false;
    if (!(isalpha(static_cast<unsigned char>(s[0])) || s[0] == '_')) return false;
    for (char c : s) {
        if (!(isalnum(static_cast<unsigned char>(c)) || c == '_')) return false;
    }
    return true;
}

static string valueToJson(const Value& v) {
    if (holds_alternative<int>(v)) return to_string(get<int>(v));
    if (holds_alternative<InternString>(v)) return string("\"") + *get<InternString>(v) + "\"";
    return "null";
}


static bool isSystemUser(const string& username) {
    return username == "__local_admin" || username == "admin" || username == "root";
}

static string currentDbName(const DBMS& dbms) {
    if (!dbms.current) return "";
    return dbms.current->name;
}

static void requirePermission(const string& username, const string& dbName, Permission perm) {
    if (isSystemUser(username)) return;
    if (username.empty()) throw runtime_error("Authentication required");
    if (dbName.empty()) throw runtime_error("No database selected");
    if (!AuthManager::instance().hasPermission(username, dbName, perm)) {
        throw runtime_error("Access denied for user '" + username + "' on database '" + dbName + "'");
    }
}

static int permissionFromString(const string& permStr) {
    int perm = 0;
    stringstream ps(permStr);
    string part;
    while (getline(ps, part, '|')) {
        part = trim(part);
        string upper = toUpper(part);
        if (upper == "READ") perm |= static_cast<int>(Permission::READ);
        else if (upper == "WRITE") perm |= static_cast<int>(Permission::WRITE);
        else if (upper == "CREATE_TABLE") perm |= static_cast<int>(Permission::CREATE_TABLE);
        else if (upper == "DROP_TABLE") perm |= static_cast<int>(Permission::DROP_TABLE);
        else if (upper == "DROP_DB") perm |= static_cast<int>(Permission::DROP_DB);
        else if (upper == "ALL") perm |= static_cast<int>(Permission::ALL);
        else if (!upper.empty()) throw runtime_error("Unknown permission: " + part);
    }
    return perm;
}

static vector<Column> parseColumns(const string& colsStr) {
    vector<Column> cols;
    stringstream ss(colsStr);
    string colDef;

    while (getline(ss, colDef, ',')) {
        stringstream cs(trim(colDef));
        string name, typeStr;
        cs >> name >> typeStr;

        Column c;
        c.name = name;
        c.type = parseType(typeStr);

        string mod;
        while (cs >> mod) {
            string upper = toUpper(mod);
            if (upper == "NOT_NULL") {
                c.notNull = true;
            } else if (upper == "INDEXED") {
                c.indexed = true;
                c.notNull = true;
            } else if (upper == "DEFAULT") {
                string defVal;
                cs >> defVal;
                if (defVal.front() == '"' && defVal.back() == '"') {
                    c.defaultValue = StringPool::intern(unquote(defVal));
                } else if (isNumber(defVal)) {
                    c.defaultValue = stoi(defVal);
                } else if (toUpper(defVal) == "NULL") {
                    c.defaultValue = nullptr;
                } else {
                    throw runtime_error("Invalid DEFAULT value: " + defVal);
                }
            }
        }

        cols.push_back(c);
    }
    return cols;
}

// -------------------- ПАРСЕР УСЛОВИЙ --------------------

enum class CondOp { EQ, NE, LT, GT, LE, GE, BETWEEN, LIKE, AND, OR, NONE };

struct Condition {
    CondOp op = CondOp::NONE;
    string colName;
    Value val1;
    Value val2;
    string regexPattern;
    vector<Condition> children;
    bool negated = false;
};

static bool isCompOp(const string& s) {
    return s == "=" || s == "==" || s == "!=" || s == "<" || s == ">" || s == "<=" || s == ">=";
}

static CondOp strToCondOp(const string& s) {
    if (s == "=" || s == "==") return CondOp::EQ;
    if (s == "!=") return CondOp::NE;
    if (s == "<")  return CondOp::LT;
    if (s == ">")  return CondOp::GT;
    if (s == "<=") return CondOp::LE;
    if (s == ">=") return CondOp::GE;
    throw runtime_error("Unknown operator: " + s);
}

class ConditionParser {
    vector<string> tokens;
    size_t pos = 0;

    string peek() const {
        if (pos < tokens.size()) return tokens[pos];
        return "";
    }

    string consume() {
        if (pos < tokens.size()) return tokens[pos++];
        return "";
    }

    bool hasMore() const { return pos < tokens.size(); }

    Condition parseExpr() {
        Condition left = parseTerm();
        while (hasMore() && toUpper(peek()) == "OR") {
            consume();
            Condition right = parseTerm();
            Condition node;
            node.op = CondOp::OR;
            node.children.push_back(left);
            node.children.push_back(right);
            left = node;
        }
        return left;
    }

    Condition parseTerm() {
        Condition left = parseFactor();
        while (hasMore() && toUpper(peek()) == "AND") {
            consume();
            Condition right = parseFactor();
            Condition node;
            node.op = CondOp::AND;
            node.children.push_back(left);
            node.children.push_back(right);
            left = node;
        }
        return left;
    }

    Condition parseFactor() {
        string tok = peek();

        bool notted = false;
        if (toUpper(tok) == "NOT") {
            consume();
            notted = true;
            tok = peek();
        }

        Condition cond;

        if (tok == "(") {
            consume();
            cond = parseExpr();
            if (peek() != ")") throw runtime_error("Expected )");
            consume();
        } else {
            string colName = consume();
            string next = peek();
            string upperNext = toUpper(next);

            if (upperNext == "BETWEEN") {
                consume();
                string v1 = consume();
                string andWord = consume();
                if (toUpper(andWord) != "AND") throw runtime_error("Expected AND in BETWEEN");
                string v2 = consume();
                cond.op = CondOp::BETWEEN;
                cond.colName = colName;
                cond.val1 = parseValue(v1);
                cond.val2 = parseValue(v2);
            } else if (upperNext == "LIKE") {
                consume();
                string pattern = consume();
                cond.op = CondOp::LIKE;
                cond.colName = colName;
                cond.regexPattern = unquote(pattern);
            } else if (isCompOp(next)) {
                string op = consume();
                string val = consume();
                cond.op = strToCondOp(op);
                cond.colName = colName;
                cond.val1 = parseValue(val);
            } else {
                throw runtime_error("Expected operator after column name: " + colName);
            }
        }

        cond.negated = notted;
        return cond;
    }

public:
    Condition parse(const string& whereStr) {
        tokens = tokenizeSql(whereStr);
        pos = 0;
        if (tokens.empty()) throw runtime_error("Empty WHERE clause");
        Condition result = parseExpr();
        if (hasMore()) throw runtime_error("Unexpected token in WHERE clause: " + peek());
        return result;
    }
};

// -------------------- ВЫЧИСЛЕНИЕ УСЛОВИЯ --------------------

static bool evalCondition(const Table& table, const Row& row, const Condition& cond) {
    switch (cond.op) {
    case CondOp::EQ:
    case CondOp::NE:
    case CondOp::LT:
    case CondOp::GT:
    case CondOp::LE:
    case CondOp::GE: {
        int idx = table.getColumnIndex(cond.colName);
        const Value& cell = row.values[idx];
        string opStr;
        switch (cond.op) {
            case CondOp::EQ: opStr = "=="; break;
            case CondOp::NE: opStr = "!="; break;
            case CondOp::LT: opStr = "<"; break;
            case CondOp::GT: opStr = ">"; break;
            case CondOp::LE: opStr = "<="; break;
            case CondOp::GE: opStr = ">="; break;
            default: break;
        }
        bool result = table.compareVal(cell, cond.val1, opStr);
        return cond.negated ? !result : result;
    }
    case CondOp::BETWEEN: {
        int idx = table.getColumnIndex(cond.colName);
        const Value& cell = row.values[idx];
        bool result = table.compareVal(cell, cond.val1, ">=") &&
                      table.compareVal(cell, cond.val2, "<");
        return cond.negated ? !result : result;
    }
    case CondOp::LIKE: {
        int idx = table.getColumnIndex(cond.colName);
        const Value& cell = row.values[idx];
        if (!std::holds_alternative<InternString>(cell)) return false;
        bool result = PatternMatcher::matches(*std::get<InternString>(cell), cond.regexPattern);
        return cond.negated ? !result : result;
    }
    case CondOp::AND: {
        bool result = true;
        for (const auto& child : cond.children)
            result = result && evalCondition(table, row, child);
        return cond.negated ? !result : result;
    }
    case CondOp::OR: {
        bool result = false;
        for (const auto& child : cond.children)
            result = result || evalCondition(table, row, child);
        return cond.negated ? !result : result;
    }
    default:
        return true;
    }
}

// -------------------- ОСНОВНОЙ ПАРСЕР --------------------

void Parser::execute(const string& queryRaw, DBMS& dbms) {
    Parser::executeAs(queryRaw, dbms, "__local_admin");
}

void Parser::executeAs(const string& queryRaw, DBMS& dbms, const string& username) {
    string query = trim(queryRaw);
    if (query.empty()) return;
    if (query.back() == ';') query.pop_back();
    query = trim(query);
    if (query.empty()) return;

    // Этап 13: сначала прогоняем запрос через ручной Lexer + AST parser.
    // Executor ниже пока остаётся совместимым со старой логикой, но грубые
    // синтаксические ошибки теперь отлавливаются до выполнения команды.
    SqlAstParser astParser(query);
    SqlStatementAst ast = astParser.parseStatement();
    (void)ast;

    stringstream ss(query);
    string cmd;
    ss >> cmd;
    cmd = toUpper(cmd);

    // ================= REGISTER =================
    if (cmd == "REGISTER") {
        string username, password;
        ss >> username >> password;
        if (username.empty() || password.empty()) throw runtime_error("Usage: REGISTER <user> <pass>;");
        if (AuthManager::instance().registerUser(username, password))
            cout << "User registered.\n";
        else
            throw runtime_error("User already exists");
    }

    // ================= LOGIN =================
    else if (cmd == "LOGIN") {
        string username, password;
        ss >> username >> password;
        string token = AuthManager::instance().login(username, password);
        if (token.empty()) throw runtime_error("Invalid credentials");
        cout << "Token: " << token << "\n";
    }

    // ================= CREATE GROUP =================
    else if (cmd == "CREATE_GROUP") {
        if (!isSystemUser(username)) throw runtime_error("Only admin can CREATE_GROUP");
        string groupName;
        ss >> groupName;
        if (groupName.empty()) throw runtime_error("Usage: CREATE_GROUP <group>;");
        if (!AuthManager::instance().createGroup(groupName))
            throw runtime_error("Group already exists or invalid group name");
        cout << "Group created.\n";
    }

    // ================= ADD_USER_TO_GROUP =================
    else if (cmd == "ADD_USER_TO_GROUP") {
        if (!isSystemUser(username)) throw runtime_error("Only admin can ADD_USER_TO_GROUP");
        string targetUser, groupName;
        ss >> targetUser >> groupName;
        if (targetUser.empty() || groupName.empty())
            throw runtime_error("Usage: ADD_USER_TO_GROUP <user> <group>;");
        if (!AuthManager::instance().addUserToGroup(targetUser, groupName))
            throw runtime_error("Unknown user or group");
        cout << "User added to group.\n";
    }

    // ================= GRANT =================
    else if (cmd == "GRANT") {
        if (!isSystemUser(username)) throw runtime_error("Only admin can GRANT permissions");

        string first;
        ss >> first;
        if (first.empty()) throw runtime_error("Usage: GRANT USER <user> ON <db> <perm>|...; or GRANT GROUP <group> ON <db> <perm>|...;");

        string upperFirst = toUpper(first);
        if (upperFirst == "USER") {
            string targetUser, onWord, dbName, permStr;
            ss >> targetUser >> onWord >> dbName >> permStr;
            if (targetUser.empty() || toUpper(onWord) != "ON" || dbName.empty() || permStr.empty())
                throw runtime_error("Usage: GRANT USER <user> ON <db> <perm>|...;");
            if (!AuthManager::instance().hasUser(targetUser))
                throw runtime_error("Unknown user: " + targetUser);
            AuthManager::instance().grant(targetUser, dbName, permissionFromString(permStr));
        } else if (upperFirst == "GROUP") {
            string groupName, onWord, dbName, permStr;
            ss >> groupName >> onWord >> dbName >> permStr;
            if (groupName.empty() || toUpper(onWord) != "ON" || dbName.empty() || permStr.empty())
                throw runtime_error("Usage: GRANT GROUP <group> ON <db> <perm>|...;");
            if (!AuthManager::instance().hasGroup(groupName))
                throw runtime_error("Unknown group: " + groupName);
            AuthManager::instance().grantGroup(groupName, dbName, permissionFromString(permStr));
        } else {
            // Совместимость со старым синтаксисом: GRANT <user> <db> <perm>|...;
            string targetUser = first;
            string dbName, permStr;
            ss >> dbName >> permStr;
            if (targetUser.empty() || dbName.empty() || permStr.empty())
                throw runtime_error("Usage: GRANT <user> <db> <perm>|...;");
            if (!AuthManager::instance().hasUser(targetUser))
                throw runtime_error("Unknown user: " + targetUser);
            AuthManager::instance().grant(targetUser, dbName, permissionFromString(permStr));
        }

        cout << "Granted.\n";
    }

    // ================= SET_DEFAULT_RIGHTS =================
    else if (cmd == "SET_DEFAULT_RIGHTS") {
        if (!isSystemUser(username)) throw runtime_error("Only admin can SET_DEFAULT_RIGHTS");
        string dbName, permStr;
        ss >> dbName >> permStr;
        if (dbName.empty() || permStr.empty()) throw runtime_error("Usage: SET_DEFAULT_RIGHTS <db> <perm>|...;");
        int perm = permissionFromString(permStr);
        
        AuthManager::instance().setDefaultRights(dbName, perm);
        cout << "Default rights set.\n";
    }

    // ================= CREATE =================
    else if (cmd == "CREATE") {
        string type;
        ss >> type;
        type = toUpper(type);

        if (type == "DATABASE") {
            if (!isSystemUser(username)) throw runtime_error("Only admin can CREATE DATABASE");
            string name;
            ss >> name;
            dbms.createDB(name);
            cout << "Database '" << name << "' created.\n";
        }
        else if (type == "TABLE") {
            if (!dbms.current) throw runtime_error("No database selected");
            requirePermission(username, currentDbName(dbms), Permission::CREATE_TABLE);

            string tableName;
            ss >> tableName;

            string rest;
            getline(ss, rest);
            size_t l = rest.find('(');
            size_t r = rest.rfind(')');
            if (l == string::npos || r == string::npos || r <= l)
                throw runtime_error("Syntax error in CREATE TABLE");

            string colsStr = rest.substr(l + 1, r - l - 1);
            auto cols = parseColumns(colsStr);
            dbms.current->createTable(tableName, cols);
            cout << "Table '" << tableName << "' created.\n";
        }
        else throw runtime_error("Unknown CREATE target: " + type);
    }

    // ================= DROP =================
    else if (cmd == "DROP") {
        string type;
        ss >> type;
        type = toUpper(type);

        if (type == "DATABASE") {
            string name;
            ss >> name;
            requirePermission(username, name, Permission::DROP_DB);
            dbms.dropDB(name);
            cout << "Database '" << name << "' dropped.\n";
        }
        else if (type == "TABLE") {
            if (!dbms.current) throw runtime_error("No database selected");
            requirePermission(username, currentDbName(dbms), Permission::DROP_TABLE);
            string name;
            ss >> name;
            dbms.current->dropTable(name);
            cout << "Table '" << name << "' dropped.\n";
        }
        else throw runtime_error("Unknown DROP target: " + type);
    }

    // ================= USE =================
    else if (cmd == "USE") {
        string name;
        ss >> name;
        dbms.useDB(name);
        cout << "Using database '" << name << "'.\n";
    }

    // ================= INSERT =================
    else if (cmd == "INSERT") {
        if (!dbms.current) throw runtime_error("No database selected");
        requirePermission(username, currentDbName(dbms), Permission::WRITE);

        vector<string> tokens = tokenizeSql(query);
        if (tokens.size() < 5 || toUpper(tokens[1]) != "INTO")
            throw runtime_error("Usage: INSERT INTO <table> [(columns...)] VALUE(S) (...), (...);");

        string tableName = tokens[2];
        auto& table = dbms.current->getTable(tableName);
        size_t pos = 3;

        vector<string> insertColumns;
        if (pos < tokens.size() && tokens[pos] == "(") {
            ++pos;
            while (pos < tokens.size() && tokens[pos] != ")") {
                if (tokens[pos] == ",") { ++pos; continue; }
                if (!isIdentifier(tokens[pos])) throw runtime_error("Invalid column name in INSERT: " + tokens[pos]);
                insertColumns.push_back(tokens[pos++]);
            }
            if (pos >= tokens.size() || tokens[pos] != ")") throw runtime_error("Missing ) after INSERT column list");
            ++pos;
        } else {
            for (const auto& col : table.columns) insertColumns.push_back(col.name);
        }

        if (pos >= tokens.size()) throw runtime_error("Expected VALUE or VALUES");
        string valueKeyword = toUpper(tokens[pos++]);
        if (valueKeyword != "VALUE" && valueKeyword != "VALUES")
            throw runtime_error("Expected VALUE or VALUES");

        int inserted = 0;
        while (pos < tokens.size()) {
            if (tokens[pos] == ",") { ++pos; continue; }
            if (tokens[pos] != "(") throw runtime_error("Expected ( before values");
            ++pos;

            vector<Value> provided;
            while (pos < tokens.size() && tokens[pos] != ")") {
                if (tokens[pos] == ",") { ++pos; continue; }
                provided.push_back(parseValue(tokens[pos++]));
            }
            if (pos >= tokens.size() || tokens[pos] != ")") throw runtime_error("Missing ) after values");
            ++pos;

            if (provided.size() != insertColumns.size())
                throw runtime_error("INSERT column count does not match value count");

            vector<Value> fullRow(table.columns.size(), nullptr);
            vector<bool> explicitlySet(table.columns.size(), false);
            for (size_t i = 0; i < insertColumns.size(); ++i) {
                int colIdx = table.getColumnIndex(insertColumns[i]);
                if (explicitlySet[colIdx]) throw runtime_error("Column specified twice in INSERT: " + insertColumns[i]);
                fullRow[colIdx] = provided[i];
                explicitlySet[colIdx] = true;
            }

            for (size_t i = 0; i < table.columns.size(); ++i) {
                if (!explicitlySet[i]) {
                    if (table.columns[i].defaultValue.has_value()) fullRow[i] = table.columns[i].defaultValue.value();
                    else fullRow[i] = nullptr;
                }
            }

            table.insert(fullRow);
            ++inserted;
        }

        if (inserted == 0) throw runtime_error("No rows specified in INSERT");
        cout << "Inserted " << inserted << " rows.\n";
    }

    // ================= SELECT =================
    else if (cmd == "SELECT") {
        if (!dbms.current) throw runtime_error("No database selected");
        requirePermission(username, currentDbName(dbms), Permission::READ);

        vector<string> tokens = tokenizeSql(query);
        size_t fromPos = findTopLevelKeyword(tokens, "FROM", 1);
        if (fromPos == string::npos) throw runtime_error("Expected FROM");
        if (fromPos + 1 >= tokens.size()) throw runtime_error("Expected table name after FROM");

        string selectPart = joinTokens(tokens, 1, fromPos);
        if (selectPart.size() >= 2 && selectPart.front() == '(' && selectPart.back() == ')') {
            selectPart = trim(selectPart.substr(1, selectPart.size() - 2));
        }

        string tableName = tokens[fromPos + 1];
        auto& table = dbms.current->getTable(tableName);

        size_t wherePos = findTopLevelKeyword(tokens, "WHERE", fromPos + 2);
        vector<Row> result;
        if (wherePos != string::npos) {
            string whereRest = joinTokens(tokens, wherePos + 1, tokens.size());
            ConditionParser cp;
            Condition root = cp.parse(whereRest);
            for (const auto& row : table.rows) {
                if (evalCondition(table, row, root)) result.push_back(row);
            }
        } else {
            result = table.rows;
        }

        struct SelectItem {
            string func;
            string col;
            string alias;
            bool aggregate = false;
        };

        vector<SelectItem> items;
        if (trim(selectPart) == "*") {
            printJSON(table, result);
            return;
        }

        for (string itemText : splitTopLevel(selectPart, ',')) {
            if (itemText.empty()) continue;
            vector<string> itemTokens = tokenizeSql(itemText);
            SelectItem item;
            size_t asPos = findTopLevelKeyword(itemTokens, "AS", 0);
            vector<string> exprTokens = itemTokens;
            if (asPos != string::npos) {
                if (asPos + 1 >= itemTokens.size()) throw runtime_error("Expected alias after AS");
                item.alias = itemTokens[asPos + 1];
                exprTokens.assign(itemTokens.begin(), itemTokens.begin() + asPos);
            }

            if (exprTokens.size() >= 4 && exprTokens[1] == "(" && exprTokens.back() == ")") {
                string func = toUpper(exprTokens[0]);
                if (func == "COUNT" || func == "SUM" || func == "AVG") {
                    item.aggregate = true;
                    item.func = func;
                    item.col = joinTokens(exprTokens, 2, exprTokens.size() - 1);
                    if (item.alias.empty()) item.alias = func;
                }
            }

            if (!item.aggregate) {
                if (exprTokens.size() != 1) throw runtime_error("Invalid SELECT item: " + itemText);
                item.col = exprTokens[0];
                if (item.alias.empty()) item.alias = item.col;
            }

            items.push_back(item);
        }

        if (items.empty()) throw runtime_error("Empty SELECT list");

        bool hasAggregate = false;
        bool hasPlain = false;
        for (const auto& item : items) {
            hasAggregate = hasAggregate || item.aggregate;
            hasPlain = hasPlain || !item.aggregate;
        }
        if (hasAggregate && hasPlain)
            throw runtime_error("Mixing aggregate and non-aggregate SELECT items is not supported without GROUP BY");

        if (hasAggregate) {
            cout << "[ { ";
            for (size_t i = 0; i < items.size(); ++i) {
                const auto& item = items[i];
                cout << "\"" << item.alias << "\": ";
                if (item.func == "COUNT") {
                    if (item.col == "*" || item.col.empty()) {
                        cout << result.size();
                    } else {
                        int colIdx = table.getColumnIndex(item.col);
                        size_t cnt = 0;
                        for (const auto& row : result)
                            if (!holds_alternative<nullptr_t>(row.values[colIdx])) ++cnt;
                        cout << cnt;
                    }
                } else {
                    int colIdx = table.getColumnIndex(item.col);
                    long long sum = 0;
                    size_t cnt = 0;
                    for (const auto& row : result) {
                        const Value& v = row.values[colIdx];
                        if (holds_alternative<int>(v)) {
                            sum += get<int>(v);
                            ++cnt;
                        }
                    }
                    if (item.func == "SUM") cout << sum;
                    else cout << (cnt ? static_cast<double>(sum) / static_cast<double>(cnt) : 0.0);
                }
                if (i + 1 != items.size()) cout << ", ";
            }
            cout << " } ]\n";
        } else {
            cout << "[\n";
            for (size_t r = 0; r < result.size(); ++r) {
                cout << "  { ";
                for (size_t i = 0; i < items.size(); ++i) {
                    int colIdx = table.getColumnIndex(items[i].col);
                    cout << "\"" << items[i].alias << "\": " << valueToJson(result[r].values[colIdx]);
                    if (i + 1 != items.size()) cout << ", ";
                }
                cout << " }";
                if (r + 1 != result.size()) cout << ",";
                cout << "\n";
            }
            cout << "]\n";
        }
    }

    // ================= UPDATE =================
    else if (cmd == "UPDATE") {
        if (!dbms.current) throw runtime_error("No database selected");
        requirePermission(username, currentDbName(dbms), Permission::WRITE);

        string tableName;
        ss >> tableName;
        auto& table = dbms.current->getTable(tableName);

        string set;
        ss >> set;
        if (toUpper(set) != "SET") throw runtime_error("Expected SET");

        string setCol, eq, setValStr;
        ss >> setCol >> eq >> setValStr;
        if (eq != "=") throw runtime_error("Expected = in SET");

        Value newVal = parseValue(setValStr);

        string whereWord;
        ss >> whereWord;
        if (toUpper(whereWord) != "WHERE") throw runtime_error("Expected WHERE");

        string whereRest;
        getline(ss, whereRest);
        whereRest = trim(whereRest);

        ConditionParser cp;
        Condition root = cp.parse(whereRest);

        size_t updated = 0;
        for (auto& row : table.rows) {
            if (evalCondition(table, row, root)) {
                int setIdx = table.getColumnIndex(setCol);
                row.values[setIdx] = newVal;
                ++updated;
            }
        }

        if (updated > 0) {
            table.rebuildAllIndexes();
            table.saveToDisk();
        }

        cout << "Updated " << updated << " rows.\n";
    }

    // ================= DELETE =================
    else if (cmd == "DELETE") {
        if (!dbms.current) throw runtime_error("No database selected");
        requirePermission(username, currentDbName(dbms), Permission::WRITE);

        string from;
        ss >> from;
        if (toUpper(from) != "FROM") throw runtime_error("Expected FROM");

        string tableName;
        ss >> tableName;
        auto& table = dbms.current->getTable(tableName);

        string whereWord;
        ss >> whereWord;
        if (toUpper(whereWord) != "WHERE") throw runtime_error("Expected WHERE");

        string whereRest;
        getline(ss, whereRest);
        whereRest = trim(whereRest);

        ConditionParser cp;
        Condition root = cp.parse(whereRest);

        size_t deleted = 0;
        auto it = remove_if(table.rows.begin(), table.rows.end(), [&](const Row& row) {
            if (evalCondition(table, row, root)) {
                ++deleted;
                return true;
            }
            return false;
        });
        table.rows.erase(it, table.rows.end());

        if (deleted > 0) {
            table.rebuildAllIndexes();
            table.saveToDisk();
        }

        cout << "Deleted " << deleted << " rows.\n";
    }

    // ================= RUN (асинхронный запрос) =================
    else if (cmd == "RUN") {
        string restQuery;
        getline(ss, restQuery);
        restQuery = trim(restQuery);
        if (restQuery.empty()) throw runtime_error("Expected query after RUN");

        DBMS* dbmsPtr = &dbms;
        string runUser = username;
        string id = TaskManager::instance().submit([dbmsPtr, restQuery, runUser]() -> string {
            // Parser currently writes query output to std::cout. Capturing cout must
            // be serialized, otherwise two asynchronous tasks may interleave results.
            static mutex asyncOutputMutex;
            lock_guard<mutex> outputLock(asyncOutputMutex);

            stringstream capture;
            auto oldBuf = cout.rdbuf(capture.rdbuf());
            try {
                Parser::executeAs(restQuery, *dbmsPtr, runUser);
                cout.rdbuf(oldBuf);
                string result = capture.str();
                return result.empty() ? string("OK.\n") : result;
            } catch (...) {
                cout.rdbuf(oldBuf);
                throw;
            }
        });

        cout << "Task submitted. GUID: " << id << "\n";
        cout << "Status: PENDING\n";
        cout << "Use CHECK " << id << "; for status\n";
        cout << "Use RESULT " << id << "; to get result\n";
    }

    // ================= CHECK =================
    else if (cmd == "CHECK") {
        string id;
        ss >> id;
        if (id.empty()) throw runtime_error("Expected task GUID");
        
        auto status = TaskManager::instance().getStatus(id);
        if (status == TaskStatus::PENDING) cout << "Status: PENDING\n";
        else if (status == TaskStatus::RUNNING) cout << "Status: RUNNING\n";
        else if (status == TaskStatus::COMPLETED) cout << "Status: COMPLETED\n";
        else if (status == TaskStatus::ERROR) cout << "Status: ERROR\n";
    }

    // ================= RESULT =================
    else if (cmd == "RESULT") {
        string id;
        ss >> id;
        if (id.empty()) throw runtime_error("Expected task GUID");
        
        string result = TaskManager::instance().getResult(id);
        cout << result;
    }

    else {
        throw runtime_error("Unknown command: " + cmd);
    }
}