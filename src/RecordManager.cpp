#include "RecordManager.h"
#include "ErrorHandler.h"

namespace minidb {

Value RecordManager::validateValue(const Column& col, const Value& raw) {
    if (raw.isNull()) {
        if (col.isNotNull || col.isPrimaryKey) {
            throw ConstraintException("Column '" + col.name + "' cannot be NULL.");
        }
        return raw;
    }

    if (col.type == raw.type) {
        return raw;
    }

    // Allow widening INTEGER literal into FLOAT column (e.g., INSERT score = 9 into FLOAT)
    if (col.type == DataType::FLOAT && raw.type == DataType::INTEGER) {
        return Value::makeFloat(static_cast<double>(raw.intVal));
    }

    throw TypeException("Type mismatch for column '" + col.name + "': expected " +
                        dataTypeToString(col.type) + ", got " + dataTypeToString(raw.type) + ".");
}

std::vector<Value> RecordManager::buildRowValues(
    const std::vector<Column>& schema,
    const std::unordered_map<std::string, size_t>& colLookup,
    const std::vector<std::string>& insertCols,
    const std::vector<Value>& rawValues) {
    std::vector<Value> row(schema.size(), Value::makeNull());

    if (insertCols.empty()) {
        if (rawValues.size() != schema.size()) {
            throw TableException("Column count mismatch: table expects " +
                                 std::to_string(schema.size()) + " values, got " +
                                 std::to_string(rawValues.size()) + ".");
        }
        for (size_t i = 0; i < schema.size(); ++i) {
            row[i] = validateValue(schema[i], rawValues[i]);
        }
        return row;
    }

    if (insertCols.size() != rawValues.size()) {
        throw SyntaxException("INSERT column list count (" + std::to_string(insertCols.size()) +
                              ") does not match VALUES count (" + std::to_string(rawValues.size()) + ").");
    }

    std::vector<bool> provided(schema.size(), false);
    for (size_t i = 0; i < insertCols.size(); ++i) {
        std::string key = toLowerAscii(insertCols[i]);
        auto it = colLookup.find(key);
        if (it == colLookup.end()) {
            throw TableException("Unknown column '" + insertCols[i] + "'.");
        }
        size_t idx = it->second;
        if (provided[idx]) {
            throw SyntaxException("Duplicate column '" + insertCols[i] + "' in INSERT.");
        }
        provided[idx] = true;
        row[idx] = validateValue(schema[idx], rawValues[i]);
    }

    // Enforce NOT NULL / PRIMARY KEY on omitted columns
    for (size_t i = 0; i < schema.size(); ++i) {
        if (!provided[i] && (schema[i].isNotNull || schema[i].isPrimaryKey)) {
            throw ConstraintException("Missing required value for NOT NULL column '" +
                                      schema[i].name + "'.");
        }
    }
    return row;
}

bool RecordManager::matchesWhere(
    const Row& row,
    const std::unordered_map<std::string, size_t>& colLookup,
    const std::vector<WhereCondition>& conditions) {
    if (conditions.empty()) return true;

    bool result = false;
    std::string pendingLogic = "";

    for (size_t i = 0; i < conditions.size(); ++i) {
        const WhereCondition& c = conditions[i];
        auto it = colLookup.find(toLowerAscii(c.columnName));
        if (it == colLookup.end()) {
            throw TableException("Unknown column '" + c.columnName + "' in WHERE clause.");
        }
        bool match = evaluateComparison(row.values[it->second], c.op, c.value);

        if (i == 0) {
            result = match;
        } else if (pendingLogic == "AND") {
            result = result && match;
        } else if (pendingLogic == "OR") {
            result = result || match;
        }
        pendingLogic = c.logicalNext;
    }
    return result;
}

} // namespace minidb
