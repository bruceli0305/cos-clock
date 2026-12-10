#include <d3d11.h>
#include <wrl/client.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <backends/imgui_impl_dx11.h>
#include <backends/imgui_impl_win32.h>
#include <Nexus.h>
#include "Clock.h"
#include "Faces.h"
#include "LocalTime.h"
#include "ServerTime.h"
#include "vendor/rtapi/RTAPI.hpp"

#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <stdexcept>
#include <vector>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND window, UINT message, WPARAM key, LPARAM flags);

namespace {
using namespace cos_clock;

GUI_RENDER render = nullptr;
GUI_RENDER options = nullptr;
INPUTBINDS_PROCESS toggle = nullptr;
NexusLinkData_t nexusLink{};
RTAPI::RealTimeData clientData{};
std::string dataPath;
std::string captured;
bool quickAccess = false;
ImVec2 lastOption;
ImVec2 languageChoice;
ImVec2 firstSource;
ImVec2 firstFormat;
ImVec2 firstDaylight;

void Check(bool passed, const char* message)
{
    if (!passed) throw std::runtime_error(message);
}

void CheckModel()
{
    constexpr auto midnight = TyrianTime(22, 0, 0);
    constexpr auto dawn = TyrianTime(22, 25, 0);
    constexpr auto beforeDawn = TyrianTime(22, 24, 59);
    constexpr auto beforeMidnight = TyrianTime(23, 59, 59);
    static_assert(midnight.hour == 0 && midnight.minute == 0);
    static_assert(dawn.hour == 5 && dawn.minute == 0);
    static_assert(beforeDawn.hour == 4 && beforeDawn.minute == 59);
    static_assert(beforeMidnight.hour == 23 && beforeMidnight.minute == 59);
    static_assert(TyrianTime(0, 0, 4).minute == 0 && TyrianTime(0, 0, 5).minute == 1);
    static_assert(TyrianTime(0, 0, 4).second == 48 && TyrianTime(0, 0, 5).second == 0);
    static_assert(DisplayHour({0, 0}, HourCycle::Twelve) == 12);
    static_assert(DisplayHour({12, 0}, HourCycle::Twelve) == 12);
    static_assert(DisplayHour({23, 59}, HourCycle::Twelve) == 11);
    static_assert(DisplayHour({23, 59}, HourCycle::TwentyFour) == 23);
    static_assert(std::string_view(Period({0, 0})) == "AM" && std::string_view(Period({12, 0})) == "PM");
    static_assert(HourTurn({12, 0}, HourCycle::TwentyFour) == .5f && HourTurn({12, 0}, HourCycle::Twelve) == 0);

    struct TemplateId { std::wstring_view id; };
    constexpr std::array styles{TemplateId{L"digital"}, TemplateId{L"future"}};
    auto clocks = ParseClocks(L"utc:future,tyrian:unknown,local:digital,utc:digital", styles);
    Check(clocks.count == 3 && clocks.items[0].style == 1 && clocks.items[1].style == 0,
        "maximum clocks and fallback for an unknown template");
    clocks.Remove(1);
    Check(SerializeClocks(clocks, styles) == L"utc:future:0,local:digital:2", "remove retains the other clock slots");
    clocks.Add();
    clocks.Add();
    Check(SerializeClocks(clocks, styles) == L"utc:future:0,local:digital:2,tyrian:digital:1", "add unused source and slot");
    clocks.items[1].visible = false;
    clocks.items[1].cycle = HourCycle::Twelve;
    clocks.items[1].useDaylight = false;
    const auto restored = ParseClocks(SerializeClocks(clocks, styles), styles);
    Check(restored.count == 3 && restored.items[1].slot == 2 && !restored.items[1].visible
        && restored.items[1].cycle == HourCycle::Twelve && !restored.items[1].useDaylight
        && restored.items[2].slot == 1 && restored.items[2].visible
        && restored.items[2].cycle == HourCycle::TwentyFour, "visibility, window IDs and format survive rereading");
    Check(ParseClocks(L"invalid:", styles).count == 1, "invalid configuration falls back to the default");
    Check(SerializeClocks(ParseClocks(L"none", styles), styles) == L"none", "empty selection round trip");
    using namespace std::chrono;
    const auto at = Monotonic::now();
    const ServerSample sample{sys_days{2026y / December / 31} + 23h + 59min + 57s, at};
    const auto afterMidnight = sample.At(at + 5s);
    Check(afterMidnight && afterMidnight->time.hour == 0 && afterMidnight->time.minute == 0 && afterMidnight->time.second == 2,
        "official time advances monotonically across midnight");
    Check(afterMidnight->date.year == 2027 && afterMidnight->date.month == 1 && afterMidnight->date.day == 1
        && afterMidnight->date.weekday == 5, "official date and weekday roll over with UTC time");
    Check(!sample.At(at - 1s) && !sample.At(at + 5min), "unavailable for a future or expired official time sample");
}

void CheckLocalTime()
{
    DYNAMIC_TIME_ZONE_INFORMATION pacific{};
    bool found = false;
    for (DWORD index = 0; EnumDynamicTimeZoneInformation(index, &pacific) == ERROR_SUCCESS; ++index) {
        if (std::wstring_view(pacific.TimeZoneKeyName) == L"Pacific Standard Time") {
            found = true;
            break;
        }
    }
    Check(found, "find Windows Pacific time zone");
    const auto check = [&](WORD month, WORD day, WORD utcHour, WORD minute, unsigned expectedHour, bool daylight = true) {
        SYSTEMTIME utc{2026, month, 0, day, utcHour, minute, 27, 0};
        Time local{};
        Check(ReadLocalTime(utc, local, daylight, &pacific) && local.hour == expectedHour
            && local.minute == minute && local.second == 27, "Windows local-time conversion");
    };
    check(1, 15, 12, 0, 4);
    check(7, 15, 12, 0, 5);
    check(3, 8, 9, 59, 1);
    check(3, 8, 10, 0, 3);
    check(11, 1, 8, 59, 1);
    check(11, 1, 9, 0, 1);
    check(7, 15, 12, 0, 4, false);
    check(3, 8, 10, 0, 2, false);
    check(11, 1, 8, 59, 0, false);
    Time time{};
    CalendarDate date{};
    const SYSTEMTIME utcAfterNewYear{2027, 1, 0, 1, 0, 0, 2, 0};
    Check(ReadLocalTime(utcAfterNewYear, time, true, &pacific, &date) && time.hour == 16 && time.second == 2
        && date.year == 2026 && date.month == 12 && date.day == 31 && date.weekday == 4,
        "local date is the calendar day after timezone conversion");
}

void CheckDigitalSeconds()
{
    using DrawFace = void (*)(Time, HourCycle, ImVec2, bool);
    constexpr std::array<DrawFace, 3> digitalFaces{DrawDigital, DrawAmber, DrawMatrix};
    const ImVec2 area{96, 72};
    ImGui::NewFrame();
    ImGui::SetNextWindowSize({320, 250}, ImGuiCond_Always);
    ImGui::Begin("Digital face test");
    auto* canvas = ImGui::GetWindowDrawList();
    const auto origin = ImGui::GetCursorScreenPos();
    const auto vertices = [&](DrawFace draw, unsigned second, bool showSeconds) {
        const int start = canvas->VtxBuffer.Size;
        draw({23, 59, second}, HourCycle::Twelve, area, showSeconds);
        std::vector<std::array<float, 3>> result;
        for (int index = start; index < canvas->VtxBuffer.Size; ++index) {
            const auto& vertex = canvas->VtxBuffer[index];
            Check(vertex.pos.x >= origin.x - 1 && vertex.pos.x <= origin.x + area.x + 1
                && vertex.pos.y >= origin.y - 1 && vertex.pos.y <= origin.y + area.y + 1,
                "digital face fits the compact content area");
            result.push_back({vertex.pos.x, vertex.pos.y, static_cast<float>(vertex.col & 0x00ffffff)});
        }
        return result;
    };
    for (const auto draw : digitalFaces) {
        const auto first = vertices(draw, 8, true);
        Check(!first.empty() && first != vertices(draw, 59, true), "digital face renders changing seconds");
        Check(vertices(draw, 8, false) == vertices(draw, 59, false), "Tyrian digital face ignores seconds");
    }
    ImGui::End();
    ImGui::Render();
}

ImGuiWindow* ClockWindow(std::size_t slot)
{
    constexpr std::array ids{"###CoSClock0", "###CoSClock1", "###CoSClock2"};
    return ImGui::FindWindowByName(ids[slot]);
}

bool ClockIsVisible(std::size_t slot)
{
    const auto* window = ClockWindow(slot);
    return window && window->Active;
}

bool Frame(bool showOptions = false, ImVec2 mouse = {-100, -100}, bool pressed = false)
{
    auto& io = ImGui::GetIO();
    io.MousePos = mouse;
    io.MouseDown[0] = pressed;
    ImGui::NewFrame();
    captured.clear();
    ImGui::LogToClipboard();
    if (showOptions) {
        ImGui::SetNextWindowPos({24, 280}, ImGuiCond_Always);
        ImGui::SetNextWindowSize({580, 400}, ImGuiCond_Always);
        ImGui::Begin("Test Options");
        const auto origin = ImGui::GetCursorScreenPos();
        const auto frameHeight = ImGui::GetFrameHeight();
        const auto spacing = ImGui::GetStyle().ItemSpacing.y;
        languageChoice = {origin.x + 15, origin.y + frameHeight * .5f};
        firstSource = {origin.x + 15, origin.y + frameHeight * 2.5f + spacing * 3};
        firstFormat = {firstSource.x, firstSource.y + (frameHeight + spacing) * 2};
        firstDaylight = {firstSource.x, firstSource.y + (frameHeight + spacing) * 3};
        options();
        const auto min = ImGui::GetItemRectMin();
        const auto max = ImGui::GetItemRectMax();
        lastOption = {(min.x + max.x) / 2, (min.y + max.y) / 2};
        ImGui::End();
    } else render();
    ImGui::LogFinish();
    ImGui::Render();
    return ClockIsVisible(0) || ClockIsVisible(1) || ClockIsVisible(2);
}

void Click(ImVec2 point)
{
    Frame(true, point, true);
    Frame(true, point);
}

void ClickLastOption()
{
    Frame(true);
    Click(lastOption);
}

std::wstring ReadClockSetting(const std::filesystem::path& settingsFile, const wchar_t* name)
{
    wchar_t value[512]{};
    GetPrivateProfileStringW(L"Clock", name, L"", value, ARRAYSIZE(value), settingsFile.c_str());
    return value;
}

std::wstring ReadClocks(const std::filesystem::path& settingsFile)
{
    return ReadClockSetting(settingsFile, L"Clocks");
}

void CheckOverlay()
{
    Frame();
    Frame();
    for (std::size_t slot = 0; slot < maxClocks; ++slot) {
        const auto* window = ClockWindow(slot);
        Check(window && window->Active && (window->Flags & ImGuiWindowFlags_NoTitleBar), "three windows without title bars");
        std::size_t count = 0;
        for (const auto& vertex : window->DrawList->VtxBuffer) {
            if (vertex.col == digitalInk) ++count;
        }
        if (slot == 0) Check(count > 20, "local clock draws vector digital glyphs");
    }
}

void Drag(ImVec2 from, ImVec2 to)
{
    Frame(false, from);
    Frame(false, from, true);
    Frame(false, to, true);
    Frame(false, to);
}

float InkHeight(const ImGuiWindow& window, ImU32 ink)
{
    float top = FLT_MAX;
    float bottom = 0;
    for (const auto& vertex : window.DrawList->VtxBuffer) {
        if (vertex.col != ink) continue;
        top = std::min(top, vertex.pos.y);
        bottom = std::max(bottom, vertex.pos.y);
    }
    return bottom - top;
}

void CheckWindowInteraction()
{
    const auto* first = ClockWindow(0);
    const auto* second = ClockWindow(1);
    const auto* third = ClockWindow(2);
    const auto firstPos = first->Pos;
    const auto firstSize = first->Size;
    const auto secondPos = second->Pos;
    const auto secondSize = second->Size;
    const auto thirdPos = third->Pos;
    const auto thirdSize = third->Size;
    constexpr auto dateInk = IM_COL32(224, 235, 237, 255);
    const auto initialDigits = InkHeight(*first, digitalInk);
    const auto initialDate = InkHeight(*first, dateInk);
    Check(initialDate > 0, "date and weekday render on the local clock");
    const ImVec2 grab(firstPos.x + 20, firstPos.y + 24);
    Drag(grab, {grab.x + 16, grab.y + 96});
    Check(first->Pos.y > firstPos.y + 80, "dragging the clock face moves it");
    const ImVec2 corner(first->Pos.x + first->Size.x - 4, first->Pos.y + first->Size.y - 4);
    Drag(corner, {corner.x + 70, corner.y + 40});
    Check(first->Size.x > firstSize.x + 50 && InkHeight(*first, digitalInk) > initialDigits + 9, "drag resize enlarges the digits");
    Check(InkHeight(*first, dateInk) > initialDate + 2, "drag resize enlarges the date and weekday");
    const ImVec2 enlargedCorner(first->Pos.x + first->Size.x - 4, first->Pos.y + first->Size.y - 4);
    Drag(enlargedCorner, {enlargedCorner.x - 70, enlargedCorner.y - 40});
    Check(first->Size.x < firstSize.x + 10 && InkHeight(*first, digitalInk) < initialDigits + 5, "drag resize shrinks the digits");
    Check(InkHeight(*first, dateInk) > 0 && InkHeight(*first, dateInk) < initialDate + 2, "date scales back to fit the compact clock");
    Check(second->Pos.x == secondPos.x && second->Pos.y == secondPos.y && second->Size.x == secondSize.x
        && second->Size.y == secondSize.y && third->Pos.x == thirdPos.x && third->Pos.y == thirdPos.y
        && third->Size.x == thirdSize.x && third->Size.y == thirdSize.y, "resizing and moving one window leaves the others alone");
}

AddonAPI_t MakeHost(ImGuiContext* context)
{
    AddonAPI_t host{};
    host.ImguiContext = context;
    host.ImguiMalloc = reinterpret_cast<void*>(+[](size_t size, void*) { return std::malloc(size); });
    host.ImguiFree = reinterpret_cast<void*>(+[](void* data, void*) { std::free(data); });
    host.Paths_GetAddonDirectory = [](const char*) { return dataPath.c_str(); };
    host.GUI_Register = [](ERenderType type, GUI_RENDER callback) {
        if (type == RT_Render) render = callback;
        if (type == RT_OptionsRender) options = callback;
    };
    host.GUI_Deregister = [](GUI_RENDER callback) {
        if (render == callback) render = nullptr;
        if (options == callback) options = nullptr;
    };
    host.DataLink_Get = [](const char* name) -> void* {
        if (std::string_view(name) == DL_RTAPI) return &clientData;
        return &nexusLink;
    };
    host.InputBinds_RegisterWithString = [](const char*, INPUTBINDS_PROCESS callback, const char*) { toggle = callback; };
    host.InputBinds_Deregister = [](const char*) { toggle = nullptr; };
    host.Textures_GetOrCreateFromResource = [](const char*, uint32_t id, HMODULE module) -> Texture_t* {
        static Texture_t icon{};
        return FindResourceW(module, MAKEINTRESOURCEW(id), L"PNG") ? &icon : nullptr;
    };
    host.QuickAccess_Add = [](const char*, const char* icon, const char*, const char*, const char*) {
        quickAccess = std::string_view(icon) == "COS_CLOCK_ICON_V1";
    };
    host.QuickAccess_Remove = [](const char*) { quickAccess = false; };
    nexusLink.IsGameplay = true;
    return host;
}

LRESULT CALLBACK PreviewWindowProc(HWND window, UINT message, WPARAM key, LPARAM flags)
{
    if (message == WM_CLOSE) { PostQuitMessage(0); return 0; }
    if (ImGui_ImplWin32_WndProcHandler(window, message, key, flags)) return 1;
    return DefWindowProcW(window, message, key, flags);
}

void RunPreview(AddonDefinition_t& definition)
{
    using Microsoft::WRL::ComPtr;
    constexpr UINT width = 700, height = 665;
    constexpr wchar_t windowClass[] = L"CoSClockPreview";
    const auto instance = GetModuleHandleW(nullptr);
    WNDCLASSW style{};
    style.lpfnWndProc = PreviewWindowProc;
    style.hInstance = instance;
    style.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    style.lpszClassName = windowClass;
    Check(RegisterClassW(&style) != 0, "register preview window");
    constexpr DWORD flags = WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT bounds{0, 0, width, height};
    Check(AdjustWindowRect(&bounds, flags, FALSE) != FALSE, "size preview window");
    const auto window = CreateWindowExW(0, windowClass, L"协同学院时钟 · 桌面预览", flags, CW_USEDEFAULT, CW_USEDEFAULT,
        bounds.right - bounds.left, bounds.bottom - bounds.top, nullptr, nullptr, instance, nullptr);
    Check(window != nullptr, "create preview window");

    DXGI_SWAP_CHAIN_DESC description{};
    description.BufferDesc.Width = width;
    description.BufferDesc.Height = height;
    description.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    description.SampleDesc.Count = 1;
    description.BufferCount = 1;
    description.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    description.OutputWindow = window;
    description.Windowed = TRUE;
    ComPtr<IDXGISwapChain> swap;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> graphics;
    Check(SUCCEEDED(D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
        nullptr, 0, D3D11_SDK_VERSION, &description, &swap, &device, nullptr, &graphics)), "create preview graphics device");
    ComPtr<ID3D11Texture2D> target;
    Check(SUCCEEDED(swap->GetBuffer(0, IID_PPV_ARGS(target.GetAddressOf()))), "get preview buffer");
    ComPtr<ID3D11RenderTargetView> view;
    Check(SUCCEEDED(device->CreateRenderTargetView(target.Get(), nullptr, &view)), "create preview render target");

