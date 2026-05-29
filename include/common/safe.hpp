#pragma once

#include <exception>
#include <functional>
#include <string>

namespace sp::common {

// Install process-wide handlers so the binary does not terminate on unhandled exceptions.
void install_crash_guards();

// Run fn; never throw past this boundary. Returns false on failure.
bool run_safe(const std::function<void()>& fn, std::string* err = nullptr);

// Run fn and return its string result or an error JSON payload.
std::string run_safe_string(const std::function<std::string()>& fn);

}  // namespace sp::common
