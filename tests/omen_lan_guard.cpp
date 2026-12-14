// Standalone C++17 tests. No printer, network plugin, or GUI required.
#include "slic3r/GUI/OmenLanGuard.hpp"
#include <iostream>

using namespace OmenLanGuard;
using namespace std::chrono;

constexpr auto report = system_clock::time_point{} + seconds{30};
static_assert(push_age_ms(report + milliseconds{14999}, report) == 14999);
static_assert(push_age_ms(report + seconds{15}, report) == 15000);
static_assert(push_age_ms(report - microseconds{1}, report) < 0);
static_assert(check("A", "A", true, true, "IDLE", 0) == Decision::Ready);
static_assert(check("A", "A", true, true, "FINISH", 14999) == Decision::Ready);
static_assert(check("A", "A", true, true, "IDLE", 15000) == Decision::Stale);
static_assert(check("A", "A", true, true, "IDLE", -1) == Decision::Stale);
static_assert(check("A", "A", true, true, "IDLE", 2000, false, 2000) == Decision::Stale);
static_assert(check("A", "A", true, false, "IDLE", 0) == Decision::Stale);
static_assert(check("A", "A", false, true, "IDLE", 0) == Decision::Disconnected);
static_assert(check("A", "B", true, true, "IDLE", 0) == Decision::Changed);
static_assert(check("A", "", true, true, "IDLE", 0) == Decision::Changed);
static_assert(check("", "", true, true, "IDLE", 0) == Decision::Changed);
static_assert(check("A", "A", true, true, "IDLE", 0, true) == Decision::Busy);

int main()
{
    // The web client starts a print while the desktop prepares its file.
    const auto before_export = check("A", "A", true, true, "IDLE", 100);
    for (const auto *state : {"PREPARE", "SLICING", "RUNNING", "PAUSE"}) {
        const auto before_send = check("A", "A", true, true, state, 1);
        if (before_export != Decision::Ready || before_send != Decision::Busy) return 1;
    }
    for (const auto *state : {"", "FAILED", "INIT", "UNKNOWN", "idle", "IDLE ", "OFFLINE", "PAUSED"})
        if (check("A", "A", true, true, state, 0) != Decision::Unknown) return 2;
    std::cout << "Omen LAN checks passed\n";
}
