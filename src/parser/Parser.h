#pragma once
#include <string>
#include "core/DBMS.h"

class Parser {
public:
    static void execute(const std::string& query, DBMS& dbms);
    static void executeAs(const std::string& query, DBMS& dbms, const std::string& username);
    void rebuildAllIndexes();
    bool compareVal(const Value& a, const Value& b, const std::string& op) const;
    void saveToDisk();
};