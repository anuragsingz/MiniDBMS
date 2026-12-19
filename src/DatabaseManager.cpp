#include "DatabaseManager.h"
#include "ErrorHandler.h"

#include <algorithm>

namespace minidb {

// -------------------- Database --------------------
Database::Database(const std::string& name) : name_(name) {}

bool Database::hasTable(const std::string& tableName) const {
    return tables_.find(toLowerAscii(tableName)) != tables_.end();
}

Table& Database::getTable(const std::string& tableName) {
    auto it = tables_.find(toLowerAscii(tableName));
    if (it == tables_.end()) {
        throw TableException("Table '" + tableName + "' does not exist in database '" + name_ + "'.");
    }
    return *(it->second);
}

const Table& Database::getTable(const std::string& tableName) const {
    auto it = tables_.find(toLowerAscii(tableName));
    if (it == tables_.end()) {
        throw TableException("Table '" + tableName + "' does not exist in database '" + name_ + "'.");
    }
    return *(it->second);
}

std::vector<std::string> Database::listTables() const {
    std::vector<std::string> names;
    names.reserve(tables_.size());
    for (auto it = tables_.begin(); it != tables_.end(); ++it) {
        names.push_back(it->second->name());
    }
    std::sort(names.begin(), names.end());
    return names;
}

void Database::addTable(const std::string& tableName, std::unique_ptr<Table> table) {
    std::string key = toLowerAscii(tableName);
    if (tables_.find(key) != tables_.end()) {
        throw TableException("Table '" + tableName + "' already exists in database '" + name_ + "'.");
    }
    tables_[key] = std::move(table);
}

void Database::dropTable(const std::string& tableName) {
    std::string key = toLowerAscii(tableName);
    if (tables_.find(key) == tables_.end()) {
        throw TableException("Table '" + tableName + "' does not exist in database '" + name_ + "'.");
    }
    tables_.erase(key);
}

// -------------------- DatabaseManager --------------------
DatabaseManager::DatabaseManager(const std::string& dataRoot) : storage_(dataRoot) {
    loadAllFromDisk();
}

void DatabaseManager::loadAllFromDisk() {
    databases_.clear();
    currentDb_.clear();

    std::vector<std::string> dbNames = storage_.loadCatalog();
    for (size_t i = 0; i < dbNames.size(); ++i) {
        const std::string& dbName = dbNames[i];
        std::unique_ptr<Database> db(new Database(dbName));
        std::vector<std::string> tableNames = storage_.loadDatabaseTables(dbName);
        for (size_t j = 0; j < tableNames.size(); ++j) {
            const std::string& tName = tableNames[j];
            std::vector<Column> schema = storage_.loadTableSchema(dbName, tName);
            std::vector<Row> rows = storage_.loadTableRows(dbName, tName, schema.size());
            std::unique_ptr<Table> table(new Table(tName, schema));
            table->loadExistingRows(rows);
            db->addTable(tName, std::move(table));
        }
        databases_[toLowerAscii(dbName)] = std::move(db);
    }
}

void DatabaseManager::saveCatalog() {
    storage_.saveCatalog(listDatabases());
}

void DatabaseManager::saveDbMeta(const Database& db) {
    storage_.saveDatabaseTables(db.name(), db.listTables());
}

void DatabaseManager::createDatabase(const std::string& dbName) {
    std::string key = toLowerAscii(dbName);
    if (databases_.find(key) != databases_.end()) {
        throw DatabaseException("Database '" + dbName + "' already exists.");
    }
    storage_.ensureDatabaseDir(dbName);
    std::unique_ptr<Database> db(new Database(dbName));
    saveDbMeta(*db);
    databases_[key] = std::move(db);
    saveCatalog();
}

void DatabaseManager::useDatabase(const std::string& dbName) {
    std::string key = toLowerAscii(dbName);
    auto it = databases_.find(key);
    if (it == databases_.end()) {
        throw DatabaseException("Database '" + dbName + "' does not exist.");
    }
    currentDb_ = it->second->name();
}

void DatabaseManager::dropDatabase(const std::string& dbName) {
    std::string key = toLowerAscii(dbName);
    auto it = databases_.find(key);
    if (it == databases_.end()) {
        throw DatabaseException("Database '" + dbName + "' does not exist.");
    }
    std::vector<std::string> tables = it->second->listTables();
    std::string realName = it->second->name();
    storage_.removeDatabaseFiles(realName, tables);
    databases_.erase(it);
    if (toLowerAscii(currentDb_) == key) {
        currentDb_.clear();
    }
    saveCatalog();
}

std::vector<std::string> DatabaseManager::listDatabases() const {
    std::vector<std::string> names;
    names.reserve(databases_.size());
    for (auto it = databases_.begin(); it != databases_.end(); ++it) {
        names.push_back(it->second->name());
    }
    std::sort(names.begin(), names.end());
    return names;
}

Database& DatabaseManager::activeDatabase() {
    if (currentDb_.empty()) {
        throw DatabaseException("No database selected. Run: USE <database_name>;");
    }
    auto it = databases_.find(toLowerAscii(currentDb_));
    if (it == databases_.end()) {
        currentDb_.clear();
        throw DatabaseException("Active database no longer exists.");
    }
    return *(it->second);
}

void DatabaseManager::createTable(const std::string& tableName, const std::vector<Column>& columns) {
    Database& db = activeDatabase();
    std::unique_ptr<Table> table(new Table(tableName, columns));
    storage_.saveTableSchema(db.name(), tableName, columns);
    storage_.saveTableRows(db.name(), tableName, std::vector<Row>());
    db.addTable(tableName, std::move(table));
    saveDbMeta(db);
}

void DatabaseManager::dropTable(const std::string& tableName) {
    Database& db = activeDatabase();
    db.dropTable(tableName);
    storage_.removeTableFiles(db.name(), tableName);
    saveDbMeta(db);
}

void DatabaseManager::persistTableRows(const std::string& tableName) {
    Database& db = activeDatabase();
    const Table& t = db.getTable(tableName);
    storage_.saveTableRows(db.name(), t.name(), t.rows());
}

} // namespace minidb
