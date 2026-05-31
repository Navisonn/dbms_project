#pragma once

#include "parser/SqlAst.h"
#include "parser/SqlToken.h"
#include <string>
#include <vector>

// Ручной синтаксический парсер верхнего уровня.
// Он не выполняет запросы, а строит AST: тип команды, имена таблиц/БД,
// список колонок, список SELECT-выражений и WHERE как отдельный фрагмент.
class SqlAstParser {
public:
    explicit SqlAstParser(const std::string& queryText);
    SqlStatementAst parseStatement();

private:
    std::string original;
    std::vector<SqlToken> tokens;
    std::size_t pos = 0;

    const SqlToken& peek() const;
    const SqlToken& previous() const;
    bool isAtEnd() const;
    bool checkText(const std::string& text) const;
    bool matchText(const std::string& text);
    bool matchKind(SqlTokenKind kind);
    const SqlToken& consume();
    const SqlToken& expectText(const std::string& text, const std::string& message);
    const SqlToken& expectName(const std::string& message);

    SqlStatementAst parseRegister();
    SqlStatementAst parseLogin();
    SqlStatementAst parseCreate();
    SqlStatementAst parseDrop();
    SqlStatementAst parseUse();
    SqlStatementAst parseInsert();
    SqlStatementAst parseSelect();
    SqlStatementAst parseUpdate();
    SqlStatementAst parseDelete();
    SqlStatementAst parseGrant();
    SqlStatementAst parseSimpleTwoName(SqlCommandKind kind);
    SqlStatementAst parseOneNameCommand(SqlCommandKind kind);

    SqlColumnDefinitionAst parseColumnDefinition();
    SqlAstValue parseValueToken();
    SqlSelectItemAst parseSelectItem(const std::vector<SqlToken>& itemTokens) const;
    std::string collectUntilTopLevel(const std::string& keyword);
    std::string tokensToText(std::size_t begin, std::size_t end) const;
    std::vector<std::vector<SqlToken>> splitTokenList(std::size_t begin, std::size_t end) const;
};
