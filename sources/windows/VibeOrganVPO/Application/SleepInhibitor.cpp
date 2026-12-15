#include "SleepInhibitor.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace vpo {

bool SleepInhibitor::permitted() noexcept {
#ifdef _WIN32
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
        return false;
    TOKEN_ELEVATION elevation{};
    DWORD size = 0;
    const bool elevated =
        GetTokenInformation(token, TokenElevation, &elevation, sizeof elevation, &size) &&
        elevation.TokenIsElevated != 0;
    CloseHandle(token);
    return elevated;
#else
    return true;
#endif
}

SleepInhibitor::~SleepInhibitor() {
    release();
}

void SleepInhibitor::acquire() noexcept {
#ifdef _WIN32
    if (request_)
        return;
    wchar_t reason[] = L"VibeOrgan VPO is playing";
    REASON_CONTEXT context{};
    context.Version = POWER_REQUEST_CONTEXT_VERSION;
    context.Flags = POWER_REQUEST_CONTEXT_SIMPLE_STRING;
    context.Reason.SimpleReasonString = reason;
    const HANDLE request = PowerCreateRequest(&context);
    if (request == INVALID_HANDLE_VALUE)
        return;
    if (!PowerSetRequest(request, PowerRequestSystemRequired)) {
        CloseHandle(request);
        return;
    }
    // The console screen stays readable; failure here still keeps the computer awake.
    display_ = PowerSetRequest(request, PowerRequestDisplayRequired) != FALSE;
    request_ = request;
#endif
}

void SleepInhibitor::release() noexcept {
#ifdef _WIN32
    if (!request_)
        return;
    if (display_)
        PowerClearRequest(request_, PowerRequestDisplayRequired);
    display_ = false;
    PowerClearRequest(request_, PowerRequestSystemRequired);
    CloseHandle(request_);
    request_ = nullptr;
#endif
}
}
