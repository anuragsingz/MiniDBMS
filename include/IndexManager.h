#ifndef MINIDBMS_INDEX_MANAGER_H
#define MINIDBMS_INDEX_MANAGER_H

#include "Types.h"

#include <cstddef>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace minidb {

// ============================================================================
// Hash-based index for O(1) average equality lookup (PK / UNIQUE columns)
// ============================================================================
class HashIndex {
public:
    bool insert(const Value& key, size_t rowId);
    bool find(const Value& key, size_t& outRowId) const;
    void erase(const Value& key);
    void clear();
    size_t size() const { return map_.size(); }

private:
    std::unordered_map<std::string, size_t> map_;
};

// ============================================================================
// Real textbook B-Tree index (minimum degree t = 3 => up to 5 keys/node)
// Supports O(log n) exact search, insertion with node splits, removal, and
// ordered range scans (>, >=, <, <=) — ideal for PRIMARY KEY indexing!
// ============================================================================
class BTreeIndex {
public:
    explicit BTreeIndex(int minDegree = 3);

    bool insert(const Value& key, size_t rowId);
    bool find(const Value& key, size_t& outRowId) const;
    void erase(const Value& key);
    void clear();

    // Collect row IDs matching range comparison (>, >=, <, <=, =)
    void rangeQuery(CompareOp op, const Value& target, std::vector<size_t>& outRowIds) const;
    size_t size() const { return count_; }
    int minDegree() const { return t_; }

private:
    struct Entry {
        Value key;
        size_t rowId;
        Entry() : rowId(0) {}
        Entry(const Value& k, size_t id) : key(k), rowId(id) {}
    };

    struct Node {
        bool isLeaf;
        std::vector<Entry> entries;
        std::vector<std::unique_ptr<Node>> children;

        explicit Node(bool leaf) : isLeaf(leaf) {}
    };

    int t_;
    size_t count_;
    std::unique_ptr<Node> root_;

    void splitChild(Node* parent, size_t index);
    void insertNonFull(Node* node, const Entry& entry);
    bool searchNode(const Node* node, const Value& key, size_t& outRowId) const;
    void rangeNode(const Node* node, CompareOp op, const Value& target, std::vector<size_t>& outRowIds) const;
    void collectInOrder(const Node* node, std::vector<Entry>& out) const;
};

// ============================================================================
// IndexManager coordinates one B-Tree PK index + Hash UNIQUE indexes per table
// ============================================================================
class IndexManager {
public:
    IndexManager();

    void configure(const std::vector<Column>& columns);
    bool hasPrimaryKeyIndex() const { return pkColumnIndex_ >= 0; }
    int primaryKeyColumnIndex() const { return pkColumnIndex_; }
    const std::string& primaryKeyColumnName() const { return pkColumnName_; }

    bool hasUniqueIndex(size_t colIdx) const;
    bool checkConstraintsBeforeInsert(const std::vector<Value>& values) const;
    void indexRow(size_t rowId, const std::vector<Value>& values);
    void removeRow(const std::vector<Value>& values);
    void rebuild(const std::vector<Row>& rows);
    void clear();

    bool findByPrimaryKey(const Value& key, size_t& outRowId) const;
    void rangeByPrimaryKey(CompareOp op, const Value& key, std::vector<size_t>& outRowIds) const;
    bool findByUniqueColumn(size_t colIdx, const Value& key, size_t& outRowId) const;

    std::vector<std::string> describeIndexes(const std::vector<Column>& columns) const;

private:
    int pkColumnIndex_;
    std::string pkColumnName_;
    BTreeIndex pkTree_;
    std::unordered_map<size_t, HashIndex> uniqueIndexes_;
};

} // namespace minidb

#endif // MINIDBMS_INDEX_MANAGER_H
