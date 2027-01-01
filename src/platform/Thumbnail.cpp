#include "platform/Thumbnail.h"

#include <windows.h>
#include <wincodec.h>

#include <algorithm>

#include "core/Com.h"
#include "media/ArtworkCache.h"

namespace di::platform {

std::vector<std::uint8_t> ReadThumbnail(IStream* stream) {
    Com<IWICImagingFactory> factory;
    Com<IWICBitmapDecoder> decoder;
    Com<IWICBitmapFrameDecode> frame;
    UINT width = 0, height = 0;
    if (!stream || FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                           IID_IWICImagingFactory,
                                           reinterpret_cast<void**>(factory.Put()))) ||
        FAILED(factory->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnDemand,
                                                 decoder.Put())) ||
        FAILED(decoder->GetFrame(0, frame.Put())) || FAILED(frame->GetSize(&width, &height)) ||
        !width || !height || width > 8192 || height > 8192 ||
        static_cast<unsigned long long>(width) * height > 16u * 1024u * 1024u) {
        return {};
    }

    // Crop before scaling so a very wide or tall cover cannot dictate the
    // intermediate image size. Pull only the final pixels from the WIC chain.
    constexpr UINT edge = media::ArtworkCache::kThumbnailEdge;
    const UINT side = std::min(width, height);
    WICRect square{static_cast<INT>((width-side)/2), static_cast<INT>((height-side)/2),
                   static_cast<INT>(side), static_cast<INT>(side)};
    Com<IWICBitmapClipper> clip;
    Com<IWICBitmapScaler> scale;
    Com<IWICFormatConverter> pixels;
    if (FAILED(factory->CreateBitmapClipper(clip.Put())) ||
        FAILED(clip->Initialize(frame.Get(), &square)) ||
        FAILED(factory->CreateBitmapScaler(scale.Put())) ||
        FAILED(scale->Initialize(clip.Get(), edge, edge, WICBitmapInterpolationModeLinear)) ||
        FAILED(factory->CreateFormatConverter(pixels.Put())) ||
        FAILED(pixels->Initialize(scale.Get(), GUID_WICPixelFormat32bppPBGRA,
                                  WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
        return {};
    }
    std::vector<std::uint8_t> result(edge * edge * 4u);
    if (FAILED(pixels->CopyPixels(nullptr, edge * 4u, static_cast<UINT>(result.size()), result.data()))) {
        return {};
    }
    return result;
}

}  // namespace di::platform
