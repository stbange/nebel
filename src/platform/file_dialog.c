#include "platform/file_dialog.h"
#include "core/project.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void make_default_name(const NebelAppState *app, const char *suffix, char *out, size_t cap) {
    const char *stem = (app && app->source_stem[0]) ? app->source_stem : "nebel_photo";
    snprintf(out, cap, "%s%s", stem, suffix);
}

#if defined(__EMSCRIPTEN__)
#include <emscripten.h>

static NebelAppState *g_web_app = NULL;

EM_JS(void, nebel_js_open_file, (void), {
    if (window.nebelWebOpenFile) window.nebelWebOpenFile();
});

EM_JS(void, nebel_js_download_file, (const uint8_t *ptr, int len, const char *name, const char *mime), {
    if (window.nebelWebDownloadFile) {
        window.nebelWebDownloadFile(ptr, len, UTF8ToString(name), UTF8ToString(mime));
    }
});

static bool is_preset_text(const uint8_t *bytes, int len) {
    return bytes && len >= 14 && memcmp(bytes, "# NEBEL_PRESET", 14) == 0;
}

EMSCRIPTEN_KEEPALIVE
void nebel_web_on_file_loaded(const uint8_t *bytes, int len) {
    if (!g_web_app || !bytes || len <= 0) return;
    if (len >= 4 && bytes[0] == 'N' && bytes[1] == 'B' && bytes[2] == 'E' && bytes[3] == 'L') {
        if (nebel_project_decode_mem(g_web_app, bytes, (size_t)len)) {
            nebel_app_set_status_key(g_web_app, "status_proj_loaded", "Project loaded");
        } else {
            nebel_app_set_status_key(g_web_app, "status_load_failed", "Failed to load project");
        }
        return;
    }
    if (is_preset_text(bytes, len) && len <= 262144) {
        char *copy = (char *)malloc((size_t)len + 1u);
        if (copy) {
            memcpy(copy, bytes, (size_t)len);
            copy[len] = '\0';
            free(g_web_app->preset_import_text);
            g_web_app->preset_import_text = copy;
            nebel_app_set_status_key(g_web_app, "status_preset_imported", "Imported custom presets");
        }
        return;
    }
    nebel_app_load_image_mem(g_web_app, bytes, (size_t)len);
}

void nebel_file_dialog_init(NebelAppState *app) {
    g_web_app = app;
}

