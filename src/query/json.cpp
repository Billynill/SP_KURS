#include "query/json.hpp"

#include "storage/string_pool.hpp"

#include <sstream>

namespace sp::query {

std::string json_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default: out.push_back(c);
        }
    }
    return out;
}

std::string json_string(const std::string& s) { return "\"" + json_escape(s) + "\""; }

std::string json_row(const std::map<std::string, std::string>& fields) {
    std::ostringstream os;
    os << '{';
    bool first = true;
    for (const auto& [k, v] : fields) {
        if (!first) os << ',';
        first = false;
        os << json_string(k) << ':' << v;
    }
    os << '}';
    return os.str();
}

std::string json_array(const std::vector<std::string>& objects) {
    std::ostringstream os;
    os << '[';
    for (std::size_t i = 0; i < objects.size(); ++i) {
        if (i) os << ',';
        os << objects[i];
    }
    os << ']';
    return os.str();
}

std::string value_to_json(const sp::storage::Value& v, const sp::storage::StringPool& pool) {
    if (v.is_null()) return "null";
    if (v.i) return std::to_string(*v.i);
    if (v.str_ref) return json_string(pool.resolve(*v.str_ref));
    return "null";
}

}  // namespace sp::query
