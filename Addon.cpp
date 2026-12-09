#include <d3d11.h>
#include <imgui.h>
#include <Nexus.h>
#include "vendor/rtapi/RTAPI.hpp"
#include "Clock.h"
#include "Faces.h"
#include "LocalTime.h"
#include "ServerTime.h"
#include "PluginFonts.h"

#include <algorithm>
#include <atomic>
#include <filesystem>

namespace {
using namespace cos_clock;

constexpr uint32_t signature = 0x972AB62Du;
constexpr char displayName[] = "CoS Clock";
constexpr char updateLink[] = "https://github.com/bruceli0305/cos-clock";
constexpr char dataFolder[] = "CoSClock";
constexpr char bindId[] = "COS_CLOCK_TOGGLE";
constexpr char quickId[] = "COS_CLOCK";
constexpr char iconId[] = "COS_CLOCK_ICON_V1";
constexpr unsigned iconResource = 101;
constexpr unsigned fontResource = 102;
constexpr std::array<const char*, maxClocks> windowIds{"###CoSClock0", "###CoSClock1", "###CoSClock2"};
constexpr std::wstring_view chineseGlyphs = L"协同学院时钟本地间服务器（）泰瑞亚标准周期简洁电子琥珀分屏冰蓝点阵象牙石英深海轨道小制显示此添加移除来源模板设置无法保存启用夏令未同步地图阶段：黎明白昼黄昏夜晚语言跟随系统体中文";

enum class Language { System, English, Chinese };
constexpr std::array languageIds{L"system", L"en", L"zh-CN"};

struct Label {
    const char* en;
    const char* zh;

