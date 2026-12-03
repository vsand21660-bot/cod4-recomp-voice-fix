#include "away.h"
#include "diagnostics.h"
#include "log.h"
#include "stutters.h"
#include "title_pulse.h"

#include <cstdlib>
#include <utility>
#include <vector>

void away::Set(bool paused)
{
    stutters::Away(paused);
    title_pulse::Away(paused);
    if (paused) detail::gate.Close();
    else detail::gate.Open();
}

void away::StartSchedule()
{
#ifndef MW2_ANDROID
    const char* text = diag::Text("MW2_PAUSE_AT");
    if (!text || !*text) return;
    std::vector<std::pair<double, double>> spans;
    for (const char* p = text; *p;)
    {
        char* end = nullptr;
        const double from = std::strtod(p, &end);
        if (end == p || *end != ':') break;
        p = end + 1;
        const double to = std::strtod(p, &end);
        if (end == p || to <= from) break;
        spans.emplace_back(from, to);
        p = *end == ',' ? end + 1 : end;
    }
    if (spans.empty())
    {
        LOGW("away: MW2_PAUSE_AT=%s is not <s>:<s>[,<s>:<s>...]; no pause", text);
        return;
    }
    LOGI("away: MW2_PAUSE_AT: %zu pause(s), the first at %.1f s", spans.size(), spans.front().first);
    std::thread([spans = std::move(spans)] {
        const auto start = std::chrono::steady_clock::now();
        const auto at = [&](double s) {
            std::this_thread::sleep_until(start + std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                                                      std::chrono::duration<double>(s)));
        };
        for (const auto& [from, to] : spans)
        {
            at(from);
            Set(true);
            if (OnlineWithOthers())
                LOGI("away: paused; other players are in this game, so it goes on at ten frames a second");
            else
                LOGI("away: paused");
            at(to);
            Set(false);
            LOGI("away: resumed");
        }
    }).detach();
#endif
}
