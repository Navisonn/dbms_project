// Row.h
#pragma once
#include <vector>
#include <variant>
#include <string>
#include <cstdint>
#include <memory>
#include <unordered_set>
#include "utils/ManualCrypto.h"

enum class Type {
    INT,
    STRING,
    NULLTYPE
};

using InternString = std::shared_ptr<std::string>;
using Value = std::variant<int, InternString, std::nullptr_t>;

struct Row {
    std::vector<Value> values;
};

class StringPool {
public:
    static InternString intern(const std::string& s) {
        // Создаём временный shared_ptr для поиска
        auto tmp = std::make_shared<std::string>(s);
        auto it = pool_.find(tmp);
        if (it != pool_.end()) {
            return *it;
        }
        pool_.insert(tmp);
        return tmp;
    }

    static size_t size() { return pool_.size(); }

private:
    struct Hash {
        size_t operator()(const InternString& p) const {
            return static_cast<size_t>(ManualCrypto::hash64(*p));
        }
    };
    struct Equal {
        bool operator()(const InternString& a, const InternString& b) const {
            return *a == *b;
        }
    };
    static std::unordered_set<InternString, Hash, Equal> pool_;
};