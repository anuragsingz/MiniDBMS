#ifndef MINIDBMS_DATABASE_MANAGER_H
#define MINIDBMS_DATABASE_MANAGER_H

#include "StorageEngine.h"
#include "Table.h"

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace minidb {

class Database {
public:
    explicit Database(const std::string& name);

    const std::string& name() const { return name_; }
    bool hasTable(const std::string& tableName) const;
    Table& getTable(const std::string& tableName);
    const Table& getTable(const std::string& tableName) const;
    std::vector<std::string> listTables() const;

    void addTable(const std::string& tableName, std::unique_ptr<Table> table);
    void dropTable(const std::string& tableName);

private:
    std::string name_;
    std::unordered_map<std::string, std::unique_ptr<Table>> tables_;
};

class DatabaseManager {
public:
    explicit DatabaseManager(const std::string& dataRoot = "data");

    void loadAllFromDisk();

    void createDatabase(const std::string& dbName);
    void useDatabase(const std::string& dbName);
    void dropDatabase(const std::string& dbName);
    std::vector<std::string> listDatabases() const;

    bool hasActiveDatabase() const { return !currentDb_.empty(); }
    const std::string& activeDatabaseName() const { return currentDb_; }
    Database& activeDatabase();

    // Table operations (auto-persisted)
    void createTable(const std::string& tableName, const std::vector<Column>& columns);
    void dropTable(const std::string& tableName);
    void persistTableRows(const std::string& tableName);

    StorageEngine& storage() { return storage_; }

private:
    StorageEngine storage_;
    std::unordered_map<std::string, std::unique_ptr<Database>> databases_;
    std::string currentDb_;

    void saveCatalog();
    void saveDbMeta(const Database& db);
};

} // namespace minidb

#endif // MINIDBMS_DATABASE_MANAGER_H
