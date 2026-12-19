#ifndef MINIDBMS_TABLE_H
#define MINIDBMS_TABLE_H

#include "IndexManager.h"
#include "Types.h"

#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace minidb {

struct QueryPlan {
    std::string strategy;
    std::string detail;
};

class Table {
public:
    Table(const std::string& name, const std::vector<Column>& columns);

    const std::string& name() const { return name_; }
    const std::vector<Column>& columns() const { return columns_; }
    const std::vector<Row>& rows() const { return rows_; }
    const IndexManager& indexManager() const { return indexManager_; }

    bool hasColumn(const std::string& colName) const;
    size_t columnIndex(const std::string& colName) const;

    // CRUD
    void insertRow(const std::vector<std::string>& insertCols, const std::vector<Value>& rawValues);
    void loadExistingRows(const std::vector<Row>& existing);

    std::vector<Row> selectRows(
        const std::vector<WhereCondition>& whereConditions,
        bool hasOrderBy,
        const std::string& orderByCol,
        bool orderAsc,
        bool hasLimit,
        size_t limitCount,
        QueryPlan* outPlan = nullptr) const;

    size_t updateRows(
        const std::vector<std::pair<std::string, Value>>& assignments,
        const std::vector<WhereCondition>& whereConditions);

    size_t deleteRows(const std::vector<WhereCondition>& whereConditions);

    QueryPlan explainSelect(const std::vector<WhereCondition>& whereConditions) const;
    size_t liveRowCount() const;

private:
    std::string name_;
    std::vector<Column> columns_;
    std::unordered_map<std::string, size_t> colLookup_;
    std::vector<Row> rows_;
    IndexManager indexManager_;

    std::vector<size_t> findCandidateRowIds(const std::vector<WhereCondition>& conditions, QueryPlan* outPlan) const;
};

} // namespace minidb

#endif // MINIDBMS_TABLE_H
