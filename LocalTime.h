#pragma once

#include <Windows.h>
#include "Clock.h"

namespace cos_clock {
inline bool ReadLocalTime(const SYSTEMTIME& utc, Time& result, bool useDaylight = true,
    const DYNAMIC_TIME_ZONE_INFORMATION* zone = nullptr, CalendarDate* date = nullptr)
{
    DYNAMIC_TIME_ZONE_INFORMATION rules{};
    if (zone) rules = *zone;
    else if (GetDynamicTimeZoneInformation(&rules) == TIME_ZONE_ID_INVALID) return false;

    SYSTEMTIME local{};
    if (useDaylight) {
        rules.DynamicDaylightTimeDisabled = FALSE;
        if (!SystemTimeToTzSpecificLocalTimeEx(&rules, &utc, &local)) return false;
    } else {
        TIME_ZONE_INFORMATION standard{};
        if (!GetTimeZoneInformationForYear(utc.wYear, &rules, &standard)) return false;
        TIME_ZONE_INFORMATION fixed{};
        fixed.Bias = standard.Bias + standard.StandardBias;
        if (!SystemTimeToTzSpecificLocalTime(&fixed, &utc, &local)) return false;
    }
    result = {local.wHour, local.wMinute, local.wSecond};
    if (date) *date = {local.wYear, local.wMonth, local.wDay, local.wDayOfWeek};
    return true;
}
}
