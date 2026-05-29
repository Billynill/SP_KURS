#pragma once

#include <optional>
#include <string>

namespace sp::query::rbac {

struct JwtClaims {
    std::string subject;
    int64_t issued_at = 0;
    int64_t expires_at = 0;
};

class JwtService {
public:
    explicit JwtService(std::string secret);

    std::string issue(const std::string& username, int ttl_seconds = 3600) const;
    std::optional<JwtClaims> verify(const std::string& token, std::string& error) const;

private:
    std::string secret_;
};

}  // namespace sp::query::rbac
