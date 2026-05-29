#pragma once

#include <chrono>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>

namespace sp::telemetry {

struct MetricsSnapshot {
    double current_rps{0};
    double avg_rps_10m{0};
    double max_rps_10m{0};
    double avg_latency_ms_10s{0};
    double error_rate_1m{0};
};

class MetricsCollector {
public:
    void record_request(std::chrono::steady_clock::time_point start,
                        std::chrono::steady_clock::time_point end, bool is_error);

    MetricsSnapshot snapshot() const;

    std::string to_json() const;

private:
    struct Event {
        std::chrono::steady_clock::time_point ts;
        double latency_ms{0};
        bool error{false};
    };

    mutable std::mutex mu_;
    std::deque<Event> events_;

    static double rps_in_window(const std::deque<Event>& ev,
                                std::chrono::steady_clock::time_point now,
                                std::chrono::milliseconds window);
};

}  // namespace sp::telemetry
