#pragma once

#include <algorithm>
#include <cstdint>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

using InternString = std::shared_ptr<std::string>;
using IndexKey = std::variant<int, InternString, std::nullptr_t>;

// B*+-tree index for UNIQUE INDEXED columns.
// Data rows are not duplicated: leaves store only row positions.
class BStarPlusTree {
public:
    static constexpr size_t MAX_KEYS = 4;

    struct Node {
        bool is_leaf;
        std::vector<IndexKey> keys;
        std::vector<std::shared_ptr<Node>> children;
        std::vector<uint64_t> positions;
        std::shared_ptr<Node> next;

        explicit Node(bool leaf) : is_leaf(leaf) {}
    };

private:
    std::shared_ptr<Node> root;

    static bool lessKey(const IndexKey& a, const IndexKey& b) {
        if (a.index() != b.index()) return a.index() < b.index();
        if (std::holds_alternative<int>(a)) {
            return std::get<int>(a) < std::get<int>(b);
        }
        if (std::holds_alternative<InternString>(a)) {
            return *std::get<InternString>(a) < *std::get<InternString>(b);
        }
        return false;
    }

    static bool equalKey(const IndexKey& a, const IndexKey& b) {
        if (a.index() != b.index()) return false;
        if (std::holds_alternative<int>(a)) {
            return std::get<int>(a) == std::get<int>(b);
        }
        if (std::holds_alternative<InternString>(a)) {
            return *std::get<InternString>(a) == *std::get<InternString>(b);
        }
        return true;
    }

    static bool greaterOrEqual(const IndexKey& a, const IndexKey& b) {
        return !lessKey(a, b);
    }

    static const IndexKey& firstKey(const std::shared_ptr<Node>& node) {
        if (node->keys.empty()) {
            throw std::runtime_error("B*+ tree invariant violation: empty child");
        }
        return node->keys.front();
    }

    static void refreshSeparators(const std::shared_ptr<Node>& parent) {
        parent->keys.clear();
        for (size_t i = 1; i < parent->children.size(); ++i) {
            parent->keys.push_back(firstKey(parent->children[i]));
        }
    }

    std::shared_ptr<Node> findLeaf(const IndexKey& key,
                                   std::vector<std::pair<std::shared_ptr<Node>, size_t>>* path = nullptr) const {
        auto node = root;
        while (!node->is_leaf) {
            size_t idx = 0;
            while (idx < node->keys.size() && greaterOrEqual(key, node->keys[idx])) {
                ++idx;
            }
            if (path) path->push_back({node, idx});
            node = node->children[idx];
        }
        return node;
    }

    void insertInLeaf(const std::shared_ptr<Node>& leaf, const IndexKey& key, uint64_t pos) {
        auto it = std::lower_bound(leaf->keys.begin(), leaf->keys.end(), key,
                                   [](const IndexKey& a, const IndexKey& b) { return lessKey(a, b); });
        size_t idx = static_cast<size_t>(it - leaf->keys.begin());
        if (it != leaf->keys.end() && equalKey(*it, key)) {
            throw std::runtime_error("Duplicate value for UNIQUE INDEXED column");
        }
        leaf->keys.insert(it, key);
        leaf->positions.insert(leaf->positions.begin() + static_cast<long>(idx), pos);
    }

    void redistributeLeaves(const std::shared_ptr<Node>& parent, size_t leftIdx, size_t rightIdx) {
        auto left = parent->children[leftIdx];
        auto right = parent->children[rightIdx];
        std::vector<IndexKey> keys;
        std::vector<uint64_t> positions;
        keys.reserve(left->keys.size() + right->keys.size());
        positions.reserve(left->positions.size() + right->positions.size());

        for (size_t i = 0; i < left->keys.size(); ++i) {
            keys.push_back(left->keys[i]);
            positions.push_back(left->positions[i]);
        }
        for (size_t i = 0; i < right->keys.size(); ++i) {
            keys.push_back(right->keys[i]);
            positions.push_back(right->positions[i]);
        }

        size_t leftSize = keys.size() / 2;
        left->keys.assign(keys.begin(), keys.begin() + static_cast<long>(leftSize));
        left->positions.assign(positions.begin(), positions.begin() + static_cast<long>(leftSize));
        right->keys.assign(keys.begin() + static_cast<long>(leftSize), keys.end());
        right->positions.assign(positions.begin() + static_cast<long>(leftSize), positions.end());
        refreshSeparators(parent);
    }