    auto* context = ImGui::CreateContext();
    const auto layout = dataPath + "/windows.ini";
    ImGui::GetIO().IniFilename = layout.c_str();
    ImGui::StyleColorsDark();
    Check(ImGui_ImplWin32_Init(window), "initialize preview input");
    Check(ImGui_ImplDX11_Init(device.Get(), graphics.Get()), "initialize preview rendering");
    auto host = MakeHost(context);
    host.SwapChain = swap.Get();
    definition.Load(&host);
    Check(render && options, "clock registers preview and options");

    ShowWindow(window, SW_SHOW);
    if (!IsWindowVisible(window)) ShowWindow(window, SW_SHOW);
    SetForegroundWindow(window);
    MSG message{};
    while (message.message != WM_QUIT) {
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE) && message.message != WM_QUIT) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        if (message.message == WM_QUIT) break;
        if (IsIconic(window)) { WaitMessage(); continue; }
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        render();
        ImGui::SetNextWindowPos({24, 270}, ImGuiCond_Always);
        ImGui::SetNextWindowSize({width - 48, height - 294}, ImGuiCond_Always);
        constexpr auto panelFlags = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoTitleBar
            | ImGuiWindowFlags_NoSavedSettings;
        if (ImGui::Begin("Settings", nullptr, panelFlags)) options();
        ImGui::End();
        ImGui::Render();
        constexpr float background[]{0.065f, 0.075f, 0.085f, 1.0f};
        graphics->OMSetRenderTargets(1, view.GetAddressOf(), nullptr);
        graphics->ClearRenderTargetView(view.Get(), background);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        Check(SUCCEEDED(swap->Present(1, 0)), "present clock preview");
    }
    definition.Unload();
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext(context);
    DestroyWindow(window);
}

