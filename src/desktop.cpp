#include "session.hpp"

#include <windows.h>

#include <array>
#include <sstream>
#include <string>

namespace ms {
namespace {

std::wstring object_name(HANDLE object, DWORD& error) {
    std::array<wchar_t, 512> buffer{};
    if (!object) {
        error = GetLastError();
        return L"<unavailable>";
    }
    if (!GetUserObjectInformationW(object, UOI_NAME, buffer.data(), sizeof(buffer), nullptr)) {
        error = GetLastError();
        return L"<name unavailable>";
    }
    error = ERROR_SUCCESS;
    return buffer.data();
}

}  // namespace

DesktopStatus diagnose_desktop() {
    DWORD process_session = 0;
    const bool session_known =
        ProcessIdToSessionId(GetCurrentProcessId(), &process_session) != FALSE;

    DWORD station_error = 0;
    const HWINSTA station = GetProcessWindowStation();
    const auto station_name = object_name(station, station_error);
    USEROBJECTFLAGS flags{};
    DWORD returned = 0;
    const bool station_flags_known =
        station && GetUserObjectInformationW(station, UOI_FLAGS, &flags, sizeof(flags), &returned);
    const bool station_visible = station_flags_known && (flags.dwFlags & WSF_VISIBLE) != 0;

    DWORD current_error = 0;
    const auto current_name =
        object_name(GetThreadDesktop(GetCurrentThreadId()), current_error);

    const HDESK input = OpenInputDesktop(0, FALSE, DESKTOP_READOBJECTS);
    const DWORD input_open_error = input ? ERROR_SUCCESS : GetLastError();
    DWORD input_name_error = 0;
    const auto input_name = object_name(input, input_name_error);
    if (input) {
        CloseDesktop(input);
    }

    POINT cursor{};
    const bool cursor_available = GetCursorPos(&cursor) != FALSE;
    const DWORD cursor_error = cursor_available ? ERROR_SUCCESS : GetLastError();
    RECT clip{};
    const bool clip_available = GetClipCursor(&clip) != FALSE;
    const DWORD clip_error = clip_available ? ERROR_SUCCESS : GetLastError();

    const bool same_desktop = current_error == ERROR_SUCCESS &&
                              input_name_error == ERROR_SUCCESS &&
                              current_name == input_name;
    std::wstringstream description;
    description << L"Session " << (session_known ? std::to_wstring(process_session) : L"?")
                << L"; window station " << station_name
                << L" (error " << station_error << L", visible "
                << (station_visible ? L"yes" : L"no") << L")"
                << L"; thread desktop " << current_name << L" (error " << current_error << L")"
                << L"; input desktop " << input_name << L" (open error "
                << input_open_error << L", name error " << input_name_error << L")"
                << L"; GetCursorPos " << (cursor_available ? L"OK" : L"failed")
                << L" (error " << cursor_error << L")"
                << L"; GetClipCursor " << (clip_available ? L"OK" : L"failed")
                << L" (error " << clip_error << L")";
    return {station_visible && same_desktop && cursor_available && clip_available,
            description.str()};
}

}  // namespace ms
