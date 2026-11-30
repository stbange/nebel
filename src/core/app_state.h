#ifndef NEBEL_CORE_APP_STATE_H
#define NEBEL_CORE_APP_STATE_H

#include "core/brush.h"
#include "core/cv_depth.h"
#include "core/fog_layer.h"
#include "core/image.h"
#include "core/touch.h"
#include "core/ui_state.h"
#include "core/undo.h"

#include <stdbool.h>
#include <stdint.h>

#define NEBEL_WORK_MAX_DIM 2048
#define NEBEL_MOBILE_WORK_MAX_DIM 1536
#define NEBEL_AUDIO_QUEUE_MAX 8

typedef enum {
    NEBEL_TIER_DESKTOP = 0,
    NEBEL_TIER_WEB_DESKTOP = 1,
    NEBEL_TIER_WEB_MOBILE = 2
} NebelPlatformTier;

typedef enum {
    NEBEL_QUALITY_FAST = 0,
    NEBEL_QUALITY_STUDIO = 1,
    NEBEL_QUALITY_ULTRA = 2
} NebelQualityPreset;

typedef enum {
    NEBEL_PHASE_MARK = 0,
    NEBEL_PHASE_DEPTH = 1,
    NEBEL_PHASE_FLUID = 2,
    NEBEL_PHASE_RENDERING = 3,
    NEBEL_PHASE_DONE = 4
} NebelRenderPhase;

typedef struct {
    char path[128];
    float gain;
} NebelAudioEvent;

typedef struct {
    char asset_root[256];
    char pref_dir[512];
    char source_path[512];
    char source_stem[128];

    NebelImage orig_img;
    NebelImage work_img;
    NebelImage fog_struct_tex; /* Persistent seamless RGBA fog detail texture (Option B) */
    float sensor_noise;

    float *depth_map;      /* work_img.width * work_img.height */
    float *depth_orig;     /* Clean copy of last AI/classical depth for Reset Depth */
    bool depth_is_neural;
    bool depth_is_hd;
    uint8_t *protect_mask; /* work_img.width * work_img.height */

    NebelFogLayer layers[NEBEL_MAX_LAYERS];
    int layer_count;
    int active_layer;

    NebelTool active_tool;
    NebelBrushParams brush;
    bool auto_depth_brush;
    bool stroke_in_progress;
    bool stroke_alt_erase;
    float last_stroke_x, last_stroke_y;
    float grad_x0, grad_y0, grad_x1, grad_y1;
    bool grad_dragging;
    uint8_t *stroke_backup;   /* Restored if multi-touch cancels a tentative stroke */
    uint8_t *stroke_envelope; /* Per-stroke MAX falloff envelope so soft edges never harden */

    float zoom;
    float pan_x, pan_y;
    bool split_enabled;
    float split_pos; /* [0, 1] */
    bool show_before;
    bool show_depth;
    bool show_mask_overlay;
    bool show_paintable_zone;

    /* 3-Tier hardware & Mark -> Render / Live Preview progressive state machine */
    NebelPlatformTier platform_tier;
    NebelQualityPreset quality;
    NebelRenderPhase render_phase;
    bool live_preview;
    bool live_draft_active;
    bool render_dirty;
    float render_progress; /* [0, 1] */
    int render_samples_done;
    int render_samples_total;
    bool depth_job_running;
    bool export_busy;
    float export_progress;
    bool tutorial_dismissed;
    char gpu_backend[64];
    char lang[8];

    NebelUndoStack undo;
    NebelTouchState touch;
    NebelUiState ui;

    bool muted;
    NebelAudioEvent audio_queue[NEBEL_AUDIO_QUEUE_MAX];
    int audio_queue_count;

    /* Requests queued by Lua for platform host */
    bool req_open_dialog;
    bool req_export_png;
    bool req_export_jpg;
    bool req_export_png16;
    bool req_export_tiff16;
    bool req_export_fog_png16;
    bool req_save_project;
    bool req_open_project;
    bool req_export_presets;
    bool req_import_presets;
    char *preset_export_text;
    char *preset_import_text;
    int req_jpg_quality;
    bool req_auto_depth;
    bool req_hd_depth;
    bool req_reload_scripts;
    bool req_save_prefs;
    char req_open_url[256];

    bool dirty_photo_gpu;
    bool dirty_masks_gpu;
    bool dirty_depth_gpu;
    bool dirty_fluid_gpu;
    char status_msg[128];
    char status_key[48];
    char toast_msg[128];
    uint64_t toast_until_ms;
    uint64_t brush_hud_until_ms;
} NebelAppState;

