#include "parser/SqlAstParser.h"
#include "parser/SqlLexer.h"
#include "utils/ManualString.h"
#include <stdexcept>

SqlAstParser::SqlAstParser(const std::string& queryText) : original(queryText) {
    SqlLexer lexer(queryText);
    tokens = lexer.tokenize();
}

const SqlToken& SqlAstParser::peek() const { return tokens[pos]; }
const SqlToken& SqlAstParser::previous() const { return tokens[pos - 1]; }
bool SqlAstParser::isAtEnd() const { return peek().kind == SqlTokenKind::End; }

bool SqlAstParser::checkText(const std::string& text) const {
    if (isAtEnd()) return false;
    return SqlLexer::toUpper(peek().text) == SqlLexer::toUpper(text);
}

bool SqlAstParser::matchText(const std::string& text) {
    if (!checkText(text)) return false;
    ++pos;
    return true;
}

bool SqlAstParser::matchKind(SqlTokenKind kind) {
    if (isAtEnd()) return false;
    if (peek().kind != kind) return false;
    ++pos;
    return true;
}

const SqlToken& SqlAstParser::consume() {
    if (!isAtEnd()) ++pos;
    return previous();
}

const SqlToken& SqlAstParser::expectText(const std::string& text, const std::string& message) {
    if (!matchText(text)) throw std::runtime_error(message);
    return previous();
}

const SqlToken& SqlAstParser::expectName(const std::string& message) {
    if (peek().kind == SqlTokenKind::Identifier || peek().kind == SqlTokenKind::Keyword) {
        return consume();
    }
    throw std::runtime_error(message);
}

SqlStatementAst SqlAstParser::parseStatement() {
    SqlStatementAst ast;
    ast.rawQuery = original;
    if (isAtEnd()) return ast;

    if (matchText("REGISTER")) return parseRegister();
    if (matchText("LOGIN")) return parseLogin();
    if (matchText("CREATE")) return parseCreate();
    if (matchText("DROP")) return parseDrop();
    if (matchText("USE")) return parseUse();
    if (matchText("INSERT")) return parseInsert();
    if (matchText("SELECT")) return parseSelect();
    if (matchText("UPDATE")) return parseUpdate();
    if (matchText("DELETE")) return parseDelete();
    if (matchText("GRANT")) return parseGrant();
    if (matchText("CREATE_GROUP")) return parseOneNameCommand(SqlCommandKind::CreateGroup);
    if (matchText("ADD_USER_TO_GROUP")) return parseSimpleTwoName(SqlCommandKind::AddUserToGroup);
    if (matchText("SET_DEFAULT_RIGHTS")) return parseSimpleTwoName(SqlCommandKind::SetDefaultRights);
    if (matchText("RUN")) {
        SqlStatementAst run;
        run.kind = SqlCommandKind::RunAsync;
        run.trailingText = tokensToText(pos, tokens.size() - 1);
        return run;
    }
    if (matchText("CHECK")) return parseOneNameCommand(SqlCommandKind::CheckTask);
    if (matchText("RESULT")) return parseOneNameCommand(SqlCommandKind::TaskResult);
    if (matchText("METRICS") || matchText("TELEMETRY")) {
        ast.kind = SqlCommandKind::Metrics;
        return ast;
    }
    if (matchText("ADD_STORAGE")) {
        ast.kind = SqlCommandKind::AddStorage;
        ast.trailingText = tokensToText(pos, tokens.size() - 1);
        return ast;
    }
    if (matchText("REMOVE_STORAGE")) {
        ast.kind = SqlCommandKind::RemoveStorage;
        ast.trailingText = tokensToText(pos, tokens.size() - 1);
        return ast;
    }
    if (matchText("STORAGE_NODES")) {
        ast.kind = SqlCommandKind::StorageNodes;
        return ast;
    }

    throw std::runtime_error("Unknown SQL command: " + peek().text);
}

SqlStatementAst SqlAstParser::parseRegister() {
    SqlStatementAst ast;
    ast.kind = SqlCommandKind::RegisterUser;
    ast.primaryName = expectName("Expected username after REGISTER").text;
    ast.secondaryName = expectName("Expected password after username").text;
    return ast;
}

SqlStatementAst SqlAstParser::parseLogin() {
    SqlStatementAst ast;
    ast.kind = SqlCommandKind::LoginUser;
    ast.primaryName = expectName("Expected username after LOGIN").text;
    ast.secondaryName = expectName("Expected password after username").text;
    return ast;
}

