#ifndef MINIDBMS_STORAGE_ENGINE_H
#define MINIDBMS_STORAGE_ENGINE_H

#include "Types.h"

#include <string>
#include <vector>

namespace minidb {

// Persistent file-backed storage engine using documented pipe-delimited formats
// with escaping and write-temp-then-replace safety.
class StorageEngine {
public:
    explicit StorageEngine(const std::string& dataRoot = "data");

    const std::string& dataRoot() const { return dataRoot_; }

    void ensureRootDir() const;
    void ensureDatabaseDir(const std::string& dbName) const;
    void removeDatabaseFiles(const std::string& dbName, const std::vector<std::string>& tables) const;
    void removeTableFiles(const std::string& dbName, const std::string& tableName) const;

    // Catalog persistence
    std::vector<std::string> loadCatalog() const;
    void saveCatalog(const std::vector<std::string>& dbNames) const;

    // Database table list persistence
    std::vector<std::string> loadDatabaseTables(const std::string& dbName) const;
    void saveDatabaseTables(const std::string& dbName, const std::vector<std::string>& tableNames) const;

    // Table schema & records persistence
    std::vector<Column> loadTableSchema(const std::string& dbName, const std::string& tableName) const;
    void saveTableSchema(const std::string& dbName, const std::string& tableName, const std::vector<Column>& columns) const;

    std::vector<Row> loadTableRows(const std::string& dbName, const std::string& tableName, size_t colCount) const;
    void saveTableRows(const std::string& dbName, const std::string& tableName, const std::vector<Row>& rows) const;

    static std::string escapeField(const std::string& raw);
    static std::string unescapeField(const std::string& escaped);
    static std::string encodeValue(const Value& v);
    static Value decodeValue(const std::string& token);

private:
    std::string dataRoot_;

    std::string catalogPath() const;
    std::string dbDir(const std::string& dbName) const;
    std::string dbMetaPath(const std::string& dbName) const;
    std::string schemaPath(const std::string& dbName, const std::string& tableName) const;
    std::string dataPath(const std::string& dbName, const std::string& tableName) const;

    void writeAtomic(const std::string& targetPath, const std::string& content) const;
    static std::vector<std::string> splitEscapedPipe(const std::string& line);
    static bool makeDirectory(const std::string& path);
    static bool fileExists(const std::string& path);
};

} // namespace minidb

#endif // MINIDBMS_STORAGE_ENGINE_H
