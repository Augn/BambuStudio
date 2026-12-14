#pragma once

#include <chrono>
#include <cstdint>
#include <string_view>

namespace OmenLanGuard {

enum class Decision { Ready, Changed, Disconnected, Stale, Busy, Unknown };

constexpr std::int64_t push_age_ms(std::chrono::system_clock::time_point now,
                                   std::chrono::system_clock::time_point last_push) noexcept
{
    // A clock rollback must not turn a future timestamp into a fresh report.
    if (now < last_push) return -1;
    return std::chrono::duration_cast<std::chrono::milliseconds>(now - last_push).count();
}

constexpr bool fresh(std::int64_t age_ms, std::int64_t timeout_ms = 15000) noexcept
{
    return age_ms >= 0 && age_ms < timeout_ms;
}

constexpr bool printable(std::string_view status) noexcept
{
    return status == "IDLE" || status == "FINISH";
}

// An observation of one LAN printer, not a reservation of the printer.
constexpr Decision check(std::string_view expected_id, std::string_view selected_id,
                         bool connected, bool info_ready, std::string_view status,
                         std::int64_t age_ms, bool device_busy = false, std::int64_t timeout_ms = 15000) noexcept
{
    if (expected_id.empty() || selected_id != expected_id) return Decision::Changed;
    if (!connected) return Decision::Disconnected;
    if (!info_ready || !fresh(age_ms, timeout_ms)) return Decision::Stale;
    if (device_busy || status == "PREPARE" || status == "SLICING" || status == "RUNNING" || status == "PAUSE")
        return Decision::Busy;
    return printable(status) ? Decision::Ready : Decision::Unknown;
}

} // namespace OmenLanGuard
