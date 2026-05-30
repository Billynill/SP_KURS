#pragma once

#include "storage/string_pool.hpp"
#include "storage/types.hpp"

#include <map>
#include <string>
#include <vector>

namespace sp::query {

std::string json_escape(const std::string& s);
std::string json_string(const std::string& s);
std::string json_row(const std::map<std::string, std::string>& fields);
std::string json_array(const std::vector<std::string>& objects);
std::string value_to_json(const sp::storage::Value& v, const sp::storage::StringPool& pool);

}  // namespace sp::query