    void splitLeafTwo(const std::shared_ptr<Node>& leaf,
                      const std::vector<std::pair<std::shared_ptr<Node>, size_t>>& path) {
        auto right = std::make_shared<Node>(true);
        size_t mid = (leaf->keys.size() + 1) / 2;

        right->keys.assign(leaf->keys.begin() + static_cast<long>(mid), leaf->keys.end());
        right->positions.assign(leaf->positions.begin() + static_cast<long>(mid), leaf->positions.end());
        leaf->keys.resize(mid);
        leaf->positions.resize(mid);

        right->next = leaf->next;
        leaf->next = right;

        if (path.empty()) {
            auto newRoot = std::make_shared<Node>(false);
            newRoot->children.push_back(leaf);
            newRoot->children.push_back(right);
            refreshSeparators(newRoot);
            root = newRoot;
            return;
        }

        auto parent = path.back().first;
        size_t childIdx = path.back().second;
        parent->children.insert(parent->children.begin() + static_cast<long>(childIdx + 1), right);
        refreshSeparators(parent);
        fixInternalOverflow(path);
    }

    // B* idea for leaves: if a full sibling exists, split two full leaves into three leaves.
    // This keeps nodes denser than a regular B+ two-way split.
    bool splitLeafThreeWithRightSibling(const std::shared_ptr<Node>& leaf,
                                        const std::vector<std::pair<std::shared_ptr<Node>, size_t>>& path) {
        if (path.empty()) return false;
        auto parent = path.back().first;
        size_t idx = path.back().second;
        if (idx + 1 >= parent->children.size()) return false;

        auto right = parent->children[idx + 1];
        if (!right->is_leaf || right->keys.size() <= MAX_KEYS) return false;

        std::vector<IndexKey> keys;
        std::vector<uint64_t> positions;
        for (size_t i = 0; i < leaf->keys.size(); ++i) {
            keys.push_back(leaf->keys[i]);
            positions.push_back(leaf->positions[i]);
        }
        for (size_t i = 0; i < right->keys.size(); ++i) {
            keys.push_back(right->keys[i]);
            positions.push_back(right->positions[i]);
        }

        auto middle = std::make_shared<Node>(true);
        size_t a = keys.size() / 3;
        size_t b = (keys.size() * 2) / 3;

        leaf->keys.assign(keys.begin(), keys.begin() + static_cast<long>(a));
        leaf->positions.assign(positions.begin(), positions.begin() + static_cast<long>(a));
        middle->keys.assign(keys.begin() + static_cast<long>(a), keys.begin() + static_cast<long>(b));
        middle->positions.assign(positions.begin() + static_cast<long>(a), positions.begin() + static_cast<long>(b));
        right->keys.assign(keys.begin() + static_cast<long>(b), keys.end());
        right->positions.assign(positions.begin() + static_cast<long>(b), positions.end());

        middle->next = right;
        leaf->next = middle;
        parent->children.insert(parent->children.begin() + static_cast<long>(idx + 1), middle);
        refreshSeparators(parent);
        fixInternalOverflow(path);
        return true;
    }