void nebel_app_init(NebelAppState *app, const char *asset_root);
void nebel_app_free(NebelAppState *app);

void nebel_app_set_platform_tier(NebelAppState *app, NebelPlatformTier tier);
void nebel_app_set_quality(NebelAppState *app, NebelQualityPreset quality);
void nebel_app_set_lang(NebelAppState *app, const char *lang);
void nebel_app_set_gpu_backend(NebelAppState *app, const char *backend);
void nebel_app_set_source_name(NebelAppState *app, const char *path_or_name);
void nebel_app_get_render_budget(const NebelAppState *app,
                                 int *out_samples, int *out_slices,
                                 int *out_shadow_steps, int *out_fluid_steps,
                                 int *out_tile_grid);

void nebel_app_render_start(NebelAppState *app);
void nebel_app_render_cancel(NebelAppState *app);
void nebel_app_mark_dirty(NebelAppState *app);
bool nebel_app_has_any_mask(const NebelAppState *app);

bool nebel_app_load_image(NebelAppState *app, const NebelImage *img);
bool nebel_app_load_image_file(NebelAppState *app, const char *path);
bool nebel_app_load_image_mem(NebelAppState *app, const uint8_t *bytes, size_t len);

int nebel_app_add_layer(NebelAppState *app, const char *name);
int nebel_app_duplicate_layer(NebelAppState *app, int index);
bool nebel_app_remove_layer(NebelAppState *app, int index);
bool nebel_app_select_layer(NebelAppState *app, int index);
bool nebel_app_set_layer_param(NebelAppState *app, int index, const char *key, float value);
bool nebel_app_get_layer_param(const NebelAppState *app, int index, const char *key, float *out_val);
bool nebel_app_clear_layer_mask(NebelAppState *app, int index);
bool nebel_app_fill_layer_mask(NebelAppState *app, int index);
bool nebel_app_clear_protect(NebelAppState *app);

/* Canvas coordinate transform between viewport pixels and normalized photo [0, 1]. */
void nebel_app_canvas_rect(const NebelAppState *app, int vw, int vh,
                           float *out_x, float *out_y, float *out_w, float *out_h);
bool nebel_app_screen_to_photo(const NebelAppState *app, int vw, int vh,
                               float sx, float sy, float *out_u, float *out_v);
void nebel_app_zoom_at(NebelAppState *app, int vw, int vh, float sx, float sy, float factor);
void nebel_app_zoom_100(NebelAppState *app, int vw, int vh);

void nebel_app_stroke_begin_ex(NebelAppState *app, float u, float v, bool alt_erase);
void nebel_app_stroke_begin(NebelAppState *app, float u, float v);
void nebel_app_stroke_move(NebelAppState *app, float u, float v);
void nebel_app_stroke_end(NebelAppState *app);
void nebel_app_stroke_cancel(NebelAppState *app);

void nebel_app_push_undo(NebelAppState *app);
bool nebel_app_undo(NebelAppState *app);
bool nebel_app_redo(NebelAppState *app);

bool nebel_app_compute_classical_depth(NebelAppState *app);
bool nebel_app_set_external_depth(NebelAppState *app, const float *raw_depth, int w, int h);
bool nebel_app_set_external_depth_fused(NebelAppState *app,
                                        const float *global_depth, int gw, int gh,
                                        const NebelDepthTile *tiles, int tile_count);
bool nebel_app_reset_depth(NebelAppState *app);
float nebel_app_depth_at(const NebelAppState *app, float u, float v);
void nebel_app_sample_airlight(NebelAppState *app, float u, float v);

void nebel_app_handle_gesture(NebelAppState *app, int vw, int vh, NebelGestureAction act);
void nebel_app_queue_audio(NebelAppState *app, const char *rel_path, float gain);
void nebel_app_set_status(NebelAppState *app, const char *msg);
void nebel_app_set_status_key(NebelAppState *app, const char *key, const char *fallback);
void nebel_app_set_toast(NebelAppState *app, const char *msg, uint64_t duration_ms);

/* Full-resolution linear-light CPU export (matches GPU shader physics). */
bool nebel_app_render_full(const NebelAppState *app, NebelImage *out);
bool nebel_app_render_fog_only(const NebelAppState *app, NebelImage *out);
bool nebel_app_export_png(const NebelAppState *app, const char *path);
bool nebel_app_export_jpg(const NebelAppState *app, const char *path, int quality);
bool nebel_app_export_png16(const NebelAppState *app, const char *path);
bool nebel_app_export_tiff16(const NebelAppState *app, const char *path);
bool nebel_app_export_fog_png16(const NebelAppState *app, const char *path);

#endif /* NEBEL_CORE_APP_STATE_H */
