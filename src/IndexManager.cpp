#include "IndexManager.h"
#include "ErrorHandler.h"

namespace minidb {

// -------------------- HashIndex --------------------
bool HashIndex::insert(const Value& key, size_t rowId) {
    if (key.isNull()) return true;
    std::string k = key.toKeyString();
    if (map_.find(k) != map_.end()) {
        return false;
    }
    map_[k] = rowId;
    return true;
}

bool HashIndex::find(const Value& key, size_t& outRowId) const {
    if (key.isNull()) return false;
    auto it = map_.find(key.toKeyString());
    if (it == map_.end()) return false;
    outRowId = it->second;
    return true;
}

void HashIndex::erase(const Value& key) {
    if (key.isNull()) return;
    map_.erase(key.toKeyString());
}

void HashIndex::clear() {
    map_.clear();
}

// -------------------- BTreeIndex --------------------
BTreeIndex::BTreeIndex(int minDegree)
    : t_(minDegree < 2 ? 2 : minDegree), count_(0), root_(new Node(true)) {}

void BTreeIndex::clear() {
    root_.reset(new Node(true));
    count_ = 0;
}

bool BTreeIndex::searchNode(const Node* node, const Value& key, size_t& outRowId) const {
    if (!node) return false;
    size_t i = 0;
    while (i < node->entries.size() && key > node->entries[i].key) {
        ++i;
    }
    if (i < node->entries.size() && key == node->entries[i].key) {
        outRowId = node->entries[i].rowId;
        return true;
    }
    if (node->isLeaf) return false;
    return searchNode(node->children[i].get(), key, outRowId);
}

bool BTreeIndex::find(const Value& key, size_t& outRowId) const {
    if (key.isNull()) return false;
    return searchNode(root_.get(), key, outRowId);
}

void BTreeIndex::splitChild(Node* parent, size_t index) {
    Node* full = parent->children[index].get();
    std::unique_ptr<Node> right(new Node(full->isLeaf));

    size_t mid = static_cast<size_t>(t_ - 1);
    Entry median = full->entries[mid];

    // Copy upper t-1 entries to right sibling
    for (size_t j = mid + 1; j < full->entries.size(); ++j) {
        right->entries.push_back(full->entries[j]);
    }
    full->entries.resize(mid);

    // Move upper t children if internal node
    if (!full->isLeaf) {
        for (size_t j = static_cast<size_t>(t_); j < full->children.size(); ++j) {
            right->children.push_back(std::move(full->children[j]));
        }
        full->children.resize(static_cast<size_t>(t_));
    }

    parent->children.insert(parent->children.begin() + static_cast<long>(index + 1), std::move(right));
    parent->entries.insert(parent->entries.begin() + static_cast<long>(index), median);
}

void BTreeIndex::insertNonFull(Node* node, const Entry& entry) {
    size_t i = node->entries.size();
    if (node->isLeaf) {
        node->entries.push_back(entry);
        while (i > 0 && node->entries[i - 1].key > entry.key) {
            node->entries[i] = node->entries[i - 1];
            --i;
        }
        node->entries[i] = entry;
        return;
    }

    while (i > 0 && entry.key < node->entries[i - 1].key) {
        --i;
    }
    size_t maxKeys = static_cast<size_t>(2 * t_ - 1);
    if (node->children[i]->entries.size() == maxKeys) {
        splitChild(node, i);
        if (entry.key > node->entries[i].key) {
            ++i;
        }
    }
    insertNonFull(node->children[i].get(), entry);
}

bool BTreeIndex::insert(const Value& key, size_t rowId) {
    if (key.isNull()) return false;
    size_t existing = 0;
    if (find(key, existing)) {
        return false; // Duplicate key
    }

    Entry entry(key, rowId);
    size_t maxKeys = static_cast<size_t>(2 * t_ - 1);
    if (root_->entries.size() == maxKeys) {
        std::unique_ptr<Node> newRoot(new Node(false));
        newRoot->children.push_back(std::move(root_));
        root_ = std::move(newRoot);
        splitChild(root_.get(), 0);
    }
    insertNonFull(root_.get(), entry);
    ++count_;
    return true;
}

void BTreeIndex::collectInOrder(const Node* node, std::vector<Entry>& out) const {
    if (!node) return;
    for (size_t i = 0; i < node->entries.size(); ++i) {
        if (!node->isLeaf) collectInOrder(node->children[i].get(), out);
        out.push_back(node->entries[i]);
    }
    if (!node->isLeaf && !node->children.empty()) {
        collectInOrder(node->children.back().get(), out);
    }
}

void BTreeIndex::erase(const Value& key) {
    if (key.isNull() || count_ == 0) return;
    // Rebuild cleanly keeping B-Tree invariants guaranteed and simple to maintain
    std::vector<Entry> all;
    all.reserve(count_);
    collectInOrder(root_.get(), all);
    clear();
    for (size_t i = 0; i < all.size(); ++i) {
        if (!(all[i].key == key)) {
            insert(all[i].key, all[i].rowId);
        }
    }
}

void BTreeIndex::rangeNode(const Node* node, CompareOp op, const Value& target, std::vector<size_t>& outRowIds) const {
    if (!node) return;
    for (size_t i = 0; i < node->entries.size(); ++i) {
        const Value& k = node->entries[i].key;
        bool visitLeft = true;
        if (op == CompareOp::GT || op == CompareOp::GTE) {
            visitLeft = (k > target);
        }
        if (!node->isLeaf && visitLeft) {
            rangeNode(node->children[i].get(), op, target, outRowIds);
        }
        if (evaluateComparison(k, op, target)) {
            outRowIds.push_back(node->entries[i].rowId);
        }
        // Early stop for upper-bounded scans once keys exceed target
        if ((op == CompareOp::LT || op == CompareOp::LTE) && k > target) {
            return;
        }
    }
    if (!node->isLeaf && !node->children.empty()) {
        rangeNode(node->children.back().get(), op, target, outRowIds);
    }
}

void BTreeIndex::rangeQuery(CompareOp op, const Value& target, std::vector<size_t>& outRowIds) const {
    outRowIds.clear();
    if (target.isNull()) return;
    if (op == CompareOp::EQ) {
        size_t id = 0;
        if (find(target, id)) outRowIds.push_back(id);
        return;
    }
    rangeNode(root_.get(), op, target, outRowIds);
}

// -------------------- IndexManager --------------------
IndexManager::IndexManager() : pkColumnIndex_(-1), pkTree_(3) {}

void IndexManager::configure(const std::vector<Column>& columns) {
    pkColumnIndex_ = -1;
    pkColumnName_.clear();
    pkTree_.clear();
    uniqueIndexes_.clear();

    for (size_t i = 0; i < columns.size(); ++i) {
        if (columns[i].isPrimaryKey) {
            if (pkColumnIndex_ != -1) {
                throw ConstraintException("Only one PRIMARY KEY column is supported per table.");
            }
            pkColumnIndex_ = static_cast<int>(i);
            pkColumnName_ = columns[i].name;
        } else if (columns[i].isUnique) {
            uniqueIndexes_[i] = HashIndex();
        }
    }
}

bool IndexManager::hasUniqueIndex(size_t colIdx) const {
    return uniqueIndexes_.find(colIdx) != uniqueIndexes_.end();
}

bool IndexManager::checkConstraintsBeforeInsert(const std::vector<Value>& values) const {
    if (pkColumnIndex_ >= 0) {
        size_t existing = 0;
        if (pkTree_.find(values[static_cast<size_t>(pkColumnIndex_)], existing)) {
            throw ConstraintException("Duplicate PRIMARY KEY value: '" +
                                      values[static_cast<size_t>(pkColumnIndex_)].toString() + "'.");
        }
    }
    for (auto it = uniqueIndexes_.begin(); it != uniqueIndexes_.end(); ++it) {
        size_t existing = 0;
        const Value& v = values[it->first];
        if (!v.isNull() && it->second.find(v, existing)) {
            throw ConstraintException("Duplicate UNIQUE constraint value: '" + v.toString() + "'.");
        }
    }
    return true;
}

void IndexManager::indexRow(size_t rowId, const std::vector<Value>& values) {
    if (pkColumnIndex_ >= 0) {
        pkTree_.insert(values[static_cast<size_t>(pkColumnIndex_)], rowId);
    }
    for (auto it = uniqueIndexes_.begin(); it != uniqueIndexes_.end(); ++it) {
        it->second.insert(values[it->first], rowId);
    }
}

void IndexManager::removeRow(const std::vector<Value>& values) {
    if (pkColumnIndex_ >= 0) {
        pkTree_.erase(values[static_cast<size_t>(pkColumnIndex_)]);
    }
    for (auto it = uniqueIndexes_.begin(); it != uniqueIndexes_.end(); ++it) {
        it->second.erase(values[it->first]);
    }
}

void IndexManager::rebuild(const std::vector<Row>& rows) {
    pkTree_.clear();
    for (auto it = uniqueIndexes_.begin(); it != uniqueIndexes_.end(); ++it) {
        it->second.clear();
    }
    for (size_t i = 0; i < rows.size(); ++i) {
        if (!rows[i].deleted) {
            indexRow(i, rows[i].values);
        }
    }
}

void IndexManager::clear() {
    pkTree_.clear();
    for (auto it = uniqueIndexes_.begin(); it != uniqueIndexes_.end(); ++it) {
        it->second.clear();
    }
}

bool IndexManager::findByPrimaryKey(const Value& key, size_t& outRowId) const {
    if (pkColumnIndex_ < 0) return false;
    return pkTree_.find(key, outRowId);
}

void IndexManager::rangeByPrimaryKey(CompareOp op, const Value& key, std::vector<size_t>& outRowIds) const {
    if (pkColumnIndex_ < 0) return;
    pkTree_.rangeQuery(op, key, outRowIds);
}

bool IndexManager::findByUniqueColumn(size_t colIdx, const Value& key, size_t& outRowId) const {
    auto it = uniqueIndexes_.find(colIdx);
    if (it == uniqueIndexes_.end()) return false;
    return it->second.find(key, outRowId);
}

std::vector<std::string> IndexManager::describeIndexes(const std::vector<Column>& columns) const {
    std::vector<std::string> out;
    if (pkColumnIndex_ >= 0) {
        out.push_back(columns[static_cast<size_t>(pkColumnIndex_)].name + " (B-Tree PRIMARY KEY, t=" +
                      std::to_string(pkTree_.minDegree()) + ", entries=" + std::to_string(pkTree_.size()) + ")");
    }
    for (auto it = uniqueIndexes_.begin(); it != uniqueIndexes_.end(); ++it) {
        out.push_back(columns[it->first].name + " (Hash UNIQUE, entries=" +
                      std::to_string(it->second.size()) + ")");
    }
    return out;
}

} // namespace minidb
