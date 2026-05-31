// Database.h
#pragma once
#include "core/Table.h"
#include <unordered_map>
#include <string>
#include <stdexcept>

class Database {
public:
    std::string name;
    std::string path; // путь к папке БД
    std::unordered_map<std::string, Table> tables;

    void createTable(const std::string& name, std::vector<Column> cols);
    void dropTable(const std::string& name);
    Table& getTable(const std::string& name);
    void saveAll();
    void loadAll();
};