void nebel_file_dialog_poll(NebelAppState *app, SDL_Window *window, NebelRenderer *renderer) {
    (void)window;
    (void)renderer;
    if (!app) return;
    if (app->req_open_dialog || app->req_open_project || app->req_import_presets) {
        app->req_open_dialog = false;
        app->req_open_project = false;
        app->req_import_presets = false;
        nebel_js_open_file();
    }
    char fname[192];
    if (app->req_export_presets) {
        app->req_export_presets = false;
        if (app->preset_export_text && app->preset_export_text[0]) {
            size_t len = strlen(app->preset_export_text);
            nebel_js_download_file((const uint8_t *)app->preset_export_text, (int)len,
                                   "nebel_presets.nebelpreset", "text/plain;charset=utf-8");
            nebel_app_queue_audio(app, "assets/sounds/ui_click.wav", 0.45f);
            nebel_app_set_status_key(app, "status_preset_exported", "Saved presets file (.nebelpreset)");
        }
        free(app->preset_export_text);
        app->preset_export_text = NULL;
    }
    if (app->req_save_project) {
        app->req_save_project = false;
        uint8_t *buf = NULL; size_t len = 0;
        if (nebel_project_encode_mem(app, &buf, &len)) {
            make_default_name(app, ".nebel", fname, sizeof(fname));
            nebel_js_download_file(buf, (int)len, fname, "application/octet-stream");
            nebel_app_queue_audio(app, "assets/sounds/ui_click.wav", 0.45f);
            nebel_app_set_status_key(app, "status_proj_saved", "Project saved");
        } else {
            nebel_app_set_status_key(app, "status_export_failed", "Save failed");
        }
        free(buf);
    }
    if (app->req_export_png) {
        app->req_export_png = false;
        NebelImage out = {0}; uint8_t *buf = NULL; size_t len = 0;
        bool ok = nebel_app_render_full(app, &out) && nebel_image_encode_png_mem(&out, &buf, &len);
        nebel_image_free(&out);
        if (ok) {
            make_default_name(app, "_nebel.png", fname, sizeof(fname));
            nebel_js_download_file(buf, (int)len, fname, "image/png");
            nebel_app_queue_audio(app, "assets/sounds/export_shutter.wav", 0.55f);
            nebel_app_set_status_key(app, "status_export_ok", "Exported PNG");
        } else {
            nebel_app_set_status_key(app, "status_export_failed", "PNG export failed");
        }
        free(buf);
    }
    if (app->req_export_jpg) {
        app->req_export_jpg = false;
        NebelImage out = {0}; uint8_t *buf = NULL; size_t len = 0;
        bool ok = nebel_app_render_full(app, &out) &&
                  nebel_image_encode_jpg_mem(&out, app->req_jpg_quality, &buf, &len);
        nebel_image_free(&out);
        if (ok) {
            make_default_name(app, "_nebel.jpg", fname, sizeof(fname));
            nebel_js_download_file(buf, (int)len, fname, "image/jpeg");
            nebel_app_queue_audio(app, "assets/sounds/export_shutter.wav", 0.55f);
            nebel_app_set_status_key(app, "status_export_ok", "Exported JPEG");
        } else {
            nebel_app_set_status_key(app, "status_export_failed", "JPEG export failed");
        }
        free(buf);
    }
    if (app->req_export_png16) {
        app->req_export_png16 = false;
        NebelImage out = {0}; uint8_t *buf = NULL; size_t len = 0;
        bool ok = nebel_app_render_full(app, &out) && nebel_image_encode_png16_mem(&out, &buf, &len);
        nebel_image_free(&out);
        if (ok) {
            make_default_name(app, "_nebel_16bit.png", fname, sizeof(fname));
            nebel_js_download_file(buf, (int)len, fname, "image/png");
            nebel_app_queue_audio(app, "assets/sounds/export_shutter.wav", 0.55f);
            nebel_app_set_status_key(app, "status_export_ok", "Exported 16-bit PNG");
        } else {
            nebel_app_set_status_key(app, "status_export_failed", "16-bit PNG export failed");
        }
        free(buf);
    }
    if (app->req_export_fog_png16) {
        app->req_export_fog_png16 = false;
        NebelImage out = {0}; uint8_t *buf = NULL; size_t len = 0;
        bool ok = nebel_app_render_fog_only(app, &out) && nebel_image_encode_png16_mem(&out, &buf, &len);
        nebel_image_free(&out);
        if (ok) {
            make_default_name(app, "_fog_only_16bit.png", fname, sizeof(fname));
            nebel_js_download_file(buf, (int)len, fname, "image/png");
            nebel_app_queue_audio(app, "assets/sounds/export_shutter.wav", 0.55f);
            nebel_app_set_status_key(app, "status_export_ok", "Exported Fog Layer PNG16");
        } else {
            nebel_app_set_status_key(app, "status_export_failed", "Fog Layer export failed");
        }
        free(buf);
    }
    if (app->req_export_tiff16) {
        app->req_export_tiff16 = false;
        NebelImage out = {0}; uint8_t *buf = NULL; size_t len = 0;
        bool ok = nebel_app_render_full(app, &out) && nebel_image_encode_tiff16_mem(&out, &buf, &len);
        nebel_image_free(&out);
        if (ok) {
            make_default_name(app, "_nebel_16bit.tiff", fname, sizeof(fname));
            nebel_js_download_file(buf, (int)len, fname, "image/tiff");
            nebel_app_queue_audio(app, "assets/sounds/export_shutter.wav", 0.55f);
            nebel_app_set_status_key(app, "status_export_ok", "Exported 16-bit TIFF");
        } else {
            nebel_app_set_status_key(app, "status_export_failed", "16-bit TIFF export failed");
        }
        free(buf);
    }
}

#else

static SDL_Mutex *g_dlg_mutex = NULL;
static char g_pending_open[512] = {0};
static char g_pending_open_proj[512] = {0};
static char g_pending_save_proj[512] = {0};
static char g_pending_save_png[512] = {0};
static char g_pending_save_jpg[512] = {0};
static char g_pending_save_png16[512] = {0};
static char g_pending_save_fog_png16[512] = {0};
static char g_pending_save_tiff16[512] = {0};
static char g_pending_import_presets[512] = {0};
static char g_pending_export_presets[512] = {0};

