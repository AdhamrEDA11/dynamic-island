#include "platform/Tray.h"

#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <vector>

namespace di::platform {
namespace {

constexpr UINT kIconId = 1;

// Distance from a point to a capsule (a stadium shape). Negative inside.
float DistanceToCapsule(float x, float y, float left, float top, float right, float bottom) {
    const float radius = (bottom - top) * 0.5f;
    const float centerY = (top + bottom) * 0.5f;
    const float segmentLeft = left + radius;
    const float segmentRight = right - radius;
    const float nearestX = std::clamp(x, segmentLeft, segmentRight);
    const float dx = x - nearestX;
    const float dy = y - centerY;
    return std::sqrt(dx * dx + dy * dy) - radius;
}

void CopyTooltip(wchar_t (&target)[128], const std::wstring& text) {
    const size_t count = std::min(text.size(), static_cast<size_t>(std::size(target)) - 1);
    std::copy_n(text.begin(), count, target);
    target[count] = L'\0';
}

NOTIFYICONDATAW MakeData(void* owner, unsigned int callback) {
    NOTIFYICONDATAW data{};
    data.cbSize = sizeof(data);
    data.hWnd = static_cast<HWND>(owner);
    data.uID = kIconId;
    data.uCallbackMessage = callback;
    return data;
}

}  // namespace

TrayIcon::~TrayIcon() { Remove(); }

bool TrayIcon::Add(void* owner, unsigned int callbackMessage, const std::wstring& tooltip) {
    Remove();

    if (owner == nullptr) {
        return false;
    }

    icon_ = CreateIslandIcon(32);
    if (icon_ == nullptr) {
        return false;
    }

    owner_ = owner;
    callback_ = callbackMessage;

    NOTIFYICONDATAW data = MakeData(owner, callbackMessage);
    data.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    data.hIcon = static_cast<HICON>(icon_);
    CopyTooltip(data.szTip, tooltip);

    added_ = Shell_NotifyIconW(NIM_ADD, &data) != FALSE;
    return added_;
}

bool TrayIcon::ShowBalloon(const std::wstring& title, const std::wstring& text) {
    if (!added_ || owner_ == nullptr) {
        return false;
    }

    NOTIFYICONDATAW data = MakeData(owner_, callback_);
    data.uFlags = NIF_INFO;
    data.dwInfoFlags = NIIF_NONE;

    const size_t titleCount =
        std::min(title.size(), static_cast<size_t>(std::size(data.szInfoTitle)) - 1);
    std::copy_n(title.begin(), titleCount, data.szInfoTitle);
    data.szInfoTitle[titleCount] = L'\0';

    const size_t textCount =
        std::min(text.size(), static_cast<size_t>(std::size(data.szInfo)) - 1);
    std::copy_n(text.begin(), textCount, data.szInfo);
    data.szInfo[textCount] = L'\0';

    return Shell_NotifyIconW(NIM_MODIFY, &data) != FALSE;
}

void TrayIcon::Remove() {
    if (added_) {
        NOTIFYICONDATAW data = MakeData(owner_, callback_);
        Shell_NotifyIconW(NIM_DELETE, &data);
        added_ = false;
    }

    if (icon_ != nullptr) {
        DestroyIcon(static_cast<HICON>(icon_));
        icon_ = nullptr;
    }
}

void TrayIcon::SetTooltip(const std::wstring& tooltip) {
    if (!added_) {
        return;
    }

    NOTIFYICONDATAW data = MakeData(owner_, callback_);
    data.uFlags = NIF_TIP;
    CopyTooltip(data.szTip, tooltip);
    Shell_NotifyIconW(NIM_MODIFY, &data);
}

void* CreateIslandIcon(int size) {
    const int extent = std::max(size, 8);

    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = extent;
    info.bmiHeader.biHeight = -extent;  // top-down
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP colour = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (colour == nullptr || bits == nullptr) {
        if (colour != nullptr) {
            DeleteObject(colour);
        }
        return nullptr;
    }

    // The pill's silhouette, drawn from the same shape the window paints.
    const float left = static_cast<float>(extent) * 0.06f;
    const float right = static_cast<float>(extent) * 0.94f;
    const float top = static_cast<float>(extent) * 0.27f;
    const float bottom = static_cast<float>(extent) * 0.73f;

    auto* pixels = static_cast<std::uint32_t*>(bits);
    for (int y = 0; y < extent; ++y) {
        for (int x = 0; x < extent; ++x) {
            const float distance =
                DistanceToCapsule(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, left,
                                  top, right, bottom);
            // One pixel of antialiasing at the edge.
            const float coverage = std::clamp(0.5f - distance, 0.0f, 1.0f);
            const auto level = static_cast<std::uint32_t>(std::lround(240.0f * coverage));
            const auto alpha = static_cast<std::uint32_t>(std::lround(255.0f * coverage));
            pixels[y * extent + x] = (alpha << 24) | (level << 16) | (level << 8) | level;
        }
    }

    // The mask is unused for a 32-bit icon, but CreateIconIndirect still wants a
    // valid monochrome bitmap next to the colour one.
    HBITMAP mask = CreateBitmap(extent, extent, 1, 1, nullptr);
    if (mask == nullptr) {
        DeleteObject(colour);
        return nullptr;
    }
    const int maskStride = ((extent + 15) / 16) * 2;
    const std::vector<BYTE> emptyMask(static_cast<size_t>(maskStride) * static_cast<size_t>(extent), 0);
    SetBitmapBits(mask, static_cast<DWORD>(emptyMask.size()), emptyMask.data());

    ICONINFO iconInfo{};
    iconInfo.fIcon = TRUE;
    iconInfo.hbmMask = mask;
    iconInfo.hbmColor = colour;

    HICON icon = CreateIconIndirect(&iconInfo);

    DeleteObject(colour);
    DeleteObject(mask);

    return icon;
}

}  // namespace di::platform