SqlStatementAst SqlAstParser::parseCreate() {
    if (matchText("DATABASE")) {
        SqlStatementAst ast;
        ast.kind = SqlCommandKind::CreateDatabase;
        ast.primaryName = expectName("Expected database name").text;
        return ast;
    }

    if (matchText("TABLE")) {
        SqlStatementAst ast;
        ast.kind = SqlCommandKind::CreateTable;
        ast.primaryName = expectName("Expected table name").text;
        expectText("(", "Expected ( after table name");
        while (!checkText(")")) {
            ast.columns.push_back(parseColumnDefinition());
            if (!matchText(",")) break;
        }
        expectText(")", "Expected ) after column list");
        return ast;
    }

    throw std::runtime_error("Expected DATABASE or TABLE after CREATE");
}

SqlStatementAst SqlAstParser::parseDrop() {
    SqlStatementAst ast;
    if (matchText("DATABASE")) ast.kind = SqlCommandKind::DropDatabase;
    else if (matchText("TABLE")) ast.kind = SqlCommandKind::DropTable;
    else throw std::runtime_error("Expected DATABASE or TABLE after DROP");
    ast.primaryName = expectName("Expected object name after DROP").text;
    return ast;
}

SqlStatementAst SqlAstParser::parseUse() {
    SqlStatementAst ast;
    ast.kind = SqlCommandKind::UseDatabase;
    ast.primaryName = expectName("Expected database name after USE").text;
    return ast;
}

SqlColumnDefinitionAst SqlAstParser::parseColumnDefinition() {
    SqlColumnDefinitionAst col;
    col.name = expectName("Expected column name").text;
    col.typeName = expectName("Expected column type").text;

    while (!isAtEnd() && !checkText(",") && !checkText(")")) {
        if (matchText("NOT_NULL")) {
            col.notNull = true;
        } else if (matchText("INDEXED")) {
            col.indexed = true;
            col.notNull = true;
        } else if (matchText("DEFAULT")) {
            col.hasDefault = true;
            col.defaultValue = parseValueToken();
        } else {
            throw std::runtime_error("Unexpected column modifier: " + peek().text);
        }
    }
    return col;
}

SqlAstValue SqlAstParser::parseValueToken() {
    SqlAstValue value;
    if (matchText("NULL")) {
        value.kind = SqlAstValueKind::NullValue;
        value.text = "NULL";
        return value;
    }
    if (peek().kind == SqlTokenKind::Number) {
        value.kind = SqlAstValueKind::IntValue;
        value.text = consume().text;
        ManualString::parseInt(value.text, value.intValue);
        return value;
    }
    if (peek().kind == SqlTokenKind::StringLiteral) {
        value.kind = SqlAstValueKind::StringValue;
        value.text = consume().text;
        return value;
    }
    if (peek().kind == SqlTokenKind::Star) {
        consume();
        value.kind = SqlAstValueKind::StarValue;
        value.text = "*";
        return value;
    }
    value.kind = SqlAstValueKind::IdentifierValue;
    value.text = expectName("Expected value").text;
    return value;
}

SqlStatementAst SqlAstParser::parseInsert() {
    SqlStatementAst ast;
    ast.kind = SqlCommandKind::Insert;
    expectText("INTO", "Expected INTO after INSERT");
    ast.primaryName = expectName("Expected table name after INTO").text;

    if (matchText("(")) {
        while (!checkText(")")) {
            ast.insertColumns.push_back(expectName("Expected column name in INSERT").text);
            if (!matchText(",")) break;
        }
        expectText(")", "Expected ) after INSERT column list");
    }

    if (!matchText("VALUE") && !matchText("VALUES")) {
        throw std::runtime_error("Expected VALUE or VALUES in INSERT");
    }

    while (!isAtEnd() && !checkText(";")) {
        expectText("(", "Expected ( before row values");
        std::vector<SqlAstValue> row;
        while (!checkText(")")) {
            row.push_back(parseValueToken());
            if (!matchText(",")) break;
        }
        expectText(")", "Expected ) after row values");
        ast.insertRows.push_back(row);
        if (!matchText(",")) break;
    }
    return ast;
}

std::string SqlAstParser::collectUntilTopLevel(const std::string& keyword) {
    int depth = 0;
    std::size_t start = pos;
    while (!isAtEnd()) {
        if (peek().kind == SqlTokenKind::LeftParen) ++depth;
        else if (peek().kind == SqlTokenKind::RightParen) --depth;
        else if (depth == 0 && SqlLexer::toUpper(peek().text) == keyword) break;
        ++pos;
    }
    return tokensToText(start, pos);
}

SqlStatementAst SqlAstParser::parseSelect() {
    SqlStatementAst ast;
    ast.kind = SqlCommandKind::Select;

    std::size_t selectBegin = pos;
    collectUntilTopLevel("FROM");
    std::size_t selectEnd = pos;
    expectText("FROM", "Expected FROM in SELECT");
    ast.primaryName = expectName("Expected table name after FROM").text;

    std::vector<std::vector<SqlToken>> itemLists = splitTokenList(selectBegin, selectEnd);
    for (const std::vector<SqlToken>& itemTokens : itemLists) {
        ast.selectItems.push_back(parseSelectItem(itemTokens));
    }

    if (matchText("WHERE")) {
        ast.where.originalText = tokensToText(pos, tokens.size() - 1);
    }
    return ast;
}

