// DBMS.cpp
#include "core/DBMS.h"
#include "utils/ManualFileSystem.h"

void DBMS::createDB(const std::string& name) {
    std::string dbPath = dataPath + "/" + name;
    ManualFileSystem::createDirectories(dbPath);
    Database db;
    db.name = name;
    db.path = dbPath;
    dbs[name] = std::move(db);
}

void DBMS::dropDB(const std::string& name) {
    if (!dbs.count(name))
        throw std::runtime_error("Database not found: " + name);
    if (current == &dbs[name])
        current = nullptr;
    std::string dbPath = dataPath + "/" + name;
    ManualFileSystem::removeAll(dbPath);
    dbs.erase(name);
}

void DBMS::useDB(const std::string& name) {
    if (!dbs.count(name))
        throw std::runtime_error("Database not found: " + name);
    current = &dbs[name];
}

void DBMS::loadAllDatabases() {
    if (!ManualFileSystem::exists(dataPath)) return;

    ManualFileSystem::DirectoryReader reader(dataPath);
    if (!reader.isOpen()) return;

    std::string entryName;
    bool isDir = false;
    while (reader.next(entryName, isDir)) {
        if (!isDir) continue;

        Database db;
        db.name = entryName;
        db.path = dataPath + "/" + entryName;
        db.loadAll();
        dbs[entryName] = std::move(db);
    }
}