void CheckAddon(AddonDefinition_t& definition, const std::filesystem::path& settingsFile)
{
    auto* context = ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {1000, 740};
    io.SetClipboardTextFn = [](void*, const char* value) { captured = value; };
    unsigned char* pixels = nullptr;
    int width = 0, height = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    io.Fonts->SetTexID(reinterpret_cast<ImTextureID>(1));
    CheckDigitalSeconds();
    auto host = MakeHost(context);

    definition.Load(&host);
    Check(render && options && toggle && quickAccess, "Nexus registers render, settings, keybind and embedded shortcut");
    Frame(true);
    Frame(true);
    Check(captured.find("Local time") != captured.npos && captured.find("Add clock") != captured.npos,
        "first run shows a single local clock and an add button");
    ClickLastOption();
    Check(ReadClocks(settingsFile) == L"local:digital:0,utc:digital:1", "adding a clock saves the two selected sources");
    ClickLastOption();
    Check(ReadClocks(settingsFile) == L"local:digital:0,utc:digital:1,tyrian:digital:2", "third clock is saved");
    Frame(true);
    Check(captured.find("Add clock") == captured.npos, "settings hide the add button at the maximum");
    CheckOverlay();
    CheckWindowInteraction();
    Frame(true);
    Click(firstDaylight);
    Check(ReadClocks(settingsFile) == L"local:digital:0s,utc:digital:1,tyrian:digital:2", "local daylight checkbox persists");
    Frame(true);
    Click(firstDaylight);
    Frame(true);
    const ImVec2 thirdSwitch(42, lastOption.y);
    Click(thirdSwitch);
    Frame();
    Check(ClockIsVisible(0) && ClockIsVisible(1) && !ClockIsVisible(2), "settings can hide one clock");
    Check(ReadClocks(settingsFile) == L"local:digital:0,utc:digital:1,tyrian:digital:2h", "per-clock visibility is saved");
    toggle("COS_CLOCK_TOGGLE", true);
    Check(Frame(), "releasing the shortcut does not toggle the clock");
    toggle("COS_CLOCK_TOGGLE", false);
    Check(!Frame(), "shortcut can hide the overlay");
    toggle("COS_CLOCK_TOGGLE", false);
    Check(Frame(), "shortcut can restore the overlay");
    nexusLink.IsGameplay = false;
    Check(!Frame(), "overlay hides outside gameplay");
    nexusLink.IsGameplay = true;
    definition.Unload();
    Check(!render && !options && !toggle && !quickAccess, "unload releases all callbacks");

    definition.Load(&host);
    Frame();
    Check(ClockIsVisible(0) && ClockIsVisible(1) && !ClockIsVisible(2), "reload keeps the third clock hidden");
    Frame(true);
    Click({thirdSwitch.x, lastOption.y});
    CheckOverlay();
    ClickLastOption();
    Check(ReadClocks(settingsFile) == L"local:digital:0,utc:digital:1", "removing the third clock persists the change");
    Frame(true);
    Click(firstFormat);
    Frame(true);
    const auto* popup = ImGui::FindWindowByName("##Combo_00");
    Check(popup && popup->Active, "open the hour-format selector");
    const auto line = ImGui::GetFontSize() + ImGui::GetStyle().ItemSpacing.y;
    Click({popup->Pos.x + 22, popup->DC.CursorStartPos.y + line + ImGui::GetFontSize() * 0.5f});
    Check(ReadClocks(settingsFile) == L"local:digital:0:12,utc:digital:1", "12-hour selection is per clock and persists");
    Frame();
    Check(captured.find("AM") != captured.npos || captured.find("PM") != captured.npos, "12-hour clock shows its period");
    Frame(true);
    Click(firstSource);
    Frame(true);
    popup = ImGui::FindWindowByName("##Combo_00");
    Check(popup && popup->Active, "the time source opens a selector");
    Click({popup->Pos.x + 22, popup->DC.CursorStartPos.y + line * 2 + ImGui::GetFontSize() * 0.5f});
    Check(ReadClocks(settingsFile) == L"tyrian:digital:0:12,utc:digital:1", "selecting the Tyrian cycle changes only the chosen clock");
    definition.Unload();

    const auto checkFaces = [&](const wchar_t* value, const std::array<ImU32, 3>& inks) {
        Check(WritePrivateProfileStringW(L"Clock", L"Clocks", value, settingsFile.c_str()), "write face configuration");
        definition.Load(&host);
        Frame();
        Frame();
        for (std::size_t slot = 0; slot < inks.size(); ++slot) {
            const auto* window = ClockWindow(slot);
            Check(window && window->Active, "clock renders after changing template");
            bool hasInk = false;
            for (const auto& vertex : window->DrawList->VtxBuffer) {
                if (vertex.col == inks[slot]) { hasInk = true; break; }
            }
            Check(hasInk, "clock draws the selected vector face");
        }
        definition.Unload();
    };
    checkFaces(L"local:digital:0:12,local:amber:1,local:matrix:2", {digitalInk, amberInk, matrixInk});
    checkFaces(L"local:ivory:0,local:orbit:1,local:amber:2:12", {quartzAccent, orbitInk, amberInk});
    Check(WritePrivateProfileStringW(L"Clock", L"Clocks", L"local:ivory:0,local:orbit:1", settingsFile.c_str()), "write quartz settings");
    definition.Load(&host);
    Frame(true);
    Frame(true);
    Check(captured.find("Hour format") == captured.npos, "quartz settings have no 24-hour selector");
    Frame();
    Check(captured.find("AM") != captured.npos || captured.find("PM") != captured.npos, "quartz face forces 12-hour time");
    definition.Unload();
    Check(WritePrivateProfileStringW(L"Clock", L"Clocks", L"tyrian:digital:0", settingsFile.c_str()), "write client phase settings");
    clientData.GameBuild = 1;
    clientData.MapID = 1;
    clientData.GameState = RTAPI::EGameState::Gameplay;
    clientData.TimeOfDay = RTAPI::ETimeOfDay::Dusk;
    definition.Load(&host);
    Frame();
    Check(captured.find("Map phase: Dusk") != captured.npos, "map phase comes from client RTAPI");
    clientData.GameBuild = 0;
    Frame();
    Check(captured.find("Map phase:") == captured.npos, "unloaded client RTAPI does not expose stale phase");
    definition.Unload();
    ImGui::DestroyContext(context);
}

void CheckLanguage(AddonDefinition_t& definition, const std::filesystem::path& settingsFile)
{
    using Microsoft::WRL::ComPtr;
    const HWND window = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 32, 32,
        nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    Check(window != nullptr, "create a window for font texture testing");
    DXGI_SWAP_CHAIN_DESC description{};
    description.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    description.SampleDesc.Count = 1;
    description.BufferCount = 1;
    description.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    description.OutputWindow = window;
    description.Windowed = TRUE;
    ComPtr<IDXGISwapChain> swap;
    ComPtr<ID3D11Device> device;
    Check(SUCCEEDED(D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
        nullptr, 0, D3D11_SDK_VERSION, &description, &swap, &device, nullptr, nullptr)), "create fixture swap chain");
    auto* context = ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {1000, 740};
    io.SetClipboardTextFn = [](void*, const char* value) { captured = value; };
    Check(io.Fonts->AddFontDefault() && io.Fonts->Build(), "build English-only host atlas");
    io.Fonts->SetTexID(reinterpret_cast<ImTextureID>(1));
    auto host = MakeHost(context);
    host.SwapChain = swap.Get();
    Check(WritePrivateProfileStringW(L"Clock", L"Clocks", L"local:digital:0", settingsFile.c_str())
        && WritePrivateProfileStringW(L"Clock", L"Language", L"en", settingsFile.c_str()), "write English starting preference");
    definition.Load(&host);
    const auto choose = [&](int index) {
        Frame(true);
        Click(languageChoice);
        Frame(true);
        const auto* popup = ImGui::FindWindowByName("##Combo_00");
        Check(popup && popup->Active, "open language selector");
        constexpr float fallbackFontSize = 16;
        const auto row = fallbackFontSize + ImGui::GetStyle().ItemSpacing.y;
        Click({popup->Pos.x + 22, popup->DC.CursorStartPos.y + row * static_cast<float>(index) + fallbackFontSize * .5f});
        Frame(true);
    };
    Frame(true);
    Frame(true);
    Check(captured.find("Use daylight saving time") != captured.npos && captured.find("Language / 语言") != captured.npos,
        "English UI and bilingual selector");
    choose(2);
    Check(ReadClockSetting(settingsFile, L"Language") == L"zh-CN" && captured.find("启用夏令时") != captured.npos,
        "Chinese UI with bundled font");
    Frame();
    Frame();
    Check(captured.find("本地时间") != captured.npos && captured.find("周") != captured.npos,
        "clock label and weekday switch to Chinese");
    definition.Unload();
    definition.Load(&host);
    Frame(true);
    Check(captured.find("启用夏令时") != captured.npos, "language persists after reloading the DLL");
    choose(1);
    Check(ReadClockSetting(settingsFile, L"Language") == L"en" && captured.find("Use daylight saving time") != captured.npos,
        "switch UI back to English");
    choose(0);
    Check(ReadClockSetting(settingsFile, L"Language") == L"system", "can restore the Windows language preference");
    definition.Unload();
    ImGui::DestroyContext(context);
    swap.Reset();
    DestroyWindow(window);
}
}

int wmain(int argc, wchar_t** argv)
{
    if (argc == 2 && std::wstring_view(argv[1]) == L"--server-time") {
        const auto sample = FetchOfficialTime();
        if (!sample) {
            std::fputs("No fresh UTC sample from api.guildwars2.com.\n", stderr);
            return 1;
        }
        const auto dateTime = sample->At(sample->anchor);
        if (!dateTime) return 1;
        const auto [hour, minute, second] = dateTime->time;
        const auto [year, month, day, weekday] = dateTime->date;
        std::printf("Official API UTC %04u-%02u-%02u %02u:%02u:%02u (weekday %u)\n", year, month, day, hour, minute, second, weekday);
        return 0;
    }
    const bool preview = argc == 3 && std::wstring_view(argv[2]) == L"--preview";
    const bool versionOnly = argc == 3 && std::wstring_view(argv[2]) == L"--release-version";
    if (argc != 2 && !preview && !versionOnly) return 1;
    const auto directory = preview ? std::filesystem::absolute(argv[1]).parent_path() / L"preview-state"
        : std::filesystem::temp_directory_path() / (L"CoSClockTests-" + std::to_wstring(GetCurrentProcessId()));
    const auto settingsFile = directory / L"clock.ini";
    try {
        const auto dll = LoadLibraryW(argv[1]);
        Check(dll != nullptr, "load DLL");
        const auto getDefinition = reinterpret_cast<AddonDefinition_t* (*)()>(GetProcAddress(dll, "GetAddonDef"));
        Check(getDefinition != nullptr, "Nexus entry point");
        auto* addon = getDefinition();
        Check(addon && addon->Signature == 0x972AB62Du && addon->APIVersion == NEXUS_API_VERSION, "addon identity and ABI");
        Check(addon->Provider == UP_GitHub && addon->UpdateLink
            && std::string_view(addon->UpdateLink) == "https://github.com/bruceli0305/cos-clock", "Nexus GitHub update source");
        if (versionOnly) {
            const auto version = addon->Version;
            std::printf("v%u.%u.%u", unsigned(version.Major), unsigned(version.Minor), unsigned(version.Build));
            if (version.Revision) std::printf(".%u", unsigned(version.Revision));
            std::putchar('\n');
            Check(FreeLibrary(dll) != FALSE, "free DLL");
            return 0;
        }
        if (preview) {
            std::filesystem::create_directories(directory);
            if (!std::filesystem::exists(settingsFile)) {
                Check(WritePrivateProfileStringW(L"Clock", L"Clocks", L"local:amber:0:12,utc:ivory:1,tyrian:orbit:2", settingsFile.c_str()),
                    "initialize preview clocks");
            }
        } else {
            CheckModel();
            CheckLocalTime();
            Check(std::filesystem::create_directory(directory), "create isolated settings directory");
        }
        const auto path = directory.u8string();
        dataPath.assign(reinterpret_cast<const char*>(path.data()), path.size());
        if (preview) RunPreview(*addon);
        else {
            CheckAddon(*addon, settingsFile);
            CheckLanguage(*addon, settingsFile);
        }
        Check(FreeLibrary(dll) != FALSE, "free DLL");
        if (preview) return 0;
        std::filesystem::remove(settingsFile);
        std::filesystem::remove(directory);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "CoS Clock: %s\n", error.what());
        return 1;
    }
    std::puts("CoS Clock model, settings, rendering and DLL lifecycle passed.");
    return 0;
}
