// Database.cpp
#include "core/Database.h"
#include "utils/ManualFileSystem.h"
#include "utils/ManualString.h"

void Database::createTable(const std::string& name, std::vector<Column> cols) {
    Table t(name, cols);
    if (!path.empty()) {
        ManualFileSystem::createDirectories(path);
        t.setPath(path + "/" + name + ".tbl");
        t.save(path + "/" + name + ".tbl");
    }
    tables[name] = std::move(t);
}

void Database::dropTable(const std::string& name) {
    if (!tables.count(name))
        throw std::runtime_error("Table not found: " + name);
    if (!path.empty()) {
        std::string filePath = path + "/" + name + ".tbl";
        ManualFileSystem::removeFile(filePath);
    }
    tables.erase(name);
}

Table& Database::getTable(const std::string& name) {
    if (!tables.count(name))
        throw std::runtime_error("Table not found: " + name);
    return tables[name];
}

void Database::saveAll() {
    for (auto& [name, table] : tables) {
        if (!path.empty()) {
            table.save(path + "/" + name + ".tbl");
        }
    }
}

void Database::loadAll() {
    if (path.empty()) return;
    if (!ManualFileSystem::exists(path)) return;

    ManualFileSystem::DirectoryReader reader(path);
    if (!reader.isOpen()) return;

    std::string entryName;
    bool isDir = false;
    while (reader.next(entryName, isDir)) {
        if (isDir) continue;
        if (!ManualString::endsWith(entryName, ".tbl")) continue;

        std::string tableName = entryName.substr(0, entryName.size() - 4);
        Table t;
        t.load(path + "/" + entryName);
        t.name = tableName;
        tables[tableName] = std::move(t);
    }
}