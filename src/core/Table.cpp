// Table.cpp
#include "core/Table.h"
#include <iostream>
#include <fstream>
#include "utils/ManualString.h"

Table::Table() {}

Table::Table(std::string name, std::vector<Column> cols)
    : name(name), columns(cols) {
    for (const auto& col : columns) {
        if (col.indexed) {
            indexes[col.name] = std::make_unique<BStarPlusTree>();
        }
    }
}

int Table::getColumnIndex(const std::string& name) const {
    for (size_t i = 0; i < columns.size(); ++i) {
        if (columns[i].name == name) return static_cast<int>(i);
    }
    throw std::runtime_error("Column not found: " + name);
}

void Table::insert(const std::vector<Value>& vals) {
    if (vals.size() != columns.size())
        throw std::runtime_error("Column count mismatch");

    for (size_t i = 0; i < columns.size(); ++i) {
        bool isNull = std::holds_alternative<std::nullptr_t>(vals[i]);
        if (columns[i].notNull && isNull)
            throw std::runtime_error("Column '" + columns[i].name + "' is NOT NULL");
        if (columns[i].indexed && isNull)
            throw std::runtime_error("Indexed column '" + columns[i].name + "' cannot be NULL");
    }

    Row row{vals};
    rows.push_back(row);
    uint64_t pos = rows.size() - 1;

    for (size_t i = 0; i < columns.size(); ++i) {
        if (columns[i].indexed && indexes.count(columns[i].name)) {
            indexes[columns[i].name]->insert(vals[i], pos);
        }
    }

    saveToDisk();
}

void Table::selectAll() const {
    for (const auto& col : columns)
        std::cout << col.name << "\t";
    std::cout << "\n";

    for (const auto& row : rows) {
        for (const auto& val : row.values) {
            std::visit([](auto&& arg) {
                using T = std::decay_t<decltype(arg)>;
                if constexpr (std::is_same_v<T, int>)
                    std::cout << arg;
                else if constexpr (std::is_same_v<T, InternString>)
                    std::cout << *arg;
                else if constexpr (std::is_same_v<T, std::nullptr_t>)
                    std::cout << "NULL";
                std::cout << "\t";
            }, val);
        }
        std::cout << "\n";
    }
}

bool Table::compareVal(const Value& a, const Value& b, const std::string& op) const {
    bool aNull = std::holds_alternative<std::nullptr_t>(a);
    bool bNull = std::holds_alternative<std::nullptr_t>(b);
    if (aNull || bNull) {
        if (op == "==") return aNull && bNull;
        if (op == "!=") return aNull != bNull;
        return false;
    }

    if (op == "==") return a == b;
    if (op == "!=") return !(a == b);

    if (std::holds_alternative<int>(a) && std::holds_alternative<int>(b)) {
        int ia = std::get<int>(a), ib = std::get<int>(b);
        if (op == "<")  return ia < ib;
        if (op == ">")  return ia > ib;
        if (op == "<=") return ia <= ib;
        if (op == ">=") return ia >= ib;
    }

    if (std::holds_alternative<InternString>(a) && std::holds_alternative<InternString>(b)) {
        const auto& sa = *std::get<InternString>(a);
        const auto& sb = *std::get<InternString>(b);
        if (op == "<")  return sa < sb;
        if (op == ">")  return sa > sb;
        if (op == "<=") return sa <= sb;
        if (op == ">=") return sa >= sb;
    }

    return false;
}

std::vector<Row> Table::selectWhere(size_t col_idx, const Value& val,
                                     const std::string& op) const {
    if (col_idx >= columns.size())
        throw std::runtime_error("Column index out of range");

    const auto& colName = columns[col_idx].name;

    if (indexes.count(colName) && op == "==") {
        auto positions = indexes.at(colName)->find(val);
        std::vector<Row> result;
        for (auto pos : positions) {
            if (pos < rows.size()) result.push_back(rows[pos]);
        }
        return result;
    }

    std::vector<Row> result;
    for (const auto& row : rows) {
        if (col_idx < row.values.size() && compareVal(row.values[col_idx], val, op)) {
            result.push_back(row);
        }
    }
    return result;
}

size_t Table::updateWhere(const std::string& setCol, const Value& newVal,
                           const std::string& whereCol, const Value& whereVal,
                           const std::string& op) {
    int whereIdx = getColumnIndex(whereCol);
    int setIdx = getColumnIndex(setCol);
    size_t count = 0;

    for (auto& row : rows) {
        if (whereIdx < static_cast<int>(row.values.size()) &&
            compareVal(row.values[whereIdx], whereVal, op)) {
            row.values[setIdx] = newVal;
            ++count;
        }
    }

    if (count > 0) {
        rebuildAllIndexes();
        saveToDisk();
    }

    return count;
}

size_t Table::deleteWhere(const std::string& colName, const Value& val,
                           const std::string& op) {
    int idx = getColumnIndex(colName);
    size_t count = 0;

    std::vector<Row> kept;
    kept.reserve(rows.size());
    for (const Row& row : rows) {
        bool shouldDelete = idx < static_cast<int>(row.values.size()) &&
                            compareVal(row.values[idx], val, op);
        if (shouldDelete) {
            ++count;
        } else {
            kept.push_back(row);
        }
    }
    rows.swap(kept);

    if (count > 0) {
        rebuildAllIndexes();
        saveToDisk();
    }

    return count;
}

