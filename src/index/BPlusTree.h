// BPlusTree.h
#pragma once
#include <vector>
#include <memory>
#include <algorithm>
#include <variant>
#include <cstdint>
#include <string>

using InternString = std::shared_ptr<std::string>;
using IndexKey = std::variant<int, InternString, std::nullptr_t>;

class BPlusTree {
public:
    static constexpr size_t MAX_KEYS = 3;

    struct Node {
        bool is_leaf;
        std::vector<IndexKey> keys;
        std::vector<std::shared_ptr<Node>> children;
        std::vector<uint64_t> positions;
        std::shared_ptr<Node> next;

        Node(bool leaf) : is_leaf(leaf) {}
    };

private:
    std::shared_ptr<Node> root;

    static bool less(const IndexKey& a, const IndexKey& b) {
        if (a.index() != b.index()) return a.index() < b.index();
        if (std::holds_alternative<int>(a))
            return std::get<int>(a) < std::get<int>(b);
        if (std::holds_alternative<InternString>(a))
            return *std::get<InternString>(a) < *std::get<InternString>(b);
        return false;
    }

    static bool equal(const IndexKey& a, const IndexKey& b) {
        if (a.index() != b.index()) return false;
        if (std::holds_alternative<int>(a))
            return std::get<int>(a) == std::get<int>(b);
        if (std::holds_alternative<InternString>(a))
            return *std::get<InternString>(a) == *std::get<InternString>(b);
        return false;
    }

    void split_child(std::shared_ptr<Node> parent, size_t idx) {
        auto child = parent->children[idx];
        auto newnode = std::make_shared<Node>(child->is_leaf);
        size_t mid = MAX_KEYS / 2;

        newnode->keys.assign(child->keys.begin() + mid + 1, child->keys.end());
        child->keys.resize(mid);

        if (child->is_leaf) {
            newnode->positions.assign(child->positions.begin() + mid + 1, child->positions.end());
            child->positions.resize(mid + 1);
            newnode->next = child->next;
            child->next = newnode;
        } else {
            newnode->children.assign(child->children.begin() + mid + 1, child->children.end());
            child->children.resize(mid + 1);
        }

        parent->keys.insert(parent->keys.begin() + idx, child->keys[mid]);
        parent->children.insert(parent->children.begin() + idx + 1, newnode);
    }

    void insert_nonfull(std::shared_ptr<Node> node, const IndexKey& key, uint64_t pos) {
        if (node->is_leaf) {
            auto it = std::lower_bound(node->keys.begin(), node->keys.end(), key,
                [](const IndexKey& a, const IndexKey& b) { return less(a, b); });
            size_t idx = it - node->keys.begin();
            node->keys.insert(it, key);
            node->positions.insert(node->positions.begin() + idx, pos);
        } else {
            size_t i = node->keys.size();
            while (i > 0 && less(key, node->keys[i - 1])) --i;
            if (node->children[i]->keys.size() >= MAX_KEYS) {
                split_child(node, i);
                if (less(node->keys[i], key)) ++i;
            }
            insert_nonfull(node->children[i], key, pos);
        }
    }

    std::shared_ptr<Node> find_leaf(const IndexKey& key) const {
        auto node = root;
        while (!node->is_leaf) {
            size_t i = 0;
            while (i < node->keys.size() && !less(key, node->keys[i])) ++i;
            node = node->children[i];
        }
        return node;
    }

public:
    BPlusTree() : root(std::make_shared<Node>(true)) {}

    void insert(const IndexKey& key, uint64_t pos) {
        if (root->keys.size() >= MAX_KEYS) {
            auto new_root = std::make_shared<Node>(false);
            new_root->children.push_back(root);
            split_child(new_root, 0);
            root = new_root;
        }
        insert_nonfull(root, key, pos);
    }

    std::vector<uint64_t> find(const IndexKey& key) const {
        auto leaf = find_leaf(key);
        while (leaf) {
            for (size_t i = 0; i < leaf->keys.size(); ++i) {
                if (less(key, leaf->keys[i])) return {};
                if (equal(leaf->keys[i], key))
                    return {leaf->positions[i]};
            }
            leaf = leaf->next;
        }
        return {};
    }

    std::vector<uint64_t> range(const IndexKey& start, const IndexKey& end) const {
        std::vector<uint64_t> result;
        auto leaf = find_leaf(start);
        while (leaf) {
            for (size_t i = 0; i < leaf->keys.size(); ++i) {
                if (less(end, leaf->keys[i]) || equal(leaf->keys[i], end))
                    return result;
                if (!less(leaf->keys[i], start))
                    result.push_back(leaf->positions[i]);
            }
            leaf = leaf->next;
        }
        return result;
    }

    uint64_t find_one(const IndexKey& key, uint64_t not_found = UINT64_MAX) const {
        auto vec = find(key);
        return vec.empty() ? not_found : vec[0];
    }
};