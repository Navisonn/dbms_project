// DBMS.h
#pragma once
#include "core/Database.h"
#include <unordered_map>
#include <string>
#include <stdexcept>
#include "utils/ManualFileSystem.h"

class DBMS {
public:
    std::unordered_map<std::string, Database> dbs;
    Database* current = nullptr;
    std::string dataPath = "data";

    DBMS() {
        ManualFileSystem::createDirectories(dataPath);
        loadAllDatabases();
    }

    void createDB(const std::string& name);
    void dropDB(const std::string& name);
    void useDB(const std::string& name);

private:
    void loadAllDatabases();
};