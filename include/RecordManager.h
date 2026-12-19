#ifndef MINIDBMS_RECORD_MANAGER_H
#define MINIDBMS_RECORD_MANAGER_H

#include "Types.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace minidb {

class RecordManager {
public:
    // Validate & coerce value to column type (allows INTEGER -> FLOAT widening)
    static Value validateValue(const Column& col, const Value& raw);

    // Build a full ordered row vector from optional column names + supplied values
    static std::vector<Value> buildRowValues(
        const std::vector<Column>& schema,
        const std::unordered_map<std::string, size_t>& colLookup,
        const std::vector<std::string>& insertCols,
        const std::vector<Value>& rawValues);

    // Evaluate a chain of WHERE conditions (left-to-right AND/OR precedence)
    static bool matchesWhere(
        const Row& row,
        const std::unordered_map<std::string, size_t>& colLookup,
        const std::vector<WhereCondition>& conditions);
};

} // namespace minidb

#endif // MINIDBMS_RECORD_MANAGER_H
