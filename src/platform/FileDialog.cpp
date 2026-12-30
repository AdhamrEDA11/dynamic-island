#include "platform/FileDialog.h"

#include <objbase.h>
#include <shobjidl.h>

#include <cstring>
#include <filesystem>
#include <string>

#include "core/Com.h"

namespace di::platform {
namespace {

// What the dialog offers: everything the adhan can decode, and then anything, so
// a user who knows what they are doing is not blocked by the filter.
const COMDLG_FILTERSPEC kSoundFilters[] = {
    {L"Audio files", L"*.mp3;*.wav;*.m4a;*.wma;*.flac;*.aac"},
    {L"All files", L"*.*"},
};

}  // namespace

std::wstring PickSoundFile(HWND owner) {
    Com<IFileOpenDialog> dialog;
    const HRESULT created =
        CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_IFileOpenDialog,
                         reinterpret_cast<void**>(dialog.Put()));
    if (FAILED(created) || !dialog) {
        return {};
    }

    FILEOPENDIALOGOPTIONS options{};
    if (SUCCEEDED(dialog->GetOptions(&options))) {
        // A path, not a virtual folder: the setting is a file the program opens
        // later, from another process' working directory.
        const FILEOPENDIALOGOPTIONS wanted = static_cast<FILEOPENDIALOGOPTIONS>(
            options | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_PATHMUSTEXIST);
        dialog->SetOptions(wanted);
    }
    dialog->SetTitle(L"Choose the adhan sound");
    dialog->SetFileTypes(static_cast<UINT>(ARRAYSIZE(kSoundFilters)), kSoundFilters);
    dialog->SetFileTypeIndex(1);
    dialog->SetOkButtonLabel(L"Use this sound");

    if (FAILED(dialog->Show(owner))) {
        return {};  // cancelled, which is not an error
    }

    Com<IShellItem> item;
    if (FAILED(dialog->GetResult(item.Put())) || !item) {
        return {};
    }

    PWSTR path = nullptr;
    if (FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) || path == nullptr) {
        return {};
    }

    std::wstring chosen(path);
    CoTaskMemFree(path);
    return chosen;
}

bool CopyText(HWND owner, const std::wstring& text) {
    const auto bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!memory) return false;
    bool copied = false;
    if (auto* buffer = GlobalLock(memory)) {
        std::memcpy(buffer, text.c_str(), bytes);
        GlobalUnlock(memory);
        if (OpenClipboard(owner)) {
            copied = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, memory) != nullptr;
            CloseClipboard();
        }
    }
    if (!copied) GlobalFree(memory);
    return copied;
}

std::wstring PasteLine(HWND owner, std::size_t limit) {
    std::wstring text;
    text.reserve(limit);
    if (!OpenClipboard(owner)) return text;
    if (auto handle = GetClipboardData(CF_UNICODETEXT)) {
        const auto length = GlobalSize(handle) / sizeof(wchar_t);
        if (const auto* data = static_cast<const wchar_t*>(GlobalLock(handle))) {
            for (std::size_t i = 0; i < length && i < limit && data[i] >= 32; ++i) {
                if (data[i] != 127 && (data[i] < 0xd800 || data[i] > 0xdfff))
                    text.push_back(data[i]);
            }
            GlobalUnlock(handle);
        }
    }
    CloseClipboard();
    return text;
}

SaveResult SaveCalendar(HWND owner, const std::string& calendar) {
    Com<IFileSaveDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER,
                                IID_IFileSaveDialog, reinterpret_cast<void**>(dialog.Put()))) || !dialog)
        return SaveResult::Failed;
    const COMDLG_FILTERSPEC filter{L"iCalendar", L"*.ics"};
    FILEOPENDIALOGOPTIONS options{};
    if (FAILED(dialog->GetOptions(&options)) ||
        FAILED(dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_STRICTFILETYPES |
                                 FOS_OVERWRITEPROMPT | FOS_PATHMUSTEXIST)) ||
        FAILED(dialog->SetFileTypes(1, &filter)) || FAILED(dialog->SetDefaultExtension(L"ics")))
        return SaveResult::Failed;
    dialog->SetTitle(L"Save this week’s prayer times");
    dialog->SetFileName(L"Prayer times.ics");
    const HRESULT result = dialog->Show(owner);
    if (result == HRESULT_FROM_WIN32(ERROR_CANCELLED)) return SaveResult::Cancelled;
    Com<IShellItem> item;
    PWSTR raw = nullptr;
    if (FAILED(result) || FAILED(dialog->GetResult(item.Put())) || !item ||
        FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &raw)) || !raw) return SaveResult::Failed;
    const std::filesystem::path path(raw);
    CoTaskMemFree(raw);
    if (_wcsicmp(path.extension().c_str(), L".ics") != 0) return SaveResult::Failed;
    // Write to a new sibling so an export error leaves an existing calendar intact.
    auto temp = path;
    temp += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    HANDLE file = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return SaveResult::Failed;
    DWORD written = 0;
    const bool complete = WriteFile(file, calendar.data(), static_cast<DWORD>(calendar.size()),
                                    &written, nullptr) && written == calendar.size() && FlushFileBuffers(file);
    CloseHandle(file);
    if (complete && MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING))
        return SaveResult::Saved;
    DeleteFileW(temp.c_str());
    return SaveResult::Failed;
}

}  // namespace di::platform