static bool load_preset_file_into_app(NebelAppState *app, const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return false; }
    long sz = ftell(f);
    if (sz <= 0 || sz > 262144L) { fclose(f); return false; }
    rewind(f);
    char *buf = (char *)malloc((size_t)sz + 1u);
    if (!buf) { fclose(f); return false; }
    size_t got = fread(buf, 1u, (size_t)sz, f);
    fclose(f);
    buf[got] = '\0';
    free(app->preset_import_text);
    app->preset_import_text = buf;
    return true;
}

static void store_pending(char dst[512], const char *const *filelist) {
    if (!filelist || !filelist[0]) return;
    SDL_LockMutex(g_dlg_mutex);
    snprintf(dst, 512, "%s", filelist[0]);
    SDL_UnlockMutex(g_dlg_mutex);
}

static void SDLCALL on_open_cb(void *u, const char *const *fl, int f) { (void)u; (void)f; store_pending(g_pending_open, fl); }
static void SDLCALL on_open_proj_cb(void *u, const char *const *fl, int f) { (void)u; (void)f; store_pending(g_pending_open_proj, fl); }
static void SDLCALL on_save_proj_cb(void *u, const char *const *fl, int f) { (void)u; (void)f; store_pending(g_pending_save_proj, fl); }
static void SDLCALL on_import_presets_cb(void *u, const char *const *fl, int f) { (void)u; (void)f; store_pending(g_pending_import_presets, fl); }
static void SDLCALL on_export_presets_cb(void *u, const char *const *fl, int f) { (void)u; (void)f; store_pending(g_pending_export_presets, fl); }
static void SDLCALL on_save_png_cb(void *u, const char *const *fl, int f) { (void)u; (void)f; store_pending(g_pending_save_png, fl); }
static void SDLCALL on_save_jpg_cb(void *u, const char *const *fl, int f) { (void)u; (void)f; store_pending(g_pending_save_jpg, fl); }
static void SDLCALL on_save_png16_cb(void *u, const char *const *fl, int f) { (void)u; (void)f; store_pending(g_pending_save_png16, fl); }
static void SDLCALL on_save_fog_png16_cb(void *u, const char *const *fl, int f) { (void)u; (void)f; store_pending(g_pending_save_fog_png16, fl); }
static void SDLCALL on_save_tiff16_cb(void *u, const char *const *fl, int f) { (void)u; (void)f; store_pending(g_pending_save_tiff16, fl); }

static bool take_pending(char src[512], char out[512]) {
    out[0] = '\0';
    SDL_LockMutex(g_dlg_mutex);
    if (src[0]) {
        snprintf(out, 512, "%s", src);
        src[0] = '\0';
    }
    SDL_UnlockMutex(g_dlg_mutex);
    return out[0] != '\0';
}

void nebel_file_dialog_init(NebelAppState *app) {
    (void)app;
    if (!g_dlg_mutex) g_dlg_mutex = SDL_CreateMutex();
}

