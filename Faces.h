#pragma once

#include <imgui.h>
#include "Clock.h"

namespace cos_clock {
inline constexpr ImU32 digitalInk = IM_COL32(184, 255, 218, 255);
inline constexpr ImU32 amberInk = IM_COL32(255, 192, 107, 255);
inline constexpr ImU32 quartzAccent = IM_COL32(153, 57, 47, 255);
inline constexpr ImU32 matrixInk = IM_COL32(143, 220, 255, 255);
inline constexpr ImU32 orbitInk = IM_COL32(112, 228, 205, 255);

void DrawDigital(Time time, HourCycle cycle, ImVec2 area, bool showSeconds);
void DrawAmber(Time time, HourCycle cycle, ImVec2 area, bool showSeconds);
void DrawMatrix(Time time, HourCycle cycle, ImVec2 area, bool showSeconds);
void DrawQuartz(Time time, HourCycle cycle, ImVec2 area, bool showSeconds);
void DrawOrbit(Time time, HourCycle cycle, ImVec2 area, bool showSeconds);
}
