#include "StorageEngine.h"
#include "ErrorHandler.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <sys/stat.h>

#ifdef _WIN32
#include <direct.h>
#define MINIDB_MKDIR(p) _mkdir(p)
#define MINIDB_RMDIR(p) _rmdir(p)
#else
#include <unistd.h>
#define MINIDB_MKDIR(p) mkdir(p, 0755)
#define MINIDB_RMDIR(p) rmdir(p)
#endif

namespace minidb {

StorageEngine::StorageEngine(const std::string& dataRoot) : dataRoot_(dataRoot) {
    ensureRootDir();
}

bool StorageEngine::fileExists(const std::string& path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0;
}

bool StorageEngine::makeDirectory(const std::string& path) {
    if (fileExists(path)) return true;
    return MINIDB_MKDIR(path.c_str()) == 0 || fileExists(path);
}

void StorageEngine::ensureRootDir() const {
    if (!makeDirectory(dataRoot_)) {
        throw StorageException("Failed to create data directory: " + dataRoot_);
    }
}

std::string StorageEngine::catalogPath() const { return dataRoot_ + "/catalog.meta"; }
std::string StorageEngine::dbDir(const std::string& dbName) const { return dataRoot_ + "/" + dbName; }
std::string StorageEngine::dbMetaPath(const std::string& dbName) const { return dbDir(dbName) + "/db.meta"; }
std::string StorageEngine::schemaPath(const std::string& dbName, const std::string& tableName) const {
    return dbDir(dbName) + "/" + tableName + ".schema";
}
std::string StorageEngine::dataPath(const std::string& dbName, const std::string& tableName) const {
    return dbDir(dbName) + "/" + tableName + ".tbl";
}

void StorageEngine::ensureDatabaseDir(const std::string& dbName) const {
    ensureRootDir();
    std::string dir = dbDir(dbName);
    if (!makeDirectory(dir)) {
        throw StorageException("Failed to create database directory: " + dir);
    }
}

void StorageEngine::writeAtomic(const std::string& targetPath, const std::string& content) const {
    std::string tmpPath = targetPath + ".tmp";
    {
        std::ofstream out(tmpPath.c_str(), std::ios::binary | std::ios::trunc);
        if (!out.is_open()) {
            throw StorageException("Unable to open file for writing: " + tmpPath);
        }
        out.write(content.data(), static_cast<std::streamsize>(content.size()));
        out.flush();
        if (!out.good()) {
            throw StorageException("Disk write failed for file: " + tmpPath);
        }
    }
    // Windows std::rename fails if target exists, so remove old target first
    if (fileExists(targetPath)) {
        std::remove(targetPath.c_str());
    }
    if (std::rename(tmpPath.c_str(), targetPath.c_str()) != 0) {
        std::remove(tmpPath.c_str());
        throw StorageException("Failed to commit file: " + targetPath);
    }
}

std::string StorageEngine::escapeField(const std::string& raw) {
    std::string out;
    out.reserve(raw.size());
    for (size_t i = 0; i < raw.size(); ++i) {
        char c = raw[i];
        if (c == '\\') out += "\\\\";
        else if (c == '|') out += "\\p";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else out.push_back(c);
    }
    return out;
}

std::string StorageEngine::unescapeField(const std::string& escaped) {
    std::string out;
    out.reserve(escaped.size());
    for (size_t i = 0; i < escaped.size(); ++i) {
        if (escaped[i] == '\\' && i + 1 < escaped.size()) {
            char n = escaped[++i];
            if (n == '\\') out.push_back('\\');
            else if (n == 'p') out.push_back('|');
            else if (n == 'n') out.push_back('\n');
            else if (n == 'r') out.push_back('\r');
            else out.push_back(n);
        } else {
            out.push_back(escaped[i]);
        }
    }
    return out;
}

std::string StorageEngine::encodeValue(const Value& v) {
    switch (v.type) {
        case DataType::NULL_TYPE: return "N";
        case DataType::INTEGER:   return "I:" + std::to_string(v.intVal);
        case DataType::FLOAT: {
            std::ostringstream oss;
            oss.precision(15);
            oss << v.floatVal;
            return "F:" + oss.str();
        }
        case DataType::BOOLEAN:   return v.boolVal ? "B:1" : "B:0";
        case DataType::VARCHAR:   return "S:" + escapeField(v.strVal);
    }
    return "N";
}

Value StorageEngine::decodeValue(const std::string& token) {
    if (token == "N" || token.empty()) return Value::makeNull();
    if (token.size() < 2 || token[1] != ':') {
        throw StorageException("Corrupted value encoding in table file: '" + token + "'.");
    }
    char tag = token[0];
    std::string payload = token.substr(2);
    try {
        if (tag == 'I') return Value::makeInt(std::stoll(payload));
        if (tag == 'F') return Value::makeFloat(std::stod(payload));
        if (tag == 'B') return Value::makeBool(payload == "1");
        if (tag == 'S') return Value::makeString(unescapeField(payload));
    } catch (const std::exception&) {
        throw StorageException("Failed to decode value: '" + token + "'.");
    }
    throw StorageException("Unknown value tag in storage file: '" + token + "'.");
}

std::vector<std::string> StorageEngine::splitEscapedPipe(const std::string& line) {
    std::vector<std::string> parts;
    std::string current;
    for (size_t i = 0; i < line.size(); ++i) {
        if (line[i] == '|') {
            parts.push_back(current);
            current.clear();
        } else {
            current.push_back(line[i]);
        }
    }
    parts.push_back(current);
    return parts;
}

std::vector<std::string> StorageEngine::loadCatalog() const {
    std::vector<std::string> dbs;
    std::string path = catalogPath();
    if (!fileExists(path)) return dbs;

    std::ifstream in(path.c_str());
    if (!in.is_open()) throw StorageException("Unable to read catalog file: " + path);

    std::string header;
    if (!std::getline(in, header) || header != "MINIDBMS_CATALOG_V1") {
        throw StorageException("Corrupted catalog file header in " + path);
    }
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty()) dbs.push_back(line);
    }
    return dbs;
}