SqlSelectItemAst SqlAstParser::parseSelectItem(const std::vector<SqlToken>& itemTokens) const {
    SqlSelectItemAst item;
    if (itemTokens.empty()) return item;

    std::size_t begin = 0;
    std::size_t end = itemTokens.size();
    if (end >= 2 && itemTokens[begin].kind == SqlTokenKind::LeftParen && itemTokens[end - 1].kind == SqlTokenKind::RightParen) {
        ++begin;
        --end;
    }

    std::size_t asPos = end;
    for (std::size_t i = begin; i < end; ++i) {
        if (SqlLexer::toUpper(itemTokens[i].text) == "AS") {
            asPos = i;
            break;
        }
    }
    if (asPos + 1 < end) item.alias = itemTokens[asPos + 1].text;
    std::size_t exprEnd = (asPos == end) ? end : asPos;

    if (exprEnd == begin + 1 && itemTokens[begin].kind == SqlTokenKind::Star) {
        item.star = true;
        item.columnName = "*";
        if (item.alias.empty()) item.alias = "*";
        return item;
    }

    if (exprEnd >= begin + 4 && itemTokens[begin + 1].kind == SqlTokenKind::LeftParen && itemTokens[exprEnd - 1].kind == SqlTokenKind::RightParen) {
        std::string func = SqlLexer::toUpper(itemTokens[begin].text);
        if (func == "COUNT" || func == "SUM" || func == "AVG") {
            item.aggregate = true;
            item.functionName = func;
            item.columnName = itemTokens[begin + 2].text;
            if (item.alias.empty()) item.alias = func;
            return item;
        }
    }

    item.columnName = itemTokens[begin].text;
    if (item.alias.empty()) item.alias = item.columnName;
    return item;
}

SqlStatementAst SqlAstParser::parseUpdate() {
    SqlStatementAst ast;
    ast.kind = SqlCommandKind::Update;
    ast.primaryName = expectName("Expected table name after UPDATE").text;
    ast.trailingText = tokensToText(pos, tokens.size() - 1);
    return ast;
}

SqlStatementAst SqlAstParser::parseDelete() {
    SqlStatementAst ast;
    ast.kind = SqlCommandKind::DeleteRows;
    expectText("FROM", "Expected FROM after DELETE");
    ast.primaryName = expectName("Expected table name after FROM").text;
    if (matchText("WHERE")) ast.where.originalText = tokensToText(pos, tokens.size() - 1);
    return ast;
}

SqlStatementAst SqlAstParser::parseGrant() {
    SqlStatementAst ast;
    ast.kind = SqlCommandKind::Grant;
    ast.trailingText = tokensToText(pos, tokens.size() - 1);
    return ast;
}

SqlStatementAst SqlAstParser::parseSimpleTwoName(SqlCommandKind kind) {
    SqlStatementAst ast;
    ast.kind = kind;
    ast.primaryName = expectName("Expected first argument").text;
    ast.secondaryName = expectName("Expected second argument").text;
    return ast;
}

SqlStatementAst SqlAstParser::parseOneNameCommand(SqlCommandKind kind) {
    SqlStatementAst ast;
    ast.kind = kind;
    ast.primaryName = expectName("Expected command argument").text;
    return ast;
}

std::string SqlAstParser::tokensToText(std::size_t begin, std::size_t end) const {
    std::string result;
    for (std::size_t i = begin; i < end && i < tokens.size(); ++i) {
        const std::string& text = tokens[i].text;
        bool noSpaceBefore = text == ")" || text == "," || text == ";";
        bool noSpaceAfterPrev = !result.empty() && result[result.size() - 1] == '(';
        if (!result.empty() && !noSpaceBefore && !noSpaceAfterPrev) result += ' ';
        result += text;
    }
    return result;
}

std::vector<std::vector<SqlToken>> SqlAstParser::splitTokenList(std::size_t begin, std::size_t end) const {
    std::vector<std::vector<SqlToken>> result;
    std::vector<SqlToken> current;
    int depth = 0;

    for (std::size_t i = begin; i < end && i < tokens.size(); ++i) {
        if (tokens[i].kind == SqlTokenKind::LeftParen) ++depth;
        if (tokens[i].kind == SqlTokenKind::RightParen) --depth;
        if (tokens[i].kind == SqlTokenKind::Comma && depth == 0) {
            result.push_back(current);
            current.clear();
            continue;
        }
        current.push_back(tokens[i]);
    }
    if (!current.empty()) result.push_back(current);
    return result;
}
