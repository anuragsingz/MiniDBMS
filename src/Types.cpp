#include "Types.h"
#include "ErrorHandler.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace minidb {

Value::Value() : type(DataType::NULL_TYPE), intVal(0), floatVal(0.0), strVal(""), boolVal(false) {}

Value Value::makeNull() {
    return Value();
}

Value Value::makeInt(long long v) {
    Value val;
    val.type = DataType::INTEGER;
    val.intVal = v;
    return val;
}

Value Value::makeFloat(double v) {
    Value val;
    val.type = DataType::FLOAT;
    val.floatVal = v;
    return val;
}

Value Value::makeString(const std::string& v) {
    Value val;
    val.type = DataType::VARCHAR;
    val.strVal = v;
    return val;
}

Value Value::makeBool(bool v) {
    Value val;
    val.type = DataType::BOOLEAN;
    val.boolVal = v;
    return val;
}

std::string Value::toString() const {
    switch (type) {
        case DataType::NULL_TYPE:
            return "NULL";
        case DataType::INTEGER:
            return std::to_string(intVal);
        case DataType::FLOAT: {
            std::ostringstream oss;
            oss << std::setprecision(6) << std::defaultfloat << floatVal;
            return oss.str();
        }
        case DataType::VARCHAR:
            return strVal;
        case DataType::BOOLEAN:
            return boolVal ? "true" : "false";
    }
    return "NULL";
}

std::string Value::toKeyString() const {
    return dataTypeToString(type) + ":" + toString();
}

int Value::compare(const Value& other) const {
    if (isNull() && other.isNull()) return 0;
    if (isNull()) return -1;
    if (other.isNull()) return 1;

    // Cross-compare numeric types cleanly (INTEGER vs FLOAT)
    bool thisNum = (type == DataType::INTEGER || type == DataType::FLOAT);
    bool otherNum = (other.type == DataType::INTEGER || other.type == DataType::FLOAT);
    if (thisNum && otherNum) {
        if (type == DataType::INTEGER && other.type == DataType::INTEGER) {
            return (intVal < other.intVal) ? -1 : (intVal > other.intVal ? 1 : 0);
        }
        double a = (type == DataType::INTEGER) ? static_cast<double>(intVal) : floatVal;
        double b = (other.type == DataType::INTEGER) ? static_cast<double>(other.intVal) : other.floatVal;
        if (std::fabs(a - b) < 1e-9) return 0;
        return (a < b) ? -1 : 1;
    }

    if (type != other.type) {
        throw TypeException("Cannot compare incompatible types: " + dataTypeToString(type) +
                            " and " + dataTypeToString(other.type));
    }

    switch (type) {
        case DataType::VARCHAR:
            return (strVal < other.strVal) ? -1 : (strVal > other.strVal ? 1 : 0);
        case DataType::BOOLEAN:
            return (boolVal == other.boolVal) ? 0 : (boolVal ? 1 : -1);
        default:
            return 0;
    }
}

std::string toUpperAscii(const std::string& s) {
    std::string out = s;
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return out;
}

std::string toLowerAscii(const std::string& s) {
    std::string out = s;
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

std::string dataTypeToString(DataType type) {
    switch (type) {
        case DataType::INTEGER: return "INTEGER";
        case DataType::FLOAT:   return "FLOAT";
        case DataType::VARCHAR: return "VARCHAR";
        case DataType::BOOLEAN: return "BOOLEAN";
        default:                return "NULL";
    }
}

DataType stringToDataType(const std::string& str) {
    std::string u = toUpperAscii(str);
    if (u == "INTEGER" || u == "INT") return DataType::INTEGER;
    if (u == "FLOAT" || u == "DOUBLE" || u == "REAL") return DataType::FLOAT;
    if (u == "VARCHAR" || u == "TEXT" || u == "STRING" || u == "CHAR") return DataType::VARCHAR;
    if (u == "BOOLEAN" || u == "BOOL") return DataType::BOOLEAN;
    throw TypeException("Unknown data type: '" + str + "'. Supported: INTEGER, FLOAT, VARCHAR, BOOLEAN.");
}

bool evaluateComparison(const Value& lhs, CompareOp op, const Value& rhs) {
    // SQL three-valued logic simplification: NULL only matches NULL on = / !=
    if (lhs.isNull() || rhs.isNull()) {
        if (op == CompareOp::EQ) return lhs.isNull() && rhs.isNull();
        if (op == CompareOp::NEQ) return lhs.isNull() != rhs.isNull();
        return false;
    }
    int cmp = lhs.compare(rhs);
    switch (op) {
        case CompareOp::EQ:  return cmp == 0;
        case CompareOp::NEQ: return cmp != 0;
        case CompareOp::LT:  return cmp < 0;
        case CompareOp::LTE: return cmp <= 0;
        case CompareOp::GT:  return cmp > 0;
        case CompareOp::GTE: return cmp >= 0;
    }
    return false;
}

} // namespace minidb
