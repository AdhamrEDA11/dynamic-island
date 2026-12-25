// Renders the island off-screen and writes PNG previews.
//
// The point of this tool is honesty: it builds the same ui::Renderer the
// application builds, draws the same ui::ComputeIslandLayout, and draws into an
// off-screen Direct2D target instead of the layered window's. Every pixel in a
// preview comes from the shipping drawing code, so a preview cannot drift away
// from what the widget actually paints.
//
// Usage: DynamicIslandPreview [output-directory]

#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <objbase.h>
#include <wincodec.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "core/Com.h"
#include "ui/Layout.h"
#include "ui/Renderer.h"
#include "ui/Theme.h"

namespace {

struct PreviewCase {
    const wchar_t* name;
    float progress;  // 0 collapsed, 1 expanded
    float scale;     // 1.0 is 100% DPI, 1.5 is 150%
};

constexpr PreviewCase kCases[] = {
    {L"pill-100", 0.0f, 1.0f},
    {L"panel-100", 1.0f, 1.0f},
    {L"opening-100", 0.55f, 1.0f},
    {L"pill-150", 0.0f, 1.5f},
    {L"panel-150", 1.0f, 1.5f},
};

// Room around the island in the composed previews, in pixels, so the shadow is
// visible against something other than the image edge.
constexpr int kCompositeMargin = 56;

std::wstring Join(const std::wstring& directory, const std::wstring& name) {
    if (directory.empty()) {
        return name;
    }
    if (directory.back() == L'\\' || directory.back() == L'/') {
        return directory + name;
    }
    return directory + L"\\" + name;
}

bool EncodePng(IWICImagingFactory* imaging, IWICBitmapSource* source, const std::wstring& path) {
    di::Com<IWICStream> stream;
    if (FAILED(imaging->CreateStream(stream.Put())) ||
        FAILED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE))) {
        std::fwprintf(stderr, L"cannot open %ls for writing\n", path.c_str());
        return false;
    }

    di::Com<IWICBitmapEncoder> encoder;
    if (FAILED(imaging->CreateEncoder(GUID_ContainerFormatPng, nullptr, encoder.Put())) ||
        FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache))) {
        std::fwprintf(stderr, L"cannot start the PNG encoder for %ls\n", path.c_str());
        return false;
    }

    di::Com<IWICBitmapFrameEncode> frame;
    di::Com<IPropertyBag2> properties;
    if (FAILED(encoder->CreateNewFrame(frame.Put(), properties.Put())) ||
        FAILED(frame->Initialize(properties.Get()))) {
        return false;
    }

    UINT width = 0;
    UINT height = 0;
    if (FAILED(source->GetSize(&width, &height))) {
        return false;
    }
    if (FAILED(frame->SetSize(width, height))) {
        return false;
    }

    WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
    if (FAILED(frame->SetPixelFormat(&format))) {
        return false;
    }
    if (FAILED(frame->WriteSource(source, nullptr)) || FAILED(frame->Commit())) {
        return false;
    }

    return SUCCEEDED(encoder->Commit());
}

