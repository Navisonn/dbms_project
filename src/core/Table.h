// Table.h
#pragma once
#include "core/Row.h"
#include "index/BStarPlusTree.h"
#include <vector>
#include <string>
#include <unordered_map>
#include <memory>
#include <stdexcept>
#include <fstream>
#include <optional>

struct Column {
    std::string name;
    Type type;
    bool notNull = false;
    bool indexed = false;
    std::optional<Value> defaultValue;  // Доп 10
};

class Table {
public:
    std::string name;
    std::vector<Column> columns;
    std::vector<Row> rows;
    std::unordered_map<std::string, std::unique_ptr<BStarPlusTree>> indexes;

    Table();
    Table(std::string name, std::vector<Column> cols);

    void insert(const std::vector<Value>& vals);
    void selectAll() const;

    std::vector<Row> selectWhere(size_t col_idx, const Value& val,
                                  const std::string& op = "==") const;
    size_t updateWhere(const std::string& setCol, const Value& newVal,
                        const std::string& whereCol, const Value& whereVal,
                        const std::string& op = "==");
    size_t deleteWhere(const std::string& colName, const Value& val,
                        const std::string& op = "==");
    int getColumnIndex(const std::string& name) const;

    void save(const std::string& path) const;
    void load(const std::string& path);
    void setPath(const std::string& path) { filePath = path; }

    void rebuildAllIndexes();
    bool compareVal(const Value& a, const Value& b, const std::string& op) const;
    void saveToDisk() { if (!filePath.empty()) save(filePath); }

private:
    std::string filePath;
    void rebuildIndex(const std::string& colName);
};