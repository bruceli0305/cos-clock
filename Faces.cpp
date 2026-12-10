#include "Faces.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <numbers>

namespace cos_clock {
namespace {
struct Point { float x, y; };
constexpr std::size_t maxDigitPoints = 15;

struct Stroke {
    std::array<Point, maxDigitPoints> points{};
    std::size_t count = 0;
};

constexpr Stroke MakeStroke(std::initializer_list<Point> points)
{
    Stroke stroke;
    for (const auto point : points) stroke.points[stroke.count++] = point;
    return stroke;
}

constexpr Stroke digitStrokes[]{
    MakeStroke({{.23f,.06f},{.77f,.06f},{.91f,.20f},{.91f,.80f},{.77f,.94f},{.23f,.94f},{.09f,.80f},{.09f,.20f},{.23f,.06f}}),
    MakeStroke({{.28f,.24f},{.54f,.06f},{.54f,.94f}}),
    MakeStroke({{.10f,.24f},{.23f,.06f},{.76f,.06f},{.90f,.21f},{.90f,.39f},{.10f,.86f},{.10f,.94f},{.91f,.94f}}),
    MakeStroke({{.10f,.08f},{.84f,.08f},{.48f,.45f},{.78f,.48f},{.91f,.61f},{.91f,.80f},{.77f,.94f},{.22f,.94f},{.09f,.82f}}),
    MakeStroke({{.75f,.94f},{.75f,.06f},{.10f,.65f},{.10f,.71f},{.93f,.71f}}),
    MakeStroke({{.88f,.07f},{.16f,.07f},{.10f,.48f},{.72f,.48f},{.90f,.61f},{.90f,.80f},{.76f,.94f},{.24f,.94f},{.10f,.81f}}),
    MakeStroke({{.80f,.07f},{.35f,.07f},{.10f,.35f},{.10f,.79f},{.25f,.94f},{.75f,.94f},{.90f,.79f},{.90f,.58f},{.75f,.44f},{.25f,.44f},{.10f,.58f}}),
    MakeStroke({{.08f,.08f},{.91f,.08f},{.36f,.94f}}),
    MakeStroke({{.50f,.47f},{.13f,.34f},{.13f,.20f},{.26f,.07f},{.74f,.07f},{.87f,.20f},{.87f,.34f},{.50f,.47f},{.10f,.64f},{.10f,.80f},{.24f,.94f},{.76f,.94f},{.90f,.80f},{.90f,.64f},{.50f,.47f}}),
    MakeStroke({{.20f,.93f},{.65f,.93f},{.90f,.65f},{.90f,.21f},{.75f,.06f},{.25f,.06f},{.10f,.21f},{.10f,.42f},{.25f,.56f},{.75f,.56f},{.90f,.42f}}),
};

constexpr unsigned segmentMasks[]{
    0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f,
};

constexpr std::array<unsigned, 7> dotRows[]{
    {14,17,19,21,25,17,14}, {4,12,4,4,4,4,14}, {14,17,1,2,4,8,31}, {30,1,1,14,1,1,30},
    {2,6,10,18,31,2,2}, {31,16,16,30,1,1,30}, {6,8,16,30,17,17,14}, {31,1,2,4,8,8,8},
    {14,17,17,14,17,17,14}, {14,17,17,15,1,2,12},
};

ImVec2 Center(ImVec2 area)
{
    const auto cursor = ImGui::GetCursorScreenPos();
    return {cursor.x + area.x * .5f, cursor.y + area.y * .5f};
}

ImVec2 Around(ImVec2 center, float radius, float turn)
{
    constexpr auto tau = 2 * std::numbers::pi_v<float>;
    return {center.x + std::sin(turn * tau) * radius, center.y - std::cos(turn * tau) * radius};
}

void StrokeDigit(ImDrawList& canvas, unsigned digit, ImVec2 at, float height, ImU32 ink)
{
    const auto& stroke = digitStrokes[digit];
    std::array<ImVec2, maxDigitPoints> points;
    for (std::size_t index = 0; index < stroke.count; ++index) {
        const auto point = stroke.points[index];
        points[index] = {at.x + point.x * height * .58f, at.y + point.y * height};
    }
    canvas.AddPolyline(points.data(), static_cast<int>(stroke.count), ink, false, std::max(.75f, height * .075f));
}

std::array<unsigned, 6> Digits(Time time, HourCycle cycle)
{
    const auto hour = DisplayHour(time, cycle);
    return {hour / 10, hour % 10, time.minute / 10, time.minute % 10, time.second / 10, time.second % 10};
}

constexpr float strokeGroupPitch = 2.05f;

void StrokeTime(ImDrawList& canvas, const std::array<unsigned, 6>& digits, std::size_t groups,
    ImVec2 center, float height, ImU32 ink)
{
    const float left = center.x - (static_cast<float>(groups - 1) * strokeGroupPitch + 1.31f) * height * .5f;
    for (std::size_t group = 0; group < groups; ++group) {
        const float x = left + static_cast<float>(group) * strokeGroupPitch * height;
        const float y = center.y - height * .5f;
        StrokeDigit(canvas, digits[group * 2], {x, y}, height, ink);
        StrokeDigit(canvas, digits[group * 2 + 1], {x + height * .73f, y}, height, ink);
        if (group + 1 == groups) continue;
        for (const auto side : {-1.f, 1.f}) {
            canvas.AddCircleFilled({x + height * 1.68f, center.y + side * height * .21f}, height * .054f, ink);
        }
    }
}

void SegmentBar(ImDrawList& canvas, ImVec2 from, ImVec2 to, float halfWidth, ImU32 ink)
{
    const float x = to.x - from.x;
    const float y = to.y - from.y;
    const float scale = halfWidth / std::sqrt(x * x + y * y);
    const ImVec2 parallel(x * scale, y * scale);
    const ImVec2 normal(-parallel.y, parallel.x);
    const ImVec2 points[]{
        from, {from.x + parallel.x - normal.x, from.y + parallel.y - normal.y},
        {to.x - parallel.x - normal.x, to.y - parallel.y - normal.y}, to,
        {to.x - parallel.x + normal.x, to.y - parallel.y + normal.y},
        {from.x + parallel.x + normal.x, from.y + parallel.y + normal.y},
    };
    canvas.AddConvexPolyFilled(points, static_cast<int>(std::size(points)), ink);
}

void Segments(ImDrawList& canvas, unsigned digit, ImVec2 at, float size)
{
    constexpr Point endpoints[][2]{
        {{.12f,.09f},{.49f,.09f}}, {{.53f,.13f},{.53f,.46f}}, {{.53f,.54f},{.53f,.87f}},
        {{.12f,.91f},{.49f,.91f}}, {{.08f,.54f},{.08f,.87f}}, {{.08f,.13f},{.08f,.46f}},
        {{.12f,.50f},{.49f,.50f}},
    };
    for (std::size_t index = 0; index < std::size(endpoints); ++index) {
        const auto [from, to] = endpoints[index];
        const auto ink = segmentMasks[digit] & (1u << index) ? amberInk : IM_COL32(81, 54, 34, 255);
        SegmentBar(canvas, {at.x + from.x * size, at.y + from.y * size}, {at.x + to.x * size, at.y + to.y * size},
            size * .044f, ink);
    }
}

void DotDigit(ImDrawList& canvas, unsigned digit, ImVec2 at, float step)
{
    for (std::size_t row = 0; row < dotRows[digit].size(); ++row) {
        for (unsigned column = 0; column < 5; ++column) {
            const auto ink = dotRows[digit][row] & (16u >> column) ? matrixInk : IM_COL32(36, 64, 83, 255);
            canvas.AddCircleFilled({at.x + static_cast<float>(column) * step, at.y + static_cast<float>(row) * step},
                step * .3f, ink);
        }
    }
}

void Hand(ImDrawList& canvas, ImVec2 center, float turn, float length, float width, ImU32 ink)
{
    const auto tail = Around(center, width * .75f, turn + .5f);
    const auto shoulder = Around(center, length * .77f, turn);
    const ImVec2 points[]{
        tail, Around(shoulder, width, turn - .25f), Around(center, length, turn),
        Around(shoulder, width, turn + .25f),
    };
    canvas.AddConvexPolyFilled(points, static_cast<int>(std::size(points)), ink);
}

void Orbit(ImDrawList& canvas, ImVec2 center, float radius, float turn, float width, ImU32 ink)
{
    // ImGui paths use radians from the right, while the clock starts at the top.
    constexpr auto top = -std::numbers::pi_v<float> * .5f;
    constexpr auto tau = std::numbers::pi_v<float> * 2;
    canvas.AddCircle(center, radius, IM_COL32(37, 68, 85, 255), 0, width * .5f);
    if (turn > 0) {
        canvas.PathArcTo(center, radius, top, top + turn * tau, std::max(3, static_cast<int>(turn * 80)));
        canvas.PathStroke(ink, false, width);
    }
    const auto end = Around(center, radius, turn);
    canvas.AddCircleFilled(end, width * .9f, ink);
}
}

void DrawDigital(Time time, HourCycle cycle, ImVec2 area, bool showSeconds)
{
    const std::size_t groups = showSeconds ? 3 : 2;
    const float width = static_cast<float>(groups - 1) * strokeGroupPitch + 1.45f;
    const float size = std::min(area.y * .92f, area.x / width);
    if (size > 0) StrokeTime(*ImGui::GetWindowDrawList(), Digits(time, cycle), groups, Center(area), size, digitalInk);
}

void DrawAmber(Time time, HourCycle cycle, ImVec2 area, bool showSeconds)
{
    constexpr float pitch = 1.88f;
    const std::size_t groups = showSeconds ? 3 : 2;
    const float width = static_cast<float>(groups - 1) * pitch + 1.48f;
    const float size = std::min(area.y / 1.23f, area.x / (width + .24f));
    if (size <= 0) return;
    auto& canvas = *ImGui::GetWindowDrawList();
    const auto center = Center(area);
    const auto digits = Digits(time, cycle);
    const float left = center.x + (.055f - width * .5f) * size;
    for (std::size_t index = 0; index < groups * 2; ++index) {
        const auto offset = static_cast<float>(index / 2) * pitch + static_cast<float>(index % 2) * .76f;
        const ImVec2 origin(left + offset * size, center.y - size * .5f);
        const ImVec2 min(origin.x - size * .055f, origin.y - size * .08f);
        const ImVec2 max(origin.x + size * .665f, origin.y + size * 1.08f);
        canvas.AddRectFilled(min, max, IM_COL32(51, 33, 24, 255), size * .07f);
        canvas.AddRect(min, max, IM_COL32(105, 65, 37, 255), size * .07f);
        Segments(canvas, digits[index], origin, size);
        canvas.AddLine({min.x, center.y}, {max.x, center.y}, IM_COL32(28, 18, 15, 145));
    }
    for (std::size_t group = 0; group + 1 < groups; ++group) {
        const auto x = left + (static_cast<float>(group) * pitch + 1.625f) * size;
        for (const auto side : {-1.f, 1.f}) {
            const auto y = center.y + side * size * .16f;
            canvas.AddRectFilled({x - size * .041f, y - size * .041f}, {x + size * .041f, y + size * .041f}, amberInk);
        }
    }
}

void DrawMatrix(Time time, HourCycle cycle, ImVec2 area, bool showSeconds)
{
    const std::size_t rows = showSeconds ? 3 : 2;
    constexpr float pitch = 8.8f;
    const float top = static_cast<float>(rows - 1) * pitch * .5f + 3;
    const float step = std::min(area.y / (top * 2 + 2.7f), area.x / 14.f);
    if (step <= 0) return;
    auto& canvas = *ImGui::GetWindowDrawList();
    const auto center = Center(area);
    const auto digits = Digits(time, cycle);
    for (std::size_t row = 0; row < rows; ++row) {
        const float y = center.y + (static_cast<float>(row) * pitch - top) * step;
        DotDigit(canvas, digits[row * 2], {center.x - 5 * step, y}, step);
        DotDigit(canvas, digits[row * 2 + 1], {center.x + step, y}, step);
        if (row + 1 == rows) continue;
        const float separatorY = y + (pitch * .5f + 3) * step;
        canvas.AddLine({center.x - step * 6, separatorY}, {center.x + step * 6, separatorY},
            IM_COL32(78, 143, 174, 255), std::max(1.f, step * .13f));
    }
}

void DrawQuartz(Time time, HourCycle cycle, ImVec2 area, bool)
{
    const float radius = std::min(area.x, area.y) * .48f;
    if (radius <= 0) return;
    auto& canvas = *ImGui::GetWindowDrawList();
    const auto center = Center(area);
    constexpr auto ink = IM_COL32(55, 42, 33, 255);
    canvas.AddCircleFilled(center, radius, IM_COL32(125, 92, 64, 255));
    canvas.AddCircleFilled(center, radius * .94f, IM_COL32(240, 226, 197, 255));
    canvas.AddCircle(center, radius * .89f, IM_COL32(173, 142, 106, 255), 0, std::max(.75f, radius * .012f));
    const auto hours = cycle == HourCycle::Twelve ? 12u : 24u;
    for (unsigned hour = 0; hour < hours; ++hour) {
        const auto turn = static_cast<float>(hour) / static_cast<float>(hours);
        const bool major = hour % (hours / 4) == 0;
        canvas.AddLine(Around(center, radius * (major ? .77f : .83f), turn), Around(center, radius * .88f, turn),
            ink, radius * (major ? .037f : .018f));
        if (major) {
            const auto numeral = hour == 0 && hours == 12 ? 12u : hour;
            const bool two = numeral >= 10 || hours == 24;
            const float height = radius * .155f;
            const auto anchor = Around(center, radius * .62f, turn);
            if (two) StrokeDigit(canvas, numeral / 10, {anchor.x - height * .64f, anchor.y - height * .5f}, height, ink);
            StrokeDigit(canvas, numeral % 10, {anchor.x + height * (two ? .06f : -.29f), anchor.y - height * .5f}, height, ink);
        }
    }
    Hand(canvas, center, HourTurn(time, cycle), radius * .51f, radius * .046f, ink);
    const auto minuteTurn = (static_cast<float>(time.minute) + static_cast<float>(time.second) / 60) / 60;
    Hand(canvas, center, minuteTurn, radius * .75f, radius * .032f, ink);
    const float secondTurn = static_cast<float>(time.second) / 60;
    canvas.AddLine(Around(center, radius * .18f, secondTurn + .5f), Around(center, radius * .81f, secondTurn),
        quartzAccent, std::max(1.f, radius * .021f));
    canvas.AddCircleFilled(center, radius * .052f, quartzAccent);
}

void DrawOrbit(Time time, HourCycle cycle, ImVec2 area, bool)
{
    const float radius = std::min(area.x, area.y) * .48f;
    if (radius <= 0) return;
    auto& canvas = *ImGui::GetWindowDrawList();
    const auto center = Center(area);
    canvas.AddCircleFilled(center, radius, IM_COL32(13, 30, 43, 255));
    for (unsigned tick = 0; tick < 12; ++tick) {
        const auto turn = static_cast<float>(tick) / 12;
        canvas.AddLine(Around(center, radius * .91f, turn), Around(center, radius * .97f, turn),
            IM_COL32(80, 124, 150, 255), std::max(.75f, radius * .015f));
    }
    const auto minuteTurn = (static_cast<float>(time.minute) + static_cast<float>(time.second) / 60) / 60;
    Orbit(canvas, center, radius * .83f, HourTurn(time, cycle), radius * .035f, orbitInk);
    Orbit(canvas, center, radius * .71f, minuteTurn, radius * .032f, IM_COL32(121, 176, 255, 255));
    Orbit(canvas, center, radius * .59f, static_cast<float>(time.second) / 60, radius * .024f, IM_COL32(255, 169, 96, 255));
    StrokeTime(canvas, Digits(time, cycle), 2, center, radius * .27f, orbitInk);
}
}
