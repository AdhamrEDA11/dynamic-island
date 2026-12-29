#include "platform/FileDialog.h"

#include <objbase.h>
#include <shobjidl.h>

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

}  // namespace di::platform
