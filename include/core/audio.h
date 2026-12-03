#ifndef SKALD_AUDIO_H
#define SKALD_AUDIO_H

#include <stdbool.h>

typedef struct Audio Audio;

Audio *audio_load(const char *path);
void audio_unload(Audio *audio);
bool audio_play(Audio *audio);
bool audio_stop(Audio *audio);
bool audio_pause(Audio *audio);
bool audio_resume(Audio *audio);
bool audio_toggle(Audio *audio);
bool audio_is_playing(Audio *audio);
bool audio_at_end(Audio *audio);
bool audio_seek(Audio *audio, double seconds);
double audio_cursor(Audio *audio);
double audio_length(Audio *audio);
bool audio_set_volume(Audio *audio, float volume);
float audio_get_volume(Audio *audio);
bool audio_set_pitch(Audio *audio, float pitch);
float audio_get_pitch(Audio *audio);
bool audio_set_pan(Audio *audio, float pan);
float audio_get_pan(Audio *audio);
bool audio_set_looping(Audio *audio, bool looping);
bool audio_is_looping(Audio *audio);
bool audio_play_file(const char *path);
bool audio_set_master_volume(float volume);
float audio_get_master_volume(void);
void audio_shutdown(void);

#endif
