#include <Windows.h>
#include <winhttp.h>
#include <cstdio>

#include "ServerTime.h"

namespace cos_clock {
using namespace std::chrono;

namespace {
struct HttpHandle {
    HINTERNET value;
    ~HttpHandle() { if (value) WinHttpCloseHandle(value); }
};
}

std::optional<DateTime> ServerSample::At(Monotonic::time_point now) const
{
    const auto elapsed = now - anchor;
    if (elapsed < 0s || elapsed >= 5min) return {};
    const auto current = utc + duration_cast<seconds>(elapsed);
    const auto day = floor<days>(current);
    const auto secondsOfDay = static_cast<unsigned>((current - day).count());
    const year_month_day date{day};
    return DateTime{{secondsOfDay / 3600, secondsOfDay / 60 % 60, secondsOfDay % 60},
        {static_cast<unsigned>(static_cast<int>(date.year())), static_cast<unsigned>(date.month()),
            static_cast<unsigned>(date.day()), weekday{day}.c_encoding()}};
}

std::optional<ServerSample> FetchOfficialTime(std::stop_token stop)
{
    const auto fail = [stop](const char* stage) -> std::optional<ServerSample> {
        if (!stop.stop_possible()) std::fprintf(stderr, "Official clock: %s (%lu)\n", stage, GetLastError());
        return {};
    };
    if (stop.stop_requested()) return {};
    const HttpHandle session{WinHttpOpen(L"CoS Clock", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0)};
    if (!session.value || !WinHttpSetTimeouts(session.value, 1500, 1500, 2000, 2500)) return fail("session");
    const HttpHandle connection{WinHttpConnect(session.value, L"api.guildwars2.com", INTERNET_DEFAULT_HTTPS_PORT, 0)};
    if (!connection.value) return fail("connection");
    const HttpHandle request{WinHttpOpenRequest(connection.value, L"GET", L"/v2/build", nullptr, nullptr, nullptr,
        WINHTTP_FLAG_SECURE | WINHTTP_FLAG_REFRESH)};
    if (!request.value) return fail("request");
    DWORD disabled = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
    if (!WinHttpSetOption(request.value, WINHTTP_OPTION_DISABLE_FEATURE, &disabled, sizeof(disabled))) return fail("request options");

    const auto started = Monotonic::now();
    if (!WinHttpSendRequest(request.value, L"Cache-Control: no-cache, no-store\r\n", DWORD(-1), nullptr, 0, 0, 0)
        || stop.stop_requested() || !WinHttpReceiveResponse(request.value, nullptr)) return fail("response");
    const auto received = Monotonic::now();
    if (stop.stop_requested() || received - started > 4s) return fail("timeout");
    DWORD status = 0;
    DWORD length = sizeof(status);
    if (!WinHttpQueryHeaders(request.value, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX, &status, &length, WINHTTP_NO_HEADER_INDEX) || status != 200) return fail("HTTP status");
    wchar_t age[32]{};
    length = sizeof(age);
    if (WinHttpQueryHeaders(request.value, WINHTTP_QUERY_CUSTOM, L"Age", age, &length, WINHTTP_NO_HEADER_INDEX)
        ? std::wstring_view(age) != L"0"
        : GetLastError() != ERROR_WINHTTP_HEADER_NOT_FOUND) return fail("Age header");
    SYSTEMTIME date{};
    length = sizeof(date);
    if (!WinHttpQueryHeaders(request.value, WINHTTP_QUERY_DATE | WINHTTP_QUERY_FLAG_SYSTEMTIME,
        WINHTTP_HEADER_NAME_BY_INDEX, &date, &length, WINHTTP_NO_HEADER_INDEX) || date.wYear < 2012
        || date.wHour > 23 || date.wMinute > 59 || date.wSecond > 59) return fail("Date header");
    const auto calendar = year{date.wYear} / date.wMonth / date.wDay;
    if (!calendar.ok()) return fail("Date header calendar");
    return ServerSample{sys_days{calendar} + hours{date.wHour} + minutes{date.wMinute} + seconds{date.wSecond},
        received - (received - started) / 2};
}

std::optional<DateTime> ServerClock::Current()
{
    const auto now = Monotonic::now();
    if (pending_.valid() && pending_.wait_for(0s) == std::future_status::ready) {
        if (const auto result = pending_.get()) sample_ = result;
        worker_.join();
    }
    if (!pending_.valid() && now >= retryAt_) {
        retryAt_ = now + 1min;
        try {
            std::packaged_task<std::optional<ServerSample>(std::stop_token)> query(FetchOfficialTime);
            auto result = query.get_future();
            worker_ = std::jthread([task = std::move(query)](std::stop_token stop) mutable { task(stop); });
            pending_ = std::move(result);
        } catch (const std::system_error&) {
            // Keep the last valid sample through a temporary thread startup failure.
        }
    }
    return sample_ ? sample_->At(now) : std::nullopt;
}

void ServerClock::Reset()
{
    if (worker_.joinable()) {
        worker_.request_stop();
        worker_.join();
    }
    pending_ = {};
    sample_.reset();
    retryAt_ = {};
}
}
