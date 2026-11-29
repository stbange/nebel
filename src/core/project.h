#ifndef NEBEL_CORE_PROJECT_H
#define NEBEL_CORE_PROJECT_H

#include "core/app_state.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Binary .nebel project save/load (compressed masks, depth edits, layers & params). */
bool nebel_project_encode_mem(const NebelAppState *app, uint8_t **out_buf, size_t *out_len);
bool nebel_project_decode_mem(NebelAppState *app, const uint8_t *buf, size_t len);
bool nebel_project_save_file(const NebelAppState *app, const char *path);
bool nebel_project_load_file(NebelAppState *app, const char *path);

/* Lightweight key=value user preferences (tutorial_dismissed, lang, quality, live_preview). */
bool nebel_prefs_serialize(const NebelAppState *app, char *out_buf, size_t out_cap);
bool nebel_prefs_apply_text(NebelAppState *app, const char *text);
bool nebel_prefs_save_file(const NebelAppState *app, const char *path);
bool nebel_prefs_load_file(NebelAppState *app, const char *path);

#endif /* NEBEL_CORE_PROJECT_H */
