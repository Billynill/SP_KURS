#pragma once

#include "query/engine.hpp"

#include <filesystem>
#include <string>

namespace sp::server {

// Hook for the SQL/executor team. Infrastructure calls this for every query body.
class IQueryExecutor {
public:
    virtual ~IQueryExecutor() = default;
    virtual std::string execute(const std::string& sql) = 0;
};

// Full SQL via QueryEngine (parser + storage + RBAC).
class StorageQueryExecutor : public IQueryExecutor {
public:
    explicit StorageQueryExecutor(std::string data_root);
    std::string execute(const std::string& sql) override;

private:
    std::string data_root_;
    sp::query::QueryEngine engine_;
};

}  // namespace sp::server