void Table::rebuildIndex(const std::string& colName) {
    if (!indexes.count(colName)) return;
    indexes[colName] = std::make_unique<BStarPlusTree>();
    int idx = getColumnIndex(colName);
    for (size_t i = 0; i < rows.size(); ++i) {
        if (idx < static_cast<int>(rows[i].values.size())) {
            indexes[colName]->insert(rows[i].values[idx], i);
        }
    }
}

void Table::rebuildAllIndexes() {
    for (auto& [name, tree] : indexes) {
        rebuildIndex(name);
    }
}

// -------------------- СОХРАНЕНИЕ И ЗАГРУЗКА --------------------

static void writeValue(std::ofstream& out, const Value& val) {
    if (std::holds_alternative<int>(val)) {
        out << "I" << std::get<int>(val);
    } else if (std::holds_alternative<InternString>(val)) {
        const auto& s = *std::get<InternString>(val);
        out << "S" << s.size() << ":" << s;
    } else {
        out << "N";
    }
}

static Value readValue(std::ifstream& in) {
    char type;
    in >> type;
    if (type == 'I') {
        int v;
        in >> v;
        return v;
    } else if (type == 'S') {
        size_t len;
        char colon;
        in >> len >> colon;
        std::string s(len, '\0');
        in.read(&s[0], len);
        return StringPool::intern(s);
    } else {
        return nullptr;
    }
}

static Value readValueFromText(const std::string& text) {
    if (text.empty() || text[0] == 'N') return nullptr;
    if (text[0] == 'I') {
        int parsed = 0;
        ManualString::parseInt(text.substr(1), parsed);
        return parsed;
    }
    if (text[0] == 'S') {
        std::size_t colon = text.find(':');
        if (colon == std::string::npos) return StringPool::intern("");
        int len = 0;
        ManualString::parseInt(text.substr(1, colon - 1), len);
        std::string payload = text.substr(colon + 1);
        if (len >= 0 && static_cast<std::size_t>(len) < payload.size()) {
            payload = payload.substr(0, static_cast<std::size_t>(len));
        }
        return StringPool::intern(payload);
    }
    return nullptr;
}

static bool readWord(const std::string& line, std::size_t& pos, std::string& out) {
    while (pos < line.size() && line[pos] == ' ') ++pos;
    if (pos >= line.size()) return false;
    std::size_t start = pos;
    while (pos < line.size() && line[pos] != ' ') ++pos;
    out = line.substr(start, pos - start);
    return true;
}

void Table::save(const std::string& path) const {
    std::ofstream out(path, std::ios::binary);
    if (!out.is_open()) throw std::runtime_error("Cannot save table: " + path);

    out << columns.size() << "\n";
    for (const auto& col : columns) {
        out << col.name << " " << static_cast<int>(col.type) << " "
            << col.notNull << " " << col.indexed << " ";
        if (col.defaultValue.has_value()) {
            writeValue(out, col.defaultValue.value());
        } else {
            out << "X";
        }
        out << "\n";
    }

    out << rows.size() << "\n";
    for (const auto& row : rows) {
        for (const auto& val : row.values) {
            writeValue(out, val);
        }
        out << "\n";
    }

    out.close();
}

void Table::load(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) throw std::runtime_error("Cannot load table: " + path);

    filePath = path;

    size_t colCount;
    in >> colCount;
    in.ignore();

    columns.clear();
    for (size_t i = 0; i < colCount; ++i) {
        std::string line;
        std::getline(in, line);

        Column col;
        std::size_t pos = 0;
        std::string typeText, notNullText, indexedText, defaultText;
        readWord(line, pos, col.name);
        readWord(line, pos, typeText);
        readWord(line, pos, notNullText);
        readWord(line, pos, indexedText);

        int typeInt = 0;
        int notNullInt = 0;
        int indexedInt = 0;
        ManualString::parseInt(typeText, typeInt);
        ManualString::parseInt(notNullText, notNullInt);
        ManualString::parseInt(indexedText, indexedInt);

        col.type = static_cast<Type>(typeInt);
        col.notNull = (notNullInt != 0);
        col.indexed = (indexedInt != 0);

        while (pos < line.size() && line[pos] == ' ') ++pos;
        defaultText = (pos < line.size()) ? line.substr(pos) : "X";
        if (defaultText != "X") {
            col.defaultValue = readValueFromText(defaultText);
        }

        columns.push_back(col);
    }

    indexes.clear();
    for (const auto& col : columns) {
        if (col.indexed) {
            indexes[col.name] = std::make_unique<BStarPlusTree>();
        }
    }

    size_t rowCount;
    in >> rowCount;
    in.ignore();

    rows.clear();
    for (size_t i = 0; i < rowCount; ++i) {
        Row row;
        for (size_t j = 0; j < colCount; ++j) {
            row.values.push_back(readValue(in));
        }
        in.ignore();
        rows.push_back(row);
    }

    for (size_t i = 0; i < rows.size(); ++i) {
        for (size_t j = 0; j < columns.size(); ++j) {
            if (columns[j].indexed && indexes.count(columns[j].name)) {
                indexes[columns[j].name]->insert(rows[i].values[j], i);
            }
        }
    }

    in.close();
}