    const char* Get(bool chinese) const { return chinese ? zh : en; }
};

constexpr std::array<Label, 3> sources{{
    {"Local time", "本地时间"},
    {"Server time (UTC)", "服务器时间（UTC）"},
    {"Tyrian cycle", "泰瑞亚标准周期"},
}};

constexpr std::array<Label, 2> cycles{{{"24-hour", "24 小时制"}, {"12-hour", "12 小时制"}}};
constexpr std::array<Label, 4> phases{{
    {"Map phase: Dawn", "地图阶段：黎明"},
    {"Map phase: Day", "地图阶段：白昼"},
    {"Map phase: Dusk", "地图阶段：黄昏"},
    {"Map phase: Night", "地图阶段：夜晚"},
}};

struct ClockTemplate {
    std::wstring_view id;
    Label name;
    float initialHeight;
    float minimumHeight;
    void (*draw)(Time, HourCycle, ImVec2);
    bool twelveHourOnly = false;
};

constexpr std::array templates{
    ClockTemplate{L"digital", {"Minimal digital", "简洁电子"}, 4.8f, 3.6f, DrawDigital},
    ClockTemplate{L"amber", {"Amber split display", "琥珀分屏"}, 5.5f, 4.2f, DrawAmber},
    ClockTemplate{L"matrix", {"Ice dot matrix", "冰蓝点阵"}, 10.5f, 8.0f, DrawMatrix},
    ClockTemplate{L"ivory", {"Ivory quartz", "象牙石英"}, 13.3f, 10.5f, DrawQuartz, true},
    ClockTemplate{L"orbit", {"Deep-sea orbit", "深海轨道"}, 13.3f, 10.5f, DrawOrbit, true},
};

AddonAPI_t* api = nullptr;
HMODULE module = nullptr;
std::filesystem::path settings;
Clocks clocks;
chat::PluginFonts fonts;
ServerClock officialClock;
Language language = Language::System;
bool fontAttempted = false;
bool systemChinese = false;
bool visible = true;
bool bindRegistered = false;
bool shortcutRegistered = false;
bool saveFailed = false;
std::atomic_bool toggleRequested = false;

bool SupportsChinese(const ImFont& font)
{
    return std::ranges::all_of(chineseGlyphs, [&font](wchar_t glyph) { return font.FindGlyphNoFallback(glyph) != nullptr; });
}

ImFont* ChineseFont()
{
    if (auto* font = ImGui::GetFont(); SupportsChinese(*font)) return font;
    if (!api->SwapChain || !module) return nullptr;
    if (!fontAttempted) {
        fontAttempted = true;
        const auto resource = FindResourceW(module, MAKEINTRESOURCEW(fontResource), RT_RCDATA);
        const auto data = resource ? LoadResource(module, resource) : nullptr;
        if (data) fonts.Build(LockResource(data), SizeofResource(module, resource), chineseGlyphs);
    }
    auto* swap = static_cast<IDXGISwapChain*>(api->SwapChain);
    Microsoft::WRL::ComPtr<ID3D11Device> device;
    if (FAILED(swap->GetDevice(IID_PPV_ARGS(device.GetAddressOf()))) || !fonts.EnsureTexture(device.Get())) return nullptr;
    auto* font = fonts.Font();
    return font && SupportsChinese(*font) ? font : nullptr;
}

bool WantsChinese()
{
    return language == Language::Chinese || (language == Language::System && systemChinese);
}

void SaveClocks()
{
    const auto value = SerializeClocks(clocks, templates);
    saveFailed = settings.empty() || !WritePrivateProfileStringW(L"Clock", L"Clocks", value.c_str(), settings.c_str());
}

const Label* ReadClientPhase()
{
    if (!api->DataLink_Get) return nullptr;
    const auto* data = static_cast<const RTAPI::RealTimeData*>(api->DataLink_Get(DL_RTAPI));
    if (!data || !data->GameBuild || !data->MapID || data->GameState != RTAPI::EGameState::Gameplay) return nullptr;
    const auto phase = static_cast<std::size_t>(data->TimeOfDay);
    return phase < phases.size() ? &phases[phase] : nullptr;
}

void Render()
{
    if (toggleRequested.exchange(false)) visible = !visible;
    if (!visible || !clocks.count) return;
    const auto* link = api->DataLink_Get ? static_cast<const NexusLinkData_t*>(api->DataLink_Get(DL_NEXUS_LINK)) : nullptr;
    if (link && !link->IsGameplay) return;

    auto* font = WantsChinese() ? ChineseFont() : nullptr;
    const bool chinese = font != nullptr;
    if (font) ImGui::PushFont(font);
    bool needsServer = false;
    for (std::size_t index = 0; index < clocks.count; ++index) {
        const auto& clock = clocks.items[index];
        if (clock.visible && clock.source != Source::Local) needsServer = true;
    }
    const auto serverUtc = needsServer ? officialClock.Current() : std::nullopt;
    const auto* phase = needsServer ? ReadClientPhase() : nullptr;
    const auto& style = ImGui::GetStyle();
    const float em = ImGui::GetFontSize();
    const ImVec2 origin(24, 24);
    const auto screen = ImGui::GetIO().DisplaySize;
    const float width = em * 12;
    float tallest = 0;
    for (std::size_t index = 0; index < clocks.count; ++index) {
        tallest = std::max(tallest, templates[clocks.items[index].style].initialHeight);
    }
    const auto pitchX = width + style.ItemSpacing.x;
    const auto pitchY = em * tallest + style.ItemSpacing.y;
    const auto columns = static_cast<std::size_t>(std::clamp(static_cast<int>((screen.x - origin.x) / pitchX),
        1, static_cast<int>(maxClocks)));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.045f, 0.06f, 0.07f, 1.0f));
    constexpr auto flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav
        | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
    for (std::size_t index = 0; index < clocks.count; ++index) {
        const auto& clock = clocks.items[index];
        if (!clock.visible) continue;
        const auto source = static_cast<std::size_t>(clock.source);
        const auto* label = sources[source].Get(chinese);
        const auto& face = templates[clock.style];
        const bool showPhase = phase && clock.source == Source::Tyrian;
        const auto cycle = face.twelveHourOnly ? HourCycle::Twelve : clock.cycle;
        Time time{};
        bool available = false;
        switch (clock.source) {
        case Source::Local: {
            SYSTEMTIME utc{};
            GetSystemTime(&utc);
            available = ReadLocalTime(utc, time, clock.useDaylight);
            break;
        }
        case Source::Server:
            if (serverUtc) time = *serverUtc;
            available = serverUtc.has_value();
            break;
        case Source::Tyrian:
            if (serverUtc) time = TyrianTime(serverUtc->hour, serverUtc->minute, serverUtc->second);
            available = serverUtc.has_value();
            break;
        }
        const bool showPeriod = available && cycle == HourCycle::Twelve;
        const auto periodWidth = showPeriod ? ImGui::CalcTextSize(Period(time)).x : 0.0f;
        const float labelWidth = ImGui::CalcTextSize(label).x + (showPeriod ? periodWidth + style.ItemSpacing.x : 0.0f);
        const float minWidth = std::max(em * 7.3f, labelWidth + style.WindowPadding.x * 2);
        const float phaseHeight = showPhase ? ImGui::GetTextLineHeightWithSpacing() : 0.0f;
        const float minHeight = em * face.minimumHeight + phaseHeight;
        ImGui::SetNextWindowPos(ImVec2(origin.x + pitchX * static_cast<float>(clock.slot % columns),
            origin.y + pitchY * static_cast<float>(clock.slot / columns)), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(width, em * face.initialHeight + phaseHeight), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSizeConstraints(ImVec2(minWidth, minHeight),
            ImVec2(std::max(minWidth, screen.x), std::max(minHeight, screen.y)));
        ImGui::SetNextWindowBgAlpha(0.92f);
        if (ImGui::Begin(windowIds[clock.slot], nullptr, flags)) {
            ImGui::TextDisabled("%s", label);
            if (showPeriod) {
                ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - periodWidth);
                ImGui::TextDisabled("%s", Period(time));
            }
            if (showPhase) ImGui::TextDisabled("%s", phase->Get(chinese));
            if (!available) ImGui::TextDisabled("%s", chinese ? "未同步" : "Not synced");
            else {
                auto area = ImGui::GetContentRegionAvail();
                area.y -= em * 0.3f;
                face.draw(time, cycle, area);
            }
        }
        ImGui::End();
    }
    ImGui::PopStyleColor();
    if (font) ImGui::PopFont();
}

void Options()
{
    auto* font = ChineseFont();
    if (font) ImGui::PushFont(font);
    const std::array names{font ? "System default / 跟随系统" : "System default", "English", font ? "简体中文" : "Simplified Chinese"};
    const auto selectedLanguage = static_cast<std::size_t>(language);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
    if (ImGui::BeginCombo(font ? "Language / 语言###ClockLanguage" : "Language###ClockLanguage", names[selectedLanguage])) {
        for (std::size_t index = 0; index < names.size(); ++index) {
            const bool selected = index == selectedLanguage;
            if (ImGui::Selectable(names[index], selected)) {
                language = static_cast<Language>(index);
                saveFailed = settings.empty() ||
                    !WritePrivateProfileStringW(L"Clock", L"Language", languageIds[index], settings.c_str());
            }
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    if (font) ImGui::PopFont();
    const bool chinese = font && WantsChinese();
    if (!chinese) font = nullptr;
    if (font) ImGui::PushFont(font);
    ImGui::Checkbox(chinese ? "显示时钟" : "Show clocks", &visible);
    bool changed = false;
    for (std::size_t index = 0; index < clocks.count; ++index) {
        auto& clock = clocks.items[index];
        const auto source = static_cast<std::size_t>(clock.source);
        ImGui::PushID(static_cast<int>(clock.slot));
        ImGui::Separator();
        ImGui::PushItemWidth(ImGui::GetFontSize() * 14);
        if (ImGui::BeginCombo(chinese ? "时间来源" : "Time source", sources[source].Get(chinese))) {
            for (std::size_t candidate = 0; candidate < sources.size(); ++candidate) {
                if (ImGui::Selectable(sources[candidate].Get(chinese), candidate == source)) {
                    clock.source = static_cast<Source>(candidate);
                    changed = true;
                }
                if (candidate == source) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        if (ImGui::BeginCombo(chinese ? "模板" : "Template", templates[clock.style].name.Get(chinese))) {
            for (std::size_t candidate = 0; candidate < templates.size(); ++candidate) {
                const auto selected = candidate == clock.style;
                if (ImGui::Selectable(templates[candidate].name.Get(chinese), selected)) {
                    clock.style = candidate;
                    changed = true;
                }
                if (selected) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        const auto cycle = static_cast<std::size_t>(clock.cycle);
        if (!templates[clock.style].twelveHourOnly &&
            ImGui::BeginCombo(chinese ? "时制" : "Hour format", cycles[cycle].Get(chinese))) {
            for (std::size_t candidate = 0; candidate < cycles.size(); ++candidate) {
                if (ImGui::Selectable(cycles[candidate].Get(chinese), candidate == cycle)) {
                    clock.cycle = static_cast<HourCycle>(candidate);
                    changed = true;
                }
                if (candidate == cycle) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        ImGui::PopItemWidth();
        if (clock.source == Source::Local &&
            ImGui::Checkbox(chinese ? "启用夏令时" : "Use daylight saving time", &clock.useDaylight)) changed = true;
        if (ImGui::Checkbox(chinese ? "显示此时钟" : "Show this clock", &clock.visible)) changed = true;
        ImGui::SameLine();
        const bool remove = ImGui::SmallButton(chinese ? "移除时钟" : "Remove clock");
        ImGui::PopID();
        if (remove) {
            clocks.Remove(index);
            changed = true;
            break;
        }
    }
    if (clocks.count < clocks.items.size() && ImGui::Button(chinese ? "添加时钟" : "Add clock")) {
        clocks.Add();
        visible = true;
        changed = true;
    }
    if (changed) SaveClocks();
    if (saveFailed) ImGui::TextUnformatted(chinese ? "无法保存时钟设置" : "Could not save clock settings.");
    if (font) ImGui::PopFont();
}

void Toggle(const char*, bool release)
{
    if (release) return;
    auto pending = toggleRequested.load();
    while (!toggleRequested.compare_exchange_weak(pending, !pending)) {}
}

void Load(AddonAPI_t* host)
{
    if (api || !host || !host->ImguiContext || !host->ImguiMalloc || !host->ImguiFree
        || !host->GUI_Register || !host->GUI_Deregister) return;
    api = host;
    ImGui::SetAllocatorFunctions(reinterpret_cast<void* (*)(size_t, void*)>(host->ImguiMalloc),
        reinterpret_cast<void (*)(void*, void*)>(host->ImguiFree));
    ImGui::SetCurrentContext(static_cast<ImGuiContext*>(host->ImguiContext));
    systemChinese = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_CHINESE;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(&signature), &module);

    if (host->Paths_GetAddonDirectory) {
        if (const auto* path = host->Paths_GetAddonDirectory(dataFolder); path && *path) {
            const std::filesystem::path directory{std::u8string_view(reinterpret_cast<const char8_t*>(path))};
            std::error_code error;
            std::filesystem::create_directories(directory, error);
            if (!error) {
                settings = directory / L"clock.ini";
                wchar_t value[512]{};
                GetPrivateProfileStringW(L"Clock", L"Clocks", L"local:digital", value, ARRAYSIZE(value), settings.c_str());
                clocks = ParseClocks(value, templates);
                GetPrivateProfileStringW(L"Clock", L"Language", L"system", value, ARRAYSIZE(value), settings.c_str());
                const auto selected = std::ranges::find(languageIds, std::wstring_view(value));
                if (selected != languageIds.end()) language = static_cast<Language>(selected - languageIds.begin());
            }
        }
    }
    host->GUI_Register(RT_Render, Render);
    host->GUI_Register(RT_OptionsRender, Options);
    if (host->InputBinds_RegisterWithString && host->InputBinds_Deregister) {
        host->InputBinds_RegisterWithString(bindId, Toggle, "(null)");
        bindRegistered = true;
    }
    if (bindRegistered && host->QuickAccess_Add && host->QuickAccess_Remove) {
        const char* icon = "ICON_NEXUS";
        if (host->Textures_GetOrCreateFromResource && module &&
            host->Textures_GetOrCreateFromResource(iconId, iconResource, module)) icon = iconId;
        host->QuickAccess_Add(quickId, icon, icon, bindId, displayName);
        shortcutRegistered = true;
    }
}

void Unload()
{
    if (!api) return;
    api->GUI_Deregister(Options);
    api->GUI_Deregister(Render);
    if (shortcutRegistered) api->QuickAccess_Remove(quickId);
    if (bindRegistered) api->InputBinds_Deregister(bindId);
    officialClock.Reset();
    fonts.Reset();
    settings.clear();
    clocks = {};
    language = Language::System;
    module = nullptr;
    fontAttempted = systemChinese = bindRegistered = shortcutRegistered = saveFailed = false;
    visible = true;
    toggleRequested = false;
    ImGui::SetCurrentContext(nullptr);
    api = nullptr;
}
}

extern "C" __declspec(dllexport) AddonDefinition_t* GetAddonDef()
{
    static AddonDefinition_t definition{signature, NEXUS_API_VERSION, displayName, {0, 3, 2, 0}, "gw2.org.cn",
        "Local, server and Tyrian clocks.", Load, Unload, AF_None, UP_GitHub, updateLink};
    return &definition;
}