void StorageEngine::saveCatalog(const std::vector<std::string>& dbNames) const {
    ensureRootDir();
    std::ostringstream oss;
    oss << "MINIDBMS_CATALOG_V1\n";
    for (size_t i = 0; i < dbNames.size(); ++i) {
        oss << dbNames[i] << "\n";
    }
    writeAtomic(catalogPath(), oss.str());
}

std::vector<std::string> StorageEngine::loadDatabaseTables(const std::string& dbName) const {
    std::vector<std::string> tables;
    std::string path = dbMetaPath(dbName);
    if (!fileExists(path)) return tables;

    std::ifstream in(path.c_str());
    if (!in.is_open()) throw StorageException("Unable to read db metadata: " + path);

    std::string header;
    if (!std::getline(in, header) || header != "MINIDBMS_DB_V1") {
        throw StorageException("Corrupted database metadata header in " + path);
    }
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty()) tables.push_back(line);
    }
    return tables;
}

void StorageEngine::saveDatabaseTables(const std::string& dbName, const std::vector<std::string>& tableNames) const {
    ensureDatabaseDir(dbName);
    std::ostringstream oss;
    oss << "MINIDBMS_DB_V1\n";
    for (size_t i = 0; i < tableNames.size(); ++i) {
        oss << tableNames[i] << "\n";
    }
    writeAtomic(dbMetaPath(dbName), oss.str());
}

std::vector<Column> StorageEngine::loadTableSchema(const std::string& dbName, const std::string& tableName) const {
    std::string path = schemaPath(dbName, tableName);
    std::ifstream in(path.c_str());
    if (!in.is_open()) throw StorageException("Missing table schema file: " + path);

    std::string header;
    if (!std::getline(in, header) || header != "MINIDBMS_SCHEMA_V1") {
        throw StorageException("Corrupted schema header in " + path);
    }

    std::vector<Column> cols;
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        std::vector<std::string> p = splitEscapedPipe(line);
        if (p.size() != 5) throw StorageException("Corrupted column definition in " + path);
        cols.push_back(Column(
            unescapeField(p[0]),
            stringToDataType(p[1]),
            p[2] == "1",
            p[3] == "1",
            p[4] == "1"
        ));
    }
    return cols;
}

void StorageEngine::saveTableSchema(
    const std::string& dbName,
    const std::string& tableName,
    const std::vector<Column>& columns) const {
    ensureDatabaseDir(dbName);
    std::ostringstream oss;
    oss << "MINIDBMS_SCHEMA_V1\n";
    for (size_t i = 0; i < columns.size(); ++i) {
        const Column& c = columns[i];
        oss << escapeField(c.name) << "|"
            << dataTypeToString(c.type) << "|"
            << (c.isPrimaryKey ? "1" : "0") << "|"
            << (c.isUnique ? "1" : "0") << "|"
            << (c.isNotNull ? "1" : "0") << "\n";
    }
    writeAtomic(schemaPath(dbName, tableName), oss.str());
}

std::vector<Row> StorageEngine::loadTableRows(
    const std::string& dbName,
    const std::string& tableName,
    size_t colCount) const {
    std::vector<Row> rows;
    std::string path = dataPath(dbName, tableName);
    if (!fileExists(path)) return rows;

    std::ifstream in(path.c_str());
    if (!in.is_open()) throw StorageException("Unable to read table data file: " + path);

    std::string header;
    if (!std::getline(in, header) || header != "MINIDBMS_DATA_V1") {
        throw StorageException("Corrupted data header in " + path);
    }

    std::string line;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        std::vector<std::string> fields = splitEscapedPipe(line);
        if (fields.size() != colCount) {
            throw StorageException("Corrupted row width in " + path);
        }
        std::vector<Value> vals;
        vals.reserve(colCount);
        for (size_t i = 0; i < fields.size(); ++i) {
            vals.push_back(decodeValue(fields[i]));
        }
        rows.push_back(Row(vals));
    }
    return rows;
}

void StorageEngine::saveTableRows(
    const std::string& dbName,
    const std::string& tableName,
    const std::vector<Row>& rows) const {
    ensureDatabaseDir(dbName);
    std::ostringstream oss;
    oss << "MINIDBMS_DATA_V1\n";
    for (size_t r = 0; r < rows.size(); ++r) {
        if (rows[r].deleted) continue;
        for (size_t c = 0; c < rows[r].values.size(); ++c) {
            if (c > 0) oss << "|";
            oss << encodeValue(rows[r].values[c]);
        }
        oss << "\n";
    }
    writeAtomic(dataPath(dbName, tableName), oss.str());
}

void StorageEngine::removeTableFiles(const std::string& dbName, const std::string& tableName) const {
    std::remove(schemaPath(dbName, tableName).c_str());
    std::remove(dataPath(dbName, tableName).c_str());
}

void StorageEngine::removeDatabaseFiles(const std::string& dbName, const std::vector<std::string>& tables) const {
    for (size_t i = 0; i < tables.size(); ++i) {
        removeTableFiles(dbName, tables[i]);
    }
    std::remove(dbMetaPath(dbName).c_str());
    MINIDB_RMDIR(dbDir(dbName).c_str());
}

} // namespace minidb
