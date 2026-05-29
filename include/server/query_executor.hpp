#pragma once

#include <string>

namespace sp::server {

// Hook for the SQL/executor team. Infrastructure calls this for every query body.
class IQueryExecutor {
public:
    virtual ~IQueryExecutor() = default;
    virtual std::string execute(const std::string& sql) = 0;
};

// Default: forwards to storage catalog with minimal admin commands + stub for SQL.
class StorageQueryExecutor : public IQueryExecutor {
public:
    explicit StorageQueryExecutor(std::string data_root);
    std::string execute(const std::string& sql) override;

private:
    std::string data_root_;
};

}  // namespace sp::server
