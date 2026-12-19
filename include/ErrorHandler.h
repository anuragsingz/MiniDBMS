#ifndef MINIDBMS_ERROR_HANDLER_H
#define MINIDBMS_ERROR_HANDLER_H

#include <stdexcept>
#include <string>

namespace minidb {

class MiniDBException : public std::runtime_error {
public:
    MiniDBException(const std::string& category, const std::string& message)
        : std::runtime_error(message), category_(category) {}

    const std::string& category() const { return category_; }

    std::string formatted() const {
        return "[" + category_ + "] " + std::string(what());
    }

private:
    std::string category_;
};

class SyntaxException : public MiniDBException {
public:
    explicit SyntaxException(const std::string& msg) : MiniDBException("SyntaxError", msg) {}
};

class DatabaseException : public MiniDBException {
public:
    explicit DatabaseException(const std::string& msg) : MiniDBException("DatabaseError", msg) {}
};

class TableException : public MiniDBException {
public:
    explicit TableException(const std::string& msg) : MiniDBException("TableError", msg) {}
};

class ConstraintException : public MiniDBException {
public:
    explicit ConstraintException(const std::string& msg) : MiniDBException("ConstraintError", msg) {}
};

class TypeException : public MiniDBException {
public:
    explicit TypeException(const std::string& msg) : MiniDBException("TypeError", msg) {}
};

class StorageException : public MiniDBException {
public:
    explicit StorageException(const std::string& msg) : MiniDBException("StorageError", msg) {}
};

} // namespace minidb

#endif // MINIDBMS_ERROR_HANDLER_H