// PNG stores straight alpha, so premultiplied pixels have to be converted first
// or semi-transparent edges come out too dark.
bool SavePng(IWICImagingFactory* imaging, IWICBitmap* bitmap, const std::wstring& path) {
    di::Com<IWICFormatConverter> converter;
    if (FAILED(imaging->CreateFormatConverter(converter.Put())) ||
        FAILED(converter->Initialize(bitmap, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone,
                                     nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
        return false;
    }
    return EncodePng(imaging, converter.Get(), path);
}

// A neutral wallpaper to judge the island against: a dark blue-grey gradient with
// one soft light, close to what a real desktop looks like behind it.
void FillWallpaper(BYTE* pixels, int width, int height, int stride) {
    for (int y = 0; y < height; ++y) {
        const float vertical = (height > 1) ? static_cast<float>(y) / static_cast<float>(height - 1) : 0.0f;
        for (int x = 0; x < width; ++x) {
            const float horizontal =
                (width > 1) ? static_cast<float>(x) / static_cast<float>(width - 1) : 0.0f;

            float r = 0.121f + (0.043f - 0.121f) * vertical;
            float g = 0.176f + (0.063f - 0.176f) * vertical;
            float b = 0.243f + (0.086f - 0.243f) * vertical;

            // Soft light near the upper left, like a window in the room.
            const float dx = horizontal - 0.24f;
            const float dy = vertical - 0.08f;
            const float glow = std::max(0.0f, 1.0f - std::sqrt(dx * dx + dy * dy) * 1.9f);
            const float light = glow * glow * 0.16f;
            r += light;
            g += light * 0.98f;
            b += light * 0.92f;

            const auto quantise = [](float value) {
                return static_cast<BYTE>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f));
            };

            BYTE* pixel = pixels + static_cast<size_t>(y) * static_cast<size_t>(stride) +
                          static_cast<size_t>(x) * 4u;
            pixel[0] = quantise(b);
            pixel[1] = quantise(g);
            pixel[2] = quantise(r);
            pixel[3] = 255;
        }
    }
}

// Places the island's own pixels over the wallpaper. Both sides are
// premultiplied, so a single source-over blend is exact: out = src + dst * (1-a).
bool WriteComposite(IWICImagingFactory* imaging, IWICBitmap* island, const std::wstring& path) {
    UINT islandWidth = 0;
    UINT islandHeight = 0;
    if (FAILED(island->GetSize(&islandWidth, &islandHeight))) {
        return false;
    }

    const int width = static_cast<int>(islandWidth) + 2 * kCompositeMargin;
    const int height = static_cast<int>(islandHeight) + 2 * kCompositeMargin;

    di::Com<IWICBitmap> canvas;
    if (FAILED(imaging->CreateBitmap(static_cast<UINT>(width), static_cast<UINT>(height),
                                     GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad,
                                     canvas.Put()))) {
        return false;
    }

    {
        WICRect area{0, 0, width, height};
        di::Com<IWICBitmapLock> lock;
        if (FAILED(canvas->Lock(&area, WICBitmapLockWrite, lock.Put()))) {
            return false;
        }

        UINT stride = 0;
        UINT size = 0;
        BYTE* pixels = nullptr;
        if (FAILED(lock->GetStride(&stride)) || FAILED(lock->GetDataPointer(&size, &pixels))) {
            return false;
        }
        FillWallpaper(pixels, width, height, static_cast<int>(stride));

        WICRect islandArea{0, 0, static_cast<int>(islandWidth), static_cast<int>(islandHeight)};
        di::Com<IWICBitmapLock> sourceLock;
        if (SUCCEEDED(island->Lock(&islandArea, WICBitmapLockRead, sourceLock.Put()))) {
            UINT sourceStride = 0;
            UINT sourceSize = 0;
            BYTE* source = nullptr;
            if (SUCCEEDED(sourceLock->GetStride(&sourceStride)) &&
                SUCCEEDED(sourceLock->GetDataPointer(&sourceSize, &source))) {
                for (UINT y = 0; y < islandHeight; ++y) {
                    const BYTE* from = source + static_cast<size_t>(y) * sourceStride;
                    BYTE* to = pixels + static_cast<size_t>(y + kCompositeMargin) * stride +
                               static_cast<size_t>(kCompositeMargin) * 4u;
                    for (UINT x = 0; x < islandWidth; ++x) {
                        const unsigned int alpha = from[static_cast<size_t>(x) * 4u + 3u];
                        const unsigned int inverse = 255u - alpha;
                        for (int channel = 0; channel < 3; ++channel) {
                            const unsigned int over =
                                static_cast<unsigned int>(from[static_cast<size_t>(x) * 4u +
                                                               static_cast<size_t>(channel)]) +
                                static_cast<unsigned int>(
                                    to[static_cast<size_t>(x) * 4u + static_cast<size_t>(channel)]) *
                                    inverse / 255u;
                            to[static_cast<size_t>(x) * 4u + static_cast<size_t>(channel)] =
                                static_cast<BYTE>(std::min(over, 255u));
                        }
                        to[static_cast<size_t>(x) * 4u + 3u] = 255;
                    }
                }
            }
        }
    }

    return SavePng(imaging, canvas.Get(), path);
}

