#include "Table.h"
#include "ErrorHandler.h"
#include "RecordManager.h"

#include <algorithm>
#include <unordered_set>

namespace minidb {

Table::Table(const std::string& name, const std::vector<Column>& columns)
    : name_(name), columns_(columns) {
    if (columns_.empty()) {
        throw TableException("Table '" + name + "' must have at least one column.");
    }
    for (size_t i = 0; i < columns_.size(); ++i) {
        std::string key = toLowerAscii(columns_[i].name);
        if (colLookup_.find(key) != colLookup_.end()) {
            throw TableException("Duplicate column name '" + columns_[i].name + "' in table '" + name + "'.");
        }
        colLookup_[key] = i;
    }
    indexManager_.configure(columns_);
}

bool Table::hasColumn(const std::string& colName) const {
    return colLookup_.find(toLowerAscii(colName)) != colLookup_.end();
}

size_t Table::columnIndex(const std::string& colName) const {
    auto it = colLookup_.find(toLowerAscii(colName));
    if (it == colLookup_.end()) {
        throw TableException("Unknown column '" + colName + "' in table '" + name_ + "'.");
    }
    return it->second;
}

void Table::loadExistingRows(const std::vector<Row>& existing) {
    rows_ = existing;
    indexManager_.rebuild(rows_);
}

void Table::insertRow(const std::vector<std::string>& insertCols, const std::vector<Value>& rawValues) {
    std::vector<Value> validated = RecordManager::buildRowValues(columns_, colLookup_, insertCols, rawValues);
    indexManager_.checkConstraintsBeforeInsert(validated);
    size_t rowId = rows_.size();
    rows_.push_back(Row(validated));
    indexManager_.indexRow(rowId, validated);
}

QueryPlan Table::explainSelect(const std::vector<WhereCondition>& whereConditions) const {
    QueryPlan plan;
    if (whereConditions.empty()) {
        plan.strategy = "FULL TABLE SCAN";
        plan.detail = "No WHERE predicate; scanning " + std::to_string(liveRowCount()) + " rows.";
        return plan;
    }

    // Index usable when single predicate OR all predicates joined by AND
    bool allAnd = true;
    for (size_t i = 0; i + 1 < whereConditions.size(); ++i) {
        if (whereConditions[i].logicalNext != "AND") {
            allAnd = false;
            break;
        }
    }

    if (allAnd) {
        for (size_t i = 0; i < whereConditions.size(); ++i) {
            const WhereCondition& c = whereConditions[i];
            if (!hasColumn(c.columnName)) continue;
            size_t idx = columnIndex(c.columnName);
            if (idx == static_cast<size_t>(indexManager_.primaryKeyColumnIndex()) && c.op != CompareOp::NEQ) {
                plan.strategy = (c.op == CompareOp::EQ) ? "B-TREE INDEX SEEK" : "B-TREE RANGE SCAN";
                plan.detail = "Using PRIMARY KEY B-Tree index on '" + columns_[idx].name + "'.";
                return plan;
            }
            if (indexManager_.hasUniqueIndex(idx) && c.op == CompareOp::EQ) {
                plan.strategy = "HASH INDEX LOOKUP";
                plan.detail = "Using O(1) UNIQUE Hash index on '" + columns_[idx].name + "'.";
                return plan;
            }
        }
    }

    plan.strategy = "FULL TABLE SCAN";
    plan.detail = "No eligible index for WHERE clause; scanning " + std::to_string(liveRowCount()) + " rows.";
    return plan;
}

std::vector<size_t> Table::findCandidateRowIds(const std::vector<WhereCondition>& conditions, QueryPlan* outPlan) const {
    QueryPlan plan = explainSelect(conditions);
    if (outPlan) *outPlan = plan;

    std::vector<size_t> candidates;
    if (plan.strategy == "B-TREE INDEX SEEK" || plan.strategy == "B-TREE RANGE SCAN") {
        size_t pkIdx = static_cast<size_t>(indexManager_.primaryKeyColumnIndex());
        for (size_t i = 0; i < conditions.size(); ++i) {
            if (hasColumn(conditions[i].columnName) && columnIndex(conditions[i].columnName) == pkIdx &&
                conditions[i].op != CompareOp::NEQ) {
                Value coerced = RecordManager::validateValue(columns_[pkIdx], conditions[i].value);
                if (conditions[i].op == CompareOp::EQ) {
                    size_t rid = 0;
                    if (indexManager_.findByPrimaryKey(coerced, rid)) {
                        candidates.push_back(rid);
                    }
                } else {
                    indexManager_.rangeByPrimaryKey(conditions[i].op, coerced, candidates);
                }
                return candidates;
            }
        }
    }

    if (plan.strategy == "HASH INDEX LOOKUP") {
        for (size_t i = 0; i < conditions.size(); ++i) {
            if (!hasColumn(conditions[i].columnName)) continue;
            size_t idx = columnIndex(conditions[i].columnName);
            if (indexManager_.hasUniqueIndex(idx) && conditions[i].op == CompareOp::EQ) {
                Value coerced = RecordManager::validateValue(columns_[idx], conditions[i].value);
                size_t rid = 0;
                if (indexManager_.findByUniqueColumn(idx, coerced, rid)) {
                    candidates.push_back(rid);
                }
                return candidates;
            }
        }
    }

    // Fallback: Full table scan
    candidates.reserve(rows_.size());
    for (size_t i = 0; i < rows_.size(); ++i) {
        if (!rows_[i].deleted) candidates.push_back(i);
    }
    return candidates;
}

std::vector<Row> Table::selectRows(
    const std::vector<WhereCondition>& whereConditions,
    bool hasOrderBy,
    const std::string& orderByCol,
    bool orderAsc,
    bool hasLimit,
    size_t limitCount,
    QueryPlan* outPlan) const {
    // Validate WHERE columns up front even if index returns 0 rows
    for (size_t i = 0; i < whereConditions.size(); ++i) {
        columnIndex(whereConditions[i].columnName);
    }
    if (hasOrderBy) {
        columnIndex(orderByCol);
    }

    std::vector<size_t> candidateIds = findCandidateRowIds(whereConditions, outPlan);
    std::vector<Row> matched;
    for (size_t i = 0; i < candidateIds.size(); ++i) {
        size_t rid = candidateIds[i];
        if (rid >= rows_.size() || rows_[rid].deleted) continue;
        if (RecordManager::matchesWhere(rows_[rid], colLookup_, whereConditions)) {
            matched.push_back(rows_[rid]);
        }
    }

    if (hasOrderBy) {
        size_t sortIdx = columnIndex(orderByCol);
        std::sort(matched.begin(), matched.end(), [sortIdx, orderAsc](const Row& a, const Row& b) {
            int cmp = a.values[sortIdx].compare(b.values[sortIdx]);
            return orderAsc ? (cmp < 0) : (cmp > 0);
        });
    }

    if (hasLimit && matched.size() > limitCount) {
        matched.resize(limitCount);
    }
    return matched;
}

size_t Table::updateRows(
    const std::vector<std::pair<std::string, Value>>& assignments,
    const std::vector<WhereCondition>& whereConditions) {
    if (assignments.empty()) return 0;

    // Validate target columns & values first
    std::vector<std::pair<size_t, Value>> validatedAssigns;
    for (size_t i = 0; i < assignments.size(); ++i) {
        size_t idx = columnIndex(assignments[i].first);
        Value val = RecordManager::validateValue(columns_[idx], assignments[i].second);
        validatedAssigns.push_back(std::make_pair(idx, val));
    }
    for (size_t i = 0; i < whereConditions.size(); ++i) {
        columnIndex(whereConditions[i].columnName);
    }

    std::vector<size_t> candidateIds = findCandidateRowIds(whereConditions, nullptr);
    std::vector<size_t> targetIds;
    for (size_t i = 0; i < candidateIds.size(); ++i) {
        size_t rid = candidateIds[i];
        if (!rows_[rid].deleted && RecordManager::matchesWhere(rows_[rid], colLookup_, whereConditions)) {
            targetIds.push_back(rid);
        }
    }
    if (targetIds.empty()) return 0;

    // Pre-validate PK/UNIQUE conflicts across all updated rows before mutating (atomic update!)
    std::unordered_set<size_t> targetSet(targetIds.begin(), targetIds.end());
    std::vector<std::vector<Value>> proposed;
    proposed.reserve(targetIds.size());

    for (size_t i = 0; i < targetIds.size(); ++i) {
        std::vector<Value> newVals = rows_[targetIds[i]].values;
        for (size_t j = 0; j < validatedAssigns.size(); ++j) {
            newVals[validatedAssigns[j].first] = validatedAssigns[j].second;
        }
        proposed.push_back(newVals);
    }

    // Check against non-target existing rows & intra-batch duplicates
    for (size_t colIdx = 0; colIdx < columns_.size(); ++colIdx) {
        if (!columns_[colIdx].isPrimaryKey && !columns_[colIdx].isUnique) continue;
        std::unordered_set<std::string> batchKeys;
        for (size_t i = 0; i < proposed.size(); ++i) {
            const Value& v = proposed[i][colIdx];
            if (v.isNull()) continue;
            std::string k = v.toKeyString();
            if (batchKeys.find(k) != batchKeys.end()) {
                throw ConstraintException("UPDATE violates UNIQUE/PRIMARY KEY on '" + columns_[colIdx].name +
                                          "' for value '" + v.toString() + "'.");
            }
            batchKeys.insert(k);

            size_t existingId = 0;
            bool found = columns_[colIdx].isPrimaryKey
                             ? indexManager_.findByPrimaryKey(v, existingId)
                             : indexManager_.findByUniqueColumn(colIdx, v, existingId);
            if (found && targetSet.find(existingId) == targetSet.end()) {
                throw ConstraintException("UPDATE violates UNIQUE/PRIMARY KEY on '" + columns_[colIdx].name +
                                          "' for value '" + v.toString() + "'.");
            }
        }
    }

    // Commit changes and rebuild indexes cleanly
    for (size_t i = 0; i < targetIds.size(); ++i) {
        rows_[targetIds[i]].values = proposed[i];
    }
    indexManager_.rebuild(rows_);
    return targetIds.size();
}

size_t Table::deleteRows(const std::vector<WhereCondition>& whereConditions) {
    for (size_t i = 0; i < whereConditions.size(); ++i) {
        columnIndex(whereConditions[i].columnName);
    }

    std::vector<size_t> candidateIds = findCandidateRowIds(whereConditions, nullptr);
    size_t deletedCount = 0;
    for (size_t i = 0; i < candidateIds.size(); ++i) {
        size_t rid = candidateIds[i];
        if (!rows_[rid].deleted && RecordManager::matchesWhere(rows_[rid], colLookup_, whereConditions)) {
            rows_[rid].deleted = true;
            ++deletedCount;
        }
    }
    if (deletedCount > 0) {
        indexManager_.rebuild(rows_);
    }
    return deletedCount;
}

size_t Table::liveRowCount() const {
    size_t count = 0;
    for (size_t i = 0; i < rows_.size(); ++i) {
        if (!rows_[i].deleted) ++count;
    }
    return count;
}

} // namespace minidb
