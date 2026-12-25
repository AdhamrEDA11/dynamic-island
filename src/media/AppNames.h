#pragma once

#include <string>
#include <string_view>

namespace di::media {

// A human name for the app behind a media session.
//
// Windows identifies a session by the app's user model id, which reads like
// "Spotify.exe" or "Microsoft.ZuneMusic_8wekyb3d8bbwe!Microsoft.ZuneMusic". The
// panel shows this name in the switcher and next to the title, so it has to look
// like a product name and not like an identifier.
//
// Known players are mapped by hand; anything else is tidied up from the id and
// title-cased, which is close enough for an app the island has not met before.
std::wstring FriendlyAppName(std::string_view userModelId);

}  // namespace di::media
