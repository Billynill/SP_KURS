#include "query/rbac/jwt.hpp"

#include "query/rbac/crypto.hpp"

#include <chrono>
#include <sstream>

namespace sp::query::rbac {
namespace {

std::string b64(const std::string& s) {
    return base64url_encode(std::vector<uint8_t>(s.begin(), s.end()));
}

std::string json_claims(const std::string& sub, int64_t iat, int64_t exp) {
    std::ostringstream os;
    os << "{\"sub\":\"" << sub << "\",\"iat\":" << iat << ",\"exp\":" << exp << "}";
    return os.str();
}

}  // namespace

JwtService::JwtService(std::string secret) : secret_(std::move(secret)) {}

std::string JwtService::issue(const std::string& username, int ttl_seconds) const {
    const auto now = std::chrono::system_clock::now();
    const int64_t iat =
        std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count();
    const int64_t exp = iat + ttl_seconds;
    const std::string header = R"({"alg":"HS256","typ":"JWT"})";
    const std::string payload = json_claims(username, iat, exp);
    const std::string h = b64(header);
    const std::string p = b64(payload);
    const std::string signing_input = h + "." + p;
    const auto sig = hmac_sha256(secret_, signing_input);
    return signing_input + "." + base64url_encode(std::vector<uint8_t>(sig.begin(), sig.end()));
}

std::optional<JwtClaims> JwtService::verify(const std::string& token, std::string& error) const {
    const auto dot1 = token.find('.');
    const auto dot2 = token.find('.', dot1 == std::string::npos ? 0 : dot1 + 1);
    if (dot1 == std::string::npos || dot2 == std::string::npos) {
        error = "malformed token";
        return std::nullopt;
    }
    const std::string signing_input = token.substr(0, dot2);
    const std::string sig_part = token.substr(dot2 + 1);
    const auto expected = hmac_sha256(secret_, signing_input);
    const std::string expected_sig =
        base64url_encode(std::vector<uint8_t>(expected.begin(), expected.end()));
    if (expected_sig != sig_part) {
        error = "invalid signature";
        return std::nullopt;
    }
    const auto payload_bytes = base64url_decode(token.substr(dot1 + 1, dot2 - dot1 - 1));
    const std::string payload(payload_bytes.begin(), payload_bytes.end());
    JwtClaims claims;
    const auto sub_pos = payload.find("\"sub\":\"");
    if (sub_pos == std::string::npos) {
        error = "missing subject";
        return std::nullopt;
    }
    const auto sub_start = sub_pos + 7;
    const auto sub_end = payload.find('"', sub_start);
    claims.subject = payload.substr(sub_start, sub_end - sub_start);
    const auto exp_pos = payload.find("\"exp\":");
    if (exp_pos != std::string::npos) {
        claims.expires_at = std::stoll(payload.substr(exp_pos + 6));
    }
    const auto now = std::chrono::duration_cast<std::chrono::seconds>(
                         std::chrono::system_clock::now().time_since_epoch())
                         .count();
    if (claims.expires_at > 0 && now > claims.expires_at) {
        error = "token expired";
        return std::nullopt;
    }
    return claims;
}

}  // namespace sp::query::rbac