void nebel_file_dialog_poll(NebelAppState *app, SDL_Window *window, NebelRenderer *renderer) {
    if (!app || !g_dlg_mutex) return;
    char def_name[192];

    if (app->req_open_dialog) {
        app->req_open_dialog = false;
        static const SDL_DialogFileFilter filters[] = {
            { "Photos (TIFF, PNG, JPEG)", "tif;tiff;png;jpg;jpeg" },
            { "Nebel Project (.nebel)", "nebel" },
            { "Nebel Presets (.nebelpreset)", "nebelpreset" }
        };
        SDL_ShowOpenFileDialog(on_open_cb, NULL, window, filters, 3, NULL, false);
    }
    if (app->req_open_project) {
        app->req_open_project = false;
        static const SDL_DialogFileFilter filters[] = { { "Nebel Project", "nebel" } };
        SDL_ShowOpenFileDialog(on_open_proj_cb, NULL, window, filters, 1, NULL, false);
    }
    if (app->req_save_project) {
        app->req_save_project = false;
        make_default_name(app, ".nebel", def_name, sizeof(def_name));
        static const SDL_DialogFileFilter filters[] = { { "Nebel Project", "nebel" } };
        SDL_ShowSaveFileDialog(on_save_proj_cb, NULL, window, filters, 1, def_name);
    }
    if (app->req_import_presets) {
        app->req_import_presets = false;
        static const SDL_DialogFileFilter filters[] = { { "Nebel Presets (.nebelpreset)", "nebelpreset;txt" } };
        SDL_ShowOpenFileDialog(on_import_presets_cb, NULL, window, filters, 1, NULL, false);
    }
    if (app->req_export_presets) {
        app->req_export_presets = false;
        static const SDL_DialogFileFilter filters[] = { { "Nebel Presets (.nebelpreset)", "nebelpreset" } };
        SDL_ShowSaveFileDialog(on_export_presets_cb, NULL, window, filters, 1, "nebel_presets.nebelpreset");
    }
    if (app->req_export_png) {
        app->req_export_png = false;
        make_default_name(app, "_nebel.png", def_name, sizeof(def_name));
        static const SDL_DialogFileFilter filters[] = { { "PNG Image", "png" } };
        SDL_ShowSaveFileDialog(on_save_png_cb, NULL, window, filters, 1, def_name);
    }
    if (app->req_export_jpg) {
        app->req_export_jpg = false;
        make_default_name(app, "_nebel.jpg", def_name, sizeof(def_name));
        static const SDL_DialogFileFilter filters[] = { { "JPEG Image", "jpg;jpeg" } };
        SDL_ShowSaveFileDialog(on_save_jpg_cb, NULL, window, filters, 1, def_name);
    }
    if (app->req_export_png16) {
        app->req_export_png16 = false;
        make_default_name(app, "_nebel_16bit.png", def_name, sizeof(def_name));
        static const SDL_DialogFileFilter filters[] = { { "16-bit PNG Image", "png" } };
        SDL_ShowSaveFileDialog(on_save_png16_cb, NULL, window, filters, 1, def_name);
    }
    if (app->req_export_fog_png16) {
        app->req_export_fog_png16 = false;
        make_default_name(app, "_fog_only_16bit.png", def_name, sizeof(def_name));
        static const SDL_DialogFileFilter filters[] = { { "16-bit Transparent Fog PNG", "png" } };
        SDL_ShowSaveFileDialog(on_save_fog_png16_cb, NULL, window, filters, 1, def_name);
    }
    if (app->req_export_tiff16) {
        app->req_export_tiff16 = false;
        make_default_name(app, "_nebel_16bit.tiff", def_name, sizeof(def_name));
        static const SDL_DialogFileFilter filters[] = { { "16-bit TIFF Image", "tiff;tif" } };
        SDL_ShowSaveFileDialog(on_save_tiff16_cb, NULL, window, filters, 1, def_name);
    }

    char path[512];
    if (take_pending(g_pending_open, path)) {
        const char *ext = strrchr(path, '.');
        if (ext && strcmp(ext, ".nebel") == 0) {
            if (nebel_project_load_file(app, path)) {
                nebel_app_set_status_key(app, "status_proj_loaded", "Project loaded");
            } else {
                nebel_app_set_status_key(app, "status_load_failed", "Failed to load project");
            }
        } else if (ext && strcmp(ext, ".nebelpreset") == 0) {
            if (load_preset_file_into_app(app, path)) {
                nebel_app_set_status_key(app, "status_preset_imported", "Imported custom presets");
            } else {
                nebel_app_set_status_key(app, "status_load_failed", "Failed to load presets");
            }
        } else {
            nebel_app_load_image_file(app, path);
        }
    }
    if (take_pending(g_pending_import_presets, path)) {
        if (load_preset_file_into_app(app, path)) {
            nebel_app_set_status_key(app, "status_preset_imported", "Imported custom presets");
        } else {
            nebel_app_set_status_key(app, "status_load_failed", "Failed to load presets");
        }
    }
    if (take_pending(g_pending_export_presets, path)) {
        bool ok = false;
        if (app->preset_export_text && app->preset_export_text[0]) {
            FILE *f = fopen(path, "wb");
            size_t len = strlen(app->preset_export_text);
            ok = f && (fwrite(app->preset_export_text, 1u, len, f) == len);
            if (f) fclose(f);
        }
        free(app->preset_export_text);
        app->preset_export_text = NULL;
        if (ok) {
            nebel_app_queue_audio(app, "assets/sounds/ui_click.wav", 0.45f);
            nebel_app_set_status_key(app, "status_preset_exported", "Saved presets file (.nebelpreset)");
        } else {
            nebel_app_set_status_key(app, "status_export_failed", "Preset export failed");
        }
    }
    if (take_pending(g_pending_open_proj, path)) {
        if (nebel_project_load_file(app, path)) {
            nebel_app_set_status_key(app, "status_proj_loaded", "Project loaded");
        } else {
            nebel_app_set_status_key(app, "status_load_failed", "Failed to load project");
        }
    }
    if (take_pending(g_pending_save_proj, path)) {
        if (nebel_project_save_file(app, path)) {
            nebel_app_queue_audio(app, "assets/sounds/ui_click.wav", 0.45f);
            nebel_app_set_status_key(app, "status_proj_saved", "Project saved");
        } else {
            nebel_app_set_status_key(app, "status_export_failed", "Save failed");
        }
    }
    if (take_pending(g_pending_save_png, path)) {
        app->export_busy = true; app->export_progress = 0.35f;
        NebelImage out = {0};
        bool ok = nebel_renderer_render_full(renderer, app, &out) && nebel_image_save_png(&out, path);
        nebel_image_free(&out);
        app->export_busy = false; app->export_progress = 1.0f;
        if (ok) {
            nebel_app_queue_audio(app, "assets/sounds/export_shutter.wav", 0.55f);
            nebel_app_set_status_key(app, "status_export_ok", "Exported full-resolution PNG");
        } else {
            nebel_app_set_status_key(app, "status_export_failed", "PNG export failed");
        }
    }
    if (take_pending(g_pending_save_jpg, path)) {
        app->export_busy = true; app->export_progress = 0.35f;
        NebelImage out = {0};
        bool ok = nebel_renderer_render_full(renderer, app, &out) &&
                  nebel_image_save_jpg(&out, path, app->req_jpg_quality);
        nebel_image_free(&out);
        app->export_busy = false; app->export_progress = 1.0f;
        if (ok) {
            nebel_app_queue_audio(app, "assets/sounds/export_shutter.wav", 0.55f);
            nebel_app_set_status_key(app, "status_export_ok", "Exported full-resolution JPEG");
        } else {
            nebel_app_set_status_key(app, "status_export_failed", "JPEG export failed");
        }
    }
    if (take_pending(g_pending_save_png16, path)) {
        app->export_busy = true; app->export_progress = 0.35f;
        NebelImage out = {0};
        bool ok = nebel_renderer_render_full(renderer, app, &out) && nebel_image_save_png16(&out, path);
        nebel_image_free(&out);
        app->export_busy = false; app->export_progress = 1.0f;
        if (ok) {
            nebel_app_queue_audio(app, "assets/sounds/export_shutter.wav", 0.55f);
            nebel_app_set_status_key(app, "status_export_ok", "Exported 16-bit lossless PNG");
        } else {
            nebel_app_set_status_key(app, "status_export_failed", "16-bit PNG export failed");
        }
    }
    if (take_pending(g_pending_save_fog_png16, path)) {
        app->export_busy = true; app->export_progress = 0.35f;
        NebelImage out = {0};
        bool ok = nebel_renderer_render_fog_only(renderer, app, &out) && nebel_image_save_png16(&out, path);
        nebel_image_free(&out);
        app->export_busy = false; app->export_progress = 1.0f;
        if (ok) {
            nebel_app_queue_audio(app, "assets/sounds/export_shutter.wav", 0.55f);
            nebel_app_set_status_key(app, "status_export_ok", "Exported Fog Layer PNG16");
        } else {
            nebel_app_set_status_key(app, "status_export_failed", "Fog Layer export failed");
        }
    }
    if (take_pending(g_pending_save_tiff16, path)) {
        app->export_busy = true; app->export_progress = 0.35f;
        NebelImage out = {0};
        bool ok = nebel_renderer_render_full(renderer, app, &out) && nebel_image_save_tiff16(&out, path);
        nebel_image_free(&out);
        app->export_busy = false; app->export_progress = 1.0f;
        if (ok) {
            nebel_app_queue_audio(app, "assets/sounds/export_shutter.wav", 0.55f);
            nebel_app_set_status_key(app, "status_export_ok", "Exported 16-bit print TIFF");
        } else {
            nebel_app_set_status_key(app, "status_export_failed", "16-bit TIFF export failed");
        }
    }
}
#endif
