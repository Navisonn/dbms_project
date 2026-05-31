#pragma once

#include "core/Row.h"
#include <string>
#include <vector>

// AST для SQL-команд. Пока он используется как промежуточный слой
// между lexer и старым executor, но структура уже позволяет постепенно
// переносить выполнение команд из строкового парсинга в обход дерева.

enum class SqlCommandKind {
    Unknown,
    RegisterUser,
    LoginUser,
    CreateDatabase,
    DropDatabase,
    UseDatabase,
    CreateTable,
    DropTable,
    Insert,
    Select,
    Update,
    DeleteRows,
    Grant,
    CreateGroup,
    AddUserToGroup,
    SetDefaultRights,
    RunAsync,
    CheckTask,
    TaskResult,
    Metrics,
    AddStorage,
    RemoveStorage,
    StorageNodes
};

enum class SqlAstValueKind {
    NullValue,
    IntValue,
    StringValue,
    IdentifierValue,
    StarValue
};

struct SqlAstValue {
    SqlAstValueKind kind = SqlAstValueKind::NullValue;
    std::string text;
    int intValue = 0;
};

struct SqlColumnDefinitionAst {
    std::string name;
    std::string typeName;
    bool notNull = false;
    bool indexed = false;
    bool hasDefault = false;
    SqlAstValue defaultValue;
};

struct SqlSelectItemAst {
    std::string functionName;
    std::string columnName;
    std::string alias;
    bool aggregate = false;
    bool star = false;
};

struct SqlConditionAst {
    std::string originalText;
};

struct SqlStatementAst {
    SqlCommandKind kind = SqlCommandKind::Unknown;
    std::string primaryName;
    std::string secondaryName;
    std::string rawQuery;
    std::string trailingText;

    std::vector<SqlColumnDefinitionAst> columns;
    std::vector<std::string> insertColumns;
    std::vector<std::vector<SqlAstValue>> insertRows;
    std::vector<SqlSelectItemAst> selectItems;
    SqlConditionAst where;
};
