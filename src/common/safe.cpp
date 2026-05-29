#include "common/safe.hpp"

#include <cstdlib>
#include <iostream>
#include <stdexcept>

namespace sp::common {

namespace {

void terminate_handler() {
    std::cerr << "[fatal] std::terminate called\n";
}

}  // namespace

void install_crash_guards() {
    std::set_terminate(terminate_handler);
}

bool run_safe(const std::function<void()>& fn, std::string* err) {
    try {
        fn();
        return true;
    } catch (const std::exception& ex) {
        if (err) {
            *err = ex.what();
        }
        return false;
    } catch (...) {
        if (err) {
            *err = "unknown exception";
        }
        return false;
    }
}

std::string run_safe_string(const std::function<std::string()>& fn) {
    try {
        return fn();
    } catch (const std::exception& ex) {
        return std::string(R"({"ok":false,"error":")") + ex.what() + R"("})";
    } catch (...) {
        return R"({"ok":false,"error":"unknown exception"})";
    }
}

}  // namespace sp::common