// Renders one case into a fresh bitmap and writes both the transparent image and
// the composed one.
bool RenderCase(IWICImagingFactory* imaging, di::ui::Renderer& renderer,
                const di::ui::Metrics& metrics, const di::ui::Theme& theme,
                const PreviewCase& preview, const std::wstring& directory) {
    const float scale = preview.scale;
    const unsigned int dpi = static_cast<unsigned int>(std::lround(96.0f * scale));

    const int pixelWidth =
        std::max(1, static_cast<int>(std::lround(di::ui::WindowDipWidth(metrics, preview.progress) * scale)));
    const int pixelHeight =
        std::max(1, static_cast<int>(std::lround(di::ui::WindowDipHeight(metrics, preview.progress) * scale)));

    di::Com<IWICBitmap> bitmap;
    if (FAILED(imaging->CreateBitmap(static_cast<UINT>(pixelWidth), static_cast<UINT>(pixelHeight),
                                     GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad,
                                     bitmap.Put()))) {
        return false;
    }

    const D2D1_RENDER_TARGET_PROPERTIES properties = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_SOFTWARE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        static_cast<float>(dpi), static_cast<float>(dpi));

    di::Com<ID2D1RenderTarget> target;
    if (FAILED(renderer.Factory()->CreateWicBitmapRenderTarget(bitmap.Get(), properties,
                                                              target.Put()))) {
        return false;
    }

    di::ui::Frame frame;
    frame.layout = di::ui::ComputeIslandLayout(metrics, preview.progress);
    frame.theme = theme;
    frame.hovered = preview.progress > 0.99f;

    target->BeginDraw();
    const bool drew = renderer.Draw(target.Get(), frame);
    const HRESULT end = target->EndDraw();
    if (!drew || FAILED(end)) {
        std::fwprintf(stderr, L"drawing %ls failed (0x%08lX)\n", preview.name,
                      static_cast<unsigned long>(end));
        return false;
    }

    const std::wstring base = Join(directory, std::wstring(L"preview-") + preview.name);
    if (!SavePng(imaging, bitmap.Get(), base + L"-alpha.png")) {
        return false;
    }
    if (!WriteComposite(imaging, bitmap.Get(), base + L".png")) {
        return false;
    }

    std::wprintf(L"%ls: %dx%d pixels at %u DPI (%.0f%%)\n", preview.name, pixelWidth, pixelHeight,
                 dpi, scale * 100.0f);
    return true;
}

}  // namespace

int wmain(int argumentCount, wchar_t** arguments) {
    const std::wstring directory = argumentCount > 1 ? arguments[1] : L".";

    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    if (FAILED(com)) {
        std::fwprintf(stderr, L"COM could not be started\n");
        return 1;
    }

    int exitCode = 0;
    {
        di::Com<IWICImagingFactory> imaging;
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                    IID_IWICImagingFactory,
                                    reinterpret_cast<void**>(imaging.Put())))) {
            std::fwprintf(stderr, L"the Windows Imaging Component could not be started\n");
            CoUninitialize();
            return 1;
        }

        di::ui::Renderer renderer;
        if (!renderer.Initialize()) {
            std::fwprintf(stderr, L"Direct2D or DirectWrite could not be started\n");
            CoUninitialize();
            return 1;
        }

        std::wprintf(L"font family: %ls\n", renderer.FontFamily().c_str());

        const di::config::Settings defaults = di::config::Defaults();
        const di::ui::Metrics metrics = di::ui::MetricsFromSettings(defaults);
        const di::ui::Theme theme = di::ui::ThemeForSystem();

        for (const PreviewCase& preview : kCases) {
            if (!RenderCase(imaging.Get(), renderer, metrics, theme, preview, directory)) {
                exitCode = 1;
            }
        }
    }

    CoUninitialize();
    return exitCode;
}
