#include "telemetry/metrics.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>
#include <vector>

namespace sp::telemetry {

void MetricsCollector::record_request(std::chrono::steady_clock::time_point start,
                                      std::chrono::steady_clock::time_point end, bool is_error) {
    const double latency =
        std::chrono::duration<double, std::milli>(end - start).count();
    std::lock_guard lock(mu_);
    events_.push_back(Event{end, latency, is_error});
    const auto now = std::chrono::steady_clock::now();
    const auto keep = now - std::chrono::minutes(11);
    while (!events_.empty() && events_.front().ts < keep) {
        events_.pop_front();
    }
}

double MetricsCollector::rps_in_window(const std::deque<Event>& ev,
                                         std::chrono::steady_clock::time_point now,
                                         std::chrono::milliseconds window) {
    const auto from = now - window;
    size_t count = 0;
    for (const auto& e : ev) {
        if (e.ts >= from) {
            ++count;
        }
    }
    const double sec = static_cast<double>(window.count()) / 1000.0;
    return sec > 0 ? static_cast<double>(count) / sec : 0.0;
}

MetricsSnapshot MetricsCollector::snapshot() const {
    std::lock_guard lock(mu_);
    MetricsSnapshot s;
    const auto now = std::chrono::steady_clock::now();

    s.current_rps = rps_in_window(events_, now, std::chrono::seconds(1));

  // Average RPS over 10 minutes using 1-second buckets.
    const auto ten_min = std::chrono::minutes(10);
    const auto from_10m = now - ten_min;
    std::vector<double> buckets(600, 0.0);
    for (const auto& e : events_) {
        if (e.ts < from_10m) {
            continue;
        }
        const auto idx = std::chrono::duration_cast<std::chrono::seconds>(e.ts - from_10m).count();
        if (idx >= 0 && idx < static_cast<long long>(buckets.size())) {
            buckets[static_cast<size_t>(idx)] += 1.0;
        }
    }
    if (!buckets.empty()) {
        double sum = 0;
        s.max_rps_10m = 0;
        for (double b : buckets) {
            sum += b;
            s.max_rps_10m = std::max(s.max_rps_10m, b);
        }
        s.avg_rps_10m = sum / static_cast<double>(buckets.size());
    }

    const auto from_10s = now - std::chrono::seconds(10);
    double lat_sum = 0;
    size_t lat_count = 0;
    for (const auto& e : events_) {
        if (e.ts >= from_10s) {
            lat_sum += e.latency_ms;
            ++lat_count;
        }
    }
    s.avg_latency_ms_10s = lat_count ? lat_sum / static_cast<double>(lat_count) : 0.0;

    const auto from_1m = now - std::chrono::minutes(1);
    size_t total_1m = 0;
    size_t err_1m = 0;
    for (const auto& e : events_) {
        if (e.ts >= from_1m) {
            ++total_1m;
            if (e.error) {
                ++err_1m;
            }
        }
    }
    s.error_rate_1m = total_1m ? static_cast<double>(err_1m) / static_cast<double>(total_1m) : 0.0;
    return s;
}

std::string MetricsCollector::to_json() const {
    const auto s = snapshot();
    std::ostringstream oss;
    oss << R"({"current_rps":)" << s.current_rps << R"(,"avg_rps_10m":)" << s.avg_rps_10m
        << R"(,"max_rps_10m":)" << s.max_rps_10m << R"(,"avg_latency_ms_10s":)"
        << s.avg_latency_ms_10s << R"(,"error_rate_1m":)" << s.error_rate_1m << '}';
    return oss.str();
}

}  // namespace sp::telemetry
