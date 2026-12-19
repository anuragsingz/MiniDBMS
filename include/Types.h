#ifndef MINIDBMS_TYPES_H
#define MINIDBMS_TYPES_H

#include <cstdint>
#include <string>
#include <vector>

namespace minidb {

enum class DataType {
    NULL_TYPE,
    INTEGER,
    FLOAT,
    VARCHAR,
    BOOLEAN
};

enum class CompareOp {
    EQ,
    NEQ,
    LT,
    LTE,
    GT,
    GTE
};

// Tagged value container (C++14/C++17 portable alternative to std::variant)
struct Value {
    DataType type;
    long long intVal;
    double floatVal;
    std::string strVal;
    bool boolVal;

    Value();
    static Value makeNull();
    static Value makeInt(long long v);
    static Value makeFloat(double v);
    static Value makeString(const std::string& v);
    static Value makeBool(bool v);

    bool isNull() const { return type == DataType::NULL_TYPE; }
    std::string toString() const;
    std::string toKeyString() const;

    // Ordering for B-Tree keys and WHERE comparisons
    // Returns <0 if *this < other, 0 if equal, >0 if *this > other
    int compare(const Value& other) const;

    bool operator==(const Value& other) const { return compare(other) == 0; }
    bool operator!=(const Value& other) const { return compare(other) != 0; }
    bool operator<(const Value& other) const { return compare(other) < 0; }
    bool operator<=(const Value& other) const { return compare(other) <= 0; }
    bool operator>(const Value& other) const { return compare(other) > 0; }
    bool operator>=(const Value& other) const { return compare(other) >= 0; }
};

struct Column {
    std::string name;
    DataType type;
    bool isPrimaryKey;
    bool isUnique;
    bool isNotNull;

    Column()
        : name(""), type(DataType::VARCHAR), isPrimaryKey(false), isUnique(false), isNotNull(false) {}

    Column(const std::string& n, DataType t, bool pk = false, bool uq = false, bool nn = false)
        : name(n), type(t), isPrimaryKey(pk), isUnique(uq || pk), isNotNull(nn || pk) {}
};

struct Row {
    std::vector<Value> values;
    bool deleted;

    Row() : deleted(false) {}
    explicit Row(const std::vector<Value>& vals) : values(vals), deleted(false) {}
};

struct WhereCondition {
    std::string columnName;
    CompareOp op;
    Value value;
    std::string logicalNext; // "" | "AND" | "OR" (applies to next condition)

    WhereCondition() : op(CompareOp::EQ) {}
};

std::string dataTypeToString(DataType type);
DataType stringToDataType(const std::string& str);
std::string toUpperAscii(const std::string& s);
std::string toLowerAscii(const std::string& s);
bool evaluateComparison(const Value& lhs, CompareOp op, const Value& rhs);

} // namespace minidb

#endif // MINIDBMS_TYPES_H
