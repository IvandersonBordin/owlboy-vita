// RAM block cache for the audio files (wave banks, music) so that starting a sound does not read the memory card on the game thread.
// Linked with -Wl,--wrap=FAudio_fopen. Nothing here touches the managed heap.
#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
// Same layout as FAudioIOStream in FAudio.h (kept local so that this file needs no FAudio include path).
typedef struct OwlAudioIO {
    void* data;
    size_t (*read)(void* data, void* dst, size_t size, size_t count);
    int64_t (*seek)(void* data, int64_t offset, int whence);
    int (*close)(void* data);
    void* lock;
} OwlAudioIO;

OwlAudioIO* __wrap_FAudio_fopen(const char* path);
OwlAudioIO* __real_FAudio_fopen(const char* path);

// Optional: the thread whose misses count as "game thread" (default: the thread that opens the first file).
void owl_audio_mark_game_thread(void);
// Writes one short text and resets the counters. Returns the length (0 when nothing happened), at most size-1 characters.
int owl_audio_report(char* out, int size);
#ifdef __cplusplus
}
#endif
