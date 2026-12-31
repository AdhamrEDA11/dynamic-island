#pragma once

#include <cstdint>
#include <vector>

struct IStream;

namespace di::platform {

// Read from the media provider's stream. The returned square is ready for
// direct upload to Direct2D (premultiplied BGRA, two pixels per panel DIP).
std::vector<std::uint8_t> ReadThumbnail(IStream* stream);

}  // namespace di::platform
