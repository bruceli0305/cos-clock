#pragma once

#include <array>
#include <cstddef>
#include <string>
#include <string_view>

namespace cos_clock {
enum class Source { Local, Server, Tyrian };
enum class HourCycle { TwentyFour, Twelve };
inline constexpr std::size_t maxClocks = 3;

struct Clock {
    Source source = Source::Local;
    std::size_t style = 0;
    std::size_t slot = 0;
    bool visible = true;
    HourCycle cycle = HourCycle::TwentyFour;
    bool useDaylight = true;
};

struct Clocks {
    std::array<Clock, maxClocks> items{};
    std::size_t count = 1;

    std::size_t FreeSlot(std::size_t preferred = 0) const
    {
        std::array<bool, maxClocks> used{};
        for (std::size_t index = 0; index < count; ++index) used[items[index].slot] = true;
        if (preferred < used.size() && !used[preferred]) return preferred;
        for (std::size_t slot = 0; slot < used.size(); ++slot) {
            if (!used[slot]) return slot;
        }
        return 0;
    }

    void Add()
    {
        if (count == items.size()) return;
        std::array<bool, 3> used{};
        for (std::size_t index = 0; index < count; ++index) {
            used[static_cast<std::size_t>(items[index].source)] = true;
        }
        for (std::size_t source = 0; source < used.size(); ++source) {
            if (!used[source]) {
                const auto slot = FreeSlot();
                items[count++] = {static_cast<Source>(source), 0, slot};
                return;
            }
        }
    }

    void Remove(std::size_t index)
    {
        for (auto next = index + 1; next < count; ++next) items[next - 1] = items[next];
        --count;
    }
};

struct Time {
    unsigned hour;
    unsigned minute;
    unsigned second = 0;
};

struct CalendarDate {
    unsigned year;
    unsigned month;
    unsigned day;
    unsigned weekday; // Sunday is 0.
};

struct DateTime {
    Time time;
    CalendarDate date;
};

constexpr unsigned DisplayHour(Time time, HourCycle cycle)
{
    if (cycle == HourCycle::TwentyFour) return time.hour;
    const auto hour = time.hour % 12;
    return hour ? hour : 12;
}

constexpr const char* Period(Time time)
{
    return time.hour < 12 ? "AM" : "PM";
}

constexpr float HourTurn(Time time, HourCycle cycle)
{
    const unsigned hours = cycle == HourCycle::Twelve ? 12 : 24;
    const auto seconds = (time.hour % hours) * 3600 + time.minute * 60 + time.second;
    return static_cast<float>(seconds) / static_cast<float>(hours * 3600);
}

constexpr Time TyrianTime(unsigned utcHour, unsigned utcMinute, unsigned utcSecond)
{
    // Midnight at even UTC hours, one Tyrian minute per five real seconds.
    const auto seconds = ((utcHour % 2) * 3600 + utcMinute * 60 + utcSecond) * 12;
    return {seconds / 3600, seconds / 60 % 60, seconds % 60};
}

constexpr std::array<std::wstring_view, 3> sourceIds{L"local", L"utc", L"tyrian"};

template<class Templates>
Clocks ParseClocks(std::wstring_view value, const Templates& templates)
{
    Clocks result;
    result.count = 0;
    if (value == L"none") return result;
    while (!value.empty() && result.count < result.items.size()) {
        const auto end = value.find(L',');
        const auto item = value.substr(0, end);
        const auto separator = item.find(L':');
        const auto sourceId = item.substr(0, separator);
        for (std::size_t source = 0; source < sourceIds.size(); ++source) {
            if (sourceId != sourceIds[source]) continue;
            Clock clock{static_cast<Source>(source)};
            if (separator != item.npos) {
                const auto templateAndSlot = item.substr(separator + 1);
                const auto slotSeparator = templateAndSlot.find(L':');
                const auto styleId = templateAndSlot.substr(0, slotSeparator);
                for (std::size_t style = 0; style < templates.size(); ++style) {
                    if (styleId == templates[style].id) clock.style = style;
                }
                if (slotSeparator != templateAndSlot.npos) {
                    const auto slotAndCycle = templateAndSlot.substr(slotSeparator + 1);
                    const auto cycleSeparator = slotAndCycle.find(L':');
                    const auto slot = slotAndCycle.substr(0, cycleSeparator);
                    if (!slot.empty() && slot.front() >= L'0' && slot.front() < L'0' + maxClocks) {
                        clock.slot = static_cast<std::size_t>(slot.front() - L'0');
                        const auto flags = slot.substr(1);
                        clock.visible = flags.find(L'h') == flags.npos;
                        clock.useDaylight = flags.find(L's') == flags.npos;
                    }
                    if (cycleSeparator != slotAndCycle.npos && slotAndCycle.substr(cycleSeparator + 1) == L"12") {
                        clock.cycle = HourCycle::Twelve;
                    }
                }
            }
            clock.slot = result.FreeSlot(clock.slot);
            result.items[result.count++] = clock;
            break;
        }
        if (end == value.npos) break;
        value.remove_prefix(end + 1);
    }
    if (result.count == 0) return {};
    return result;
}

template<class Templates>
std::wstring SerializeClocks(const Clocks& clocks, const Templates& templates)
{
    if (clocks.count == 0) return L"none";
    std::wstring value;
    for (std::size_t index = 0; index < clocks.count; ++index) {
        if (index) value += L',';
        const auto& clock = clocks.items[index];
        value += sourceIds[static_cast<std::size_t>(clock.source)];
        value += L':';
        value += templates[clock.style].id;
        value += L':';
        value += static_cast<wchar_t>(L'0' + clock.slot);
        if (!clock.visible) value += L'h';
        if (!clock.useDaylight) value += L's';
        if (clock.cycle == HourCycle::Twelve) value += L":12";
    }
    return value;
}
}