    void fixLeafOverflow(const std::shared_ptr<Node>& leaf,
                         const std::vector<std::pair<std::shared_ptr<Node>, size_t>>& path) {
        if (leaf->keys.size() <= MAX_KEYS) return;

        if (!path.empty()) {
            auto parent = path.back().first;
            size_t idx = path.back().second;

            if (idx > 0 && parent->children[idx - 1]->is_leaf &&
                parent->children[idx - 1]->keys.size() < MAX_KEYS) {
                redistributeLeaves(parent, idx - 1, idx);
                return;
            }
            if (idx + 1 < parent->children.size() && parent->children[idx + 1]->is_leaf &&
                parent->children[idx + 1]->keys.size() < MAX_KEYS) {
                redistributeLeaves(parent, idx, idx + 1);
                return;
            }
            if (idx + 1 < parent->children.size() && parent->children[idx + 1]->is_leaf &&
                parent->children[idx + 1]->keys.size() >= MAX_KEYS) {
                if (splitLeafThreeWithRightSibling(leaf, path)) return;
            }
        }

        splitLeafTwo(leaf, path);
    }

    void splitInternal(const std::shared_ptr<Node>& node,
                       const std::vector<std::pair<std::shared_ptr<Node>, size_t>>& path) {
        auto right = std::make_shared<Node>(false);
        size_t midChild = node->children.size() / 2;
        right->children.assign(node->children.begin() + static_cast<long>(midChild), node->children.end());
        node->children.resize(midChild);
        refreshSeparators(node);
        refreshSeparators(right);

        if (path.empty()) {
            auto newRoot = std::make_shared<Node>(false);
            newRoot->children.push_back(node);
            newRoot->children.push_back(right);
            refreshSeparators(newRoot);
            root = newRoot;
            return;
        }

        auto parent = path.back().first;
        size_t idx = path.back().second;
        parent->children.insert(parent->children.begin() + static_cast<long>(idx + 1), right);
        refreshSeparators(parent);
        fixInternalOverflow(path);
    }

    void fixInternalOverflow(std::vector<std::pair<std::shared_ptr<Node>, size_t>> path) {
        while (!path.empty()) {
            auto node = path.back().first;
            path.pop_back();
            if (node->keys.size() <= MAX_KEYS) return;
            splitInternal(node, path);
        }
        if (!root->is_leaf && root->keys.size() > MAX_KEYS) {
            splitInternal(root, {});
        }
    }

public:
    BStarPlusTree() : root(std::make_shared<Node>(true)) {}

    void insert(const IndexKey& key, uint64_t pos) {
        if (std::holds_alternative<std::nullptr_t>(key)) {
            throw std::runtime_error("Indexed key cannot be NULL");
        }
        if (find_one(key) != std::numeric_limits<uint64_t>::max()) {
            throw std::runtime_error("Duplicate value for UNIQUE INDEXED column");
        }

        std::vector<std::pair<std::shared_ptr<Node>, size_t>> path;
        auto leaf = findLeaf(key, &path);
        insertInLeaf(leaf, key, pos);
        fixLeafOverflow(leaf, path);
    }

    std::vector<uint64_t> find(const IndexKey& key) const {
        if (std::holds_alternative<std::nullptr_t>(key)) return {};
        auto leaf = findLeaf(key);
        for (size_t i = 0; i < leaf->keys.size(); ++i) {
            if (equalKey(leaf->keys[i], key)) return {leaf->positions[i]};
            if (lessKey(key, leaf->keys[i])) break;
        }
        return {};
    }

    std::vector<uint64_t> range(const IndexKey& start, const IndexKey& end) const {
        std::vector<uint64_t> result;
        auto leaf = findLeaf(start);
        while (leaf) {
            for (size_t i = 0; i < leaf->keys.size(); ++i) {
                if (!lessKey(leaf->keys[i], start)) {
                    if (!lessKey(leaf->keys[i], end)) return result;
                    result.push_back(leaf->positions[i]);
                }
            }
            leaf = leaf->next;
        }
        return result;
    }

    uint64_t find_one(const IndexKey& key, uint64_t not_found = std::numeric_limits<uint64_t>::max()) const {
        auto found = find(key);
        return found.empty() ? not_found : found.front();
    }
};
