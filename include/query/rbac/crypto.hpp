#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace sp::query::rbac {

std::string random_salt(std::size_t bytes = 16);
std::string sha256_hex(const std::string& data);
std::string hash_password(const std::string& password, const std::string& salt);
bool verify_password(const std::string& password, const std::string& salt,
                     const std::string& stored_hash);
std::string hmac_sha256(const std::string& key, const std::string& message);
std::string base64url_encode(const std::vector<uint8_t>& data);
std::vector<uint8_t> base64url_decode(const std::string& s);

}  // namespace sp::query::rbac
