#include "core/audio.h"

#define MINIAUDIO_IMPLEMENTATION
#include "deps/miniaudio.h"

#include <stdlib.h>

struct Audio {
  ma_sound sound;
  bool valid;
};

static ma_engine g_audio_engine;
static bool g_audio_ready = false;

static bool audio_ensure(void) {
  if (g_audio_ready)
    return true;
  if (ma_engine_init(NULL, &g_audio_engine) != MA_SUCCESS)
    return false;
  g_audio_ready = true;
  return true;
}

void audio_shutdown(void) {
  if (!g_audio_ready)
    return;
  ma_engine_uninit(&g_audio_engine);
  g_audio_ready = false;
}

Audio *audio_load(const char *path) {
  if (!path || !path[0] || !audio_ensure())
    return NULL;
  Audio *a = (Audio *)calloc(1, sizeof(*a));
  if (!a)
    return NULL;
  if (ma_sound_init_from_file(&g_audio_engine, path, 0, NULL, NULL,
                              &a->sound) != MA_SUCCESS) {
    free(a);
    return NULL;
  }
  a->valid = true;
  return a;
}

void audio_unload(Audio *audio) {
  if (!audio)
    return;
  if (audio->valid) {
    ma_sound_uninit(&audio->sound);
    audio->valid = false;
  }
  free(audio);
}

bool audio_play(Audio *audio) {
  if (!audio || !audio->valid)
    return false;
  return ma_sound_start(&audio->sound) == MA_SUCCESS;
}

bool audio_stop(Audio *audio) {
  if (!audio || !audio->valid)
    return false;
  if (ma_sound_stop(&audio->sound) != MA_SUCCESS)
    return false;
  ma_sound_seek_to_pcm_frame(&audio->sound, 0);
  return true;
}

bool audio_pause(Audio *audio) {
  if (!audio || !audio->valid)
    return false;
  return ma_sound_stop(&audio->sound) == MA_SUCCESS;
}

bool audio_resume(Audio *audio) { return audio_play(audio); }

bool audio_toggle(Audio *audio) {
  if (!audio || !audio->valid)
    return false;
  if (ma_sound_is_playing(&audio->sound))
    return audio_pause(audio);
  return audio_play(audio);
}

bool audio_is_playing(Audio *audio) {
  if (!audio || !audio->valid)
    return false;
  return ma_sound_is_playing(&audio->sound) != MA_FALSE;
}

bool audio_at_end(Audio *audio) {
  if (!audio || !audio->valid)
    return false;
  return ma_sound_at_end(&audio->sound) != MA_FALSE;
}

bool audio_seek(Audio *audio, double seconds) {
  if (!audio || !audio->valid)
    return false;
  if (seconds < 0)
    seconds = 0;
  return ma_sound_seek_to_second(&audio->sound, (float)seconds) == MA_SUCCESS;
}

double audio_cursor(Audio *audio) {
  float cursor = 0.0f;
  if (!audio || !audio->valid)
    return 0.0;
  if (ma_sound_get_cursor_in_seconds(&audio->sound, &cursor) != MA_SUCCESS)
    return 0.0;
  return (double)cursor;
}

double audio_length(Audio *audio) {
  float length = 0.0f;
  if (!audio || !audio->valid)
    return 0.0;
  if (ma_sound_get_length_in_seconds(&audio->sound, &length) != MA_SUCCESS)
    return 0.0;
  return (double)length;
}

bool audio_set_volume(Audio *audio, float volume) {
  if (!audio || !audio->valid)
    return false;
  ma_sound_set_volume(&audio->sound, volume);
  return true;
}

float audio_get_volume(Audio *audio) {
  if (!audio || !audio->valid)
    return 0.0f;
  return ma_sound_get_volume(&audio->sound);
}

bool audio_set_pitch(Audio *audio, float pitch) {
  if (!audio || !audio->valid)
    return false;
  ma_sound_set_pitch(&audio->sound, pitch);
  return true;
}

float audio_get_pitch(Audio *audio) {
  if (!audio || !audio->valid)
    return 1.0f;
  return ma_sound_get_pitch(&audio->sound);
}

bool audio_set_pan(Audio *audio, float pan) {
  if (!audio || !audio->valid)
    return false;
  ma_sound_set_pan(&audio->sound, pan);
  return true;
}

float audio_get_pan(Audio *audio) {
  if (!audio || !audio->valid)
    return 0.0f;
  return ma_sound_get_pan(&audio->sound);
}

bool audio_set_looping(Audio *audio, bool looping) {
  if (!audio || !audio->valid)
    return false;
  ma_sound_set_looping(&audio->sound, looping ? MA_TRUE : MA_FALSE);
  return true;
}

bool audio_is_looping(Audio *audio) {
  if (!audio || !audio->valid)
    return false;
  return ma_sound_is_looping(&audio->sound) != MA_FALSE;
}

bool audio_play_file(const char *path) {
  if (!path || !path[0] || !audio_ensure())
    return false;
  return ma_engine_play_sound(&g_audio_engine, path, NULL) == MA_SUCCESS;
}

bool audio_set_master_volume(float volume) {
  if (!audio_ensure())
    return false;
  return ma_engine_set_volume(&g_audio_engine, volume) == MA_SUCCESS;
}

float audio_get_master_volume(void) {
  if (!audio_ensure())
    return 0.0f;
  return ma_engine_get_volume(&g_audio_engine);
}
