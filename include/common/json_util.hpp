#pragma once

#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

namespace sp::common {

inline std::string json_escape(const std::string& s) {
    std::ostringstream oss;
    for (char c : s) {
        switch (c) {
            case '"':
                oss << "\\\"";
                break;
            case '\\':
                oss << "\\\\";
                break;
            case '\n':
                oss << "\\n";
                break;
            case '\r':
                oss << "\\r";
                break;
            case '\t':
                oss << "\\t";
                break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    oss << "\\u" << std::hex << std::setw(4) << std::setfill('0')
                        << static_cast<int>(static_cast<unsigned char>(c)) << std::dec;
                } else {
                    oss << c;
                }
        }
    }
    return oss.str();
}

inline std::string json_error(const std::string& msg) {
    return R"({"ok":false,"error":")" + json_escape(msg) + R"("})";
}

inline std::string json_ok_string(const std::string& data) {
    return R"({"ok":true,"data":")" + json_escape(data) + R"("})";
}

inline std::string json_ok_array(const std::vector<std::string>& rows) {
    std::ostringstream oss;
    oss << R"({"ok":true,"data":[)";
    for (size_t i = 0; i < rows.size(); ++i) {
        if (i) {
            oss << ',';
        }
        oss << '"' << json_escape(rows[i]) << '"';
    }
    oss << "]}";
    return oss.str();
}

}  // namespace sp::common
