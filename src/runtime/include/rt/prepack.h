// Reader of Data/Textures/Pack-vita.pak (layout: src/vita/prepack.h). The whole file is loaded into one block of memory by a
// background thread, in large chunks, while the game starts; a texture that is asked for earlier waits only for its own bytes.
#pragma once
#include "../../../vita/prepack.h"

namespace rt {
// Starts loading `path`. Logs one line and does nothing more when the file is missing, has the wrong size or version, or the
// memory is refused (on the console: less than 30 MB would stay free). Call once, before the game asks for textures.
void PrepackStart(const char* path);
// Waits for the texture that begins at `start` in Pack-body.pak and has this size. False: use the original pack (the reader
// is off, the picture is not in the file, or the load failed; the reason was logged once). `payload` stays valid for ever.
bool PrepackGet(int32_t start, int32_t width, int32_t height, prepack::Entry* entry, const uint8_t** payload);
// True while the loader thread still reads (for logging); false when it finished or never ran.
bool PrepackLoading();
}  // namespace rt
