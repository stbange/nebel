#include "core/app_state.h"
#include "core/project.h"
#include "platform/audio.h"
#include "platform/depth_onnx.h"
#include "platform/file_dialog.h"
#include "render/renderer.h"
#include "script/lua_bridge.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__EMSCRIPTEN__)
#include <emscripten.h>
#include <emscripten/html5.h>

EM_JS(void, nebel_js_init_env, (void), {
    if (window.nebelWebInitEnv) window.nebelWebInitEnv();
});

EM_JS(void, nebel_js_open_url, (const char *url), {
    if (url) window.open(UTF8ToString(url), "_blank", "noopener");
});

EM_JS(void, nebel_js_save_prefs, (const char *text), {
    try { if (text && window.localStorage) window.localStorage.setItem("nebel_prefs_v3", UTF8ToString(text)); } catch (_) {}
});

EM_JS(char *, nebel_js_load_prefs, (void), {
    try {
        var s = (window.localStorage && window.localStorage.getItem("nebel_prefs_v3")) || "";
        if (!s) return 0;
        var len = lengthBytesUTF8(s) + 1;
        var ptr = _malloc(len);
        stringToUTF8(s, ptr, len);
        return ptr;
    } catch (_) { return 0; }
});
#endif

typedef struct {
    SDL_Window *window;
    SDL_GLContext gl_ctx;
    NebelAppState app;
    NebelLuaBridge lua;
    NebelRenderer renderer;
    NebelAudio audio;

    bool running;
    float mouse_x, mouse_y;
    float frame_wheel_y;
    bool mouse_down, mouse_pressed, mouse_released;
    bool pan_dragging;
    bool split_dragging;
    bool space_held;
    bool space_dragged;
} NebelRuntime;

static const char *map_key_name(SDL_Keycode key) {
    switch (key) {
    case SDLK_A: return "A";
    case SDLK_B: return "B";
    case SDLK_D: return "D";
    case SDLK_E: return "E";
    case SDLK_F: return "F";
    case SDLK_G: return "G";
    case SDLK_I: return "I";
    case SDLK_M: return "M";
    case SDLK_N: return "N";
    case SDLK_O: return "O";
    case SDLK_P: return "P";
    case SDLK_R: return "R";
    case SDLK_S: return "S";
    case SDLK_V: return "V";
    case SDLK_Z: return "Z";
    case SDLK_Y: return "Y";
    case SDLK_0: return "0";
    case SDLK_1: return "1";
    case SDLK_LEFTBRACKET:  return "[";
    case SDLK_RIGHTBRACKET: return "]";
    case SDLK_PLUS:
    case SDLK_EQUALS:
    case SDLK_KP_PLUS:      return "+";
    case SDLK_MINUS:
    case SDLK_KP_MINUS:     return "-";
    case SDLK_SPACE:        return "SPACE";
    case SDLK_RETURN:
    case SDLK_KP_ENTER:     return "ENTER";
    case SDLK_ESCAPE:       return "ESC";
    case SDLK_F1:           return "F1";
    case SDLK_F5:           return "F5";
    default: return NULL;
    }
}

static bool is_before_hold_key(SDL_Keycode key) {
    return key == SDLK_BACKSLASH || key == SDLK_HASH || key == SDLK_LESS;
}

static void save_app_prefs(NebelAppState *app) {
#if defined(__EMSCRIPTEN__)
    char buf[256];
    if (nebel_prefs_serialize(app, buf, sizeof(buf))) {
        nebel_js_save_prefs(buf);
    }
#else
    if (app->pref_dir[0]) {
        char path[640];
        snprintf(path, sizeof(path), "%s/nebel_prefs.cfg", app->pref_dir);
        nebel_prefs_save_file(app, path);
    }
#endif
}

static void load_app_prefs(NebelAppState *app) {
#if defined(__EMSCRIPTEN__)
    char *s = nebel_js_load_prefs();
    if (s) {
        nebel_prefs_apply_text(app, s);
        free(s);
    }
#else
    if (app->pref_dir[0]) {
        char path[640];
        snprintf(path, sizeof(path), "%s/nebel_prefs.cfg", app->pref_dir);
        nebel_prefs_load_file(app, path);
    }
#endif
}

static bool hit_split_handle(const NebelAppState *app, int vw, int vh,
                             float sx, float u, float px_radius, float uv_radius) {
    if (!app || !app->split_enabled || app->show_before) return false;
    float cx = 0.0f, cy = 0.0f, cw = 0.0f, ch = 0.0f;
    nebel_app_canvas_rect(app, vw, vh, &cx, &cy, &cw, &ch);
    float spx = cx + app->split_pos * cw;
    return fabsf(sx - spx) <= px_radius || fabsf(u - app->split_pos) < uv_radius;
}

static void handle_events(NebelRuntime *rt, int vw, int vh) {
    rt->mouse_pressed = false;
    rt->mouse_released = false;
    rt->frame_wheel_y = 0.0f;

    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        switch (ev.type) {
        case SDL_EVENT_QUIT:
            rt->running = false;
            break;

        case SDL_EVENT_KEY_DOWN: {
            if (is_before_hold_key(ev.key.key)) {
                rt->app.show_before = true;
                break;
            }
            if (ev.key.key == SDLK_SPACE) {
                if (!ev.key.repeat) {
                    rt->space_held = true;
                    rt->space_dragged = false;
                }
                break;
            }
            const char *k = map_key_name(ev.key.key);
            if (k) {
                bool ctrl = (ev.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) != 0;
                bool shift = (ev.key.mod & SDL_KMOD_SHIFT) != 0;
                nebel_lua_on_key(&rt->lua, k, ctrl, shift);
            }
            break;
        }

        case SDL_EVENT_KEY_UP: {
            if (is_before_hold_key(ev.key.key)) {
                rt->app.show_before = false;
                break;
            }
            if (ev.key.key == SDLK_SPACE) {
                bool was_drag = rt->space_dragged;
                rt->space_held = false;
                rt->space_dragged = false;
                rt->pan_dragging = false;
                if (!was_drag) {
                    nebel_lua_on_key(&rt->lua, "SPACE", false, false);
                }
            }
            break;
        }

        case SDL_EVENT_MOUSE_MOTION: {
            float dx = ev.motion.x - rt->mouse_x;
            float dy = ev.motion.y - rt->mouse_y;
            rt->mouse_x = ev.motion.x;
            rt->mouse_y = ev.motion.y;
            if (rt->pan_dragging) {
                if (rt->space_held) rt->space_dragged = true;
                rt->app.pan_x += dx;
                rt->app.pan_y += dy;
            } else if (rt->split_dragging) {
                float u = 0.5f, v = 0.5f;
                nebel_app_screen_to_photo(&rt->app, vw, vh, rt->mouse_x, rt->mouse_y, &u, &v);
                if (u < 0.02f) u = 0.02f;
                if (u > 0.98f) u = 0.98f;
                rt->app.split_pos = u;
            } else if (rt->app.stroke_in_progress && !rt->app.touch.touch_mode && !rt->app.ui.modal_active) {
                float u = 0.0f, v = 0.0f;
                nebel_app_screen_to_photo(&rt->app, vw, vh, rt->mouse_x, rt->mouse_y, &u, &v);
                nebel_app_stroke_move(&rt->app, u, v);
            }
            break;
        }

        case SDL_EVENT_MOUSE_BUTTON_DOWN: {
            rt->mouse_x = ev.button.x;
            rt->mouse_y = ev.button.y;
            if (ev.button.button == SDL_BUTTON_MIDDLE || ev.button.button == SDL_BUTTON_RIGHT) {
                if (!rt->app.ui.modal_active) rt->pan_dragging = true;
            } else if (ev.button.button == SDL_BUTTON_LEFT) {
                rt->mouse_down = true;
                rt->mouse_pressed = true;
                if (rt->space_held && !rt->app.ui.modal_active) {
                    rt->pan_dragging = true;
                    rt->space_dragged = true;
                    break;
                }
                float u = 0.0f, v = 0.0f;
                if (!rt->app.ui.pointer_over_ui && !rt->app.ui.modal_active &&
                    nebel_app_screen_to_photo(&rt->app, vw, vh, rt->mouse_x, rt->mouse_y, &u, &v)) {
                    if (hit_split_handle(&rt->app, vw, vh, rt->mouse_x, u, 22.0f, 0.035f)) {
                        rt->split_dragging = true;
                    } else if (!rt->app.touch.touch_mode) {
                        bool alt = (SDL_GetModState() & SDL_KMOD_ALT) != 0;
                        nebel_app_stroke_begin_ex(&rt->app, u, v, alt);
                    }
                }
            }
            break;
        }

        case SDL_EVENT_MOUSE_BUTTON_UP: {
            rt->mouse_x = ev.button.x;
            rt->mouse_y = ev.button.y;
            if (ev.button.button == SDL_BUTTON_MIDDLE || ev.button.button == SDL_BUTTON_RIGHT) {
                rt->pan_dragging = false;
            } else if (ev.button.button == SDL_BUTTON_LEFT) {
                rt->mouse_down = false;
                rt->mouse_released = true;
                rt->split_dragging = false;
                if (rt->space_held) rt->pan_dragging = false;
                if (rt->app.stroke_in_progress && !rt->app.touch.touch_mode) {
                    nebel_app_stroke_end(&rt->app);
                }
            }
            break;
        }

        case SDL_EVENT_MOUSE_WHEEL: {
            if (rt->app.ui.modal_active) break;
            if (rt->app.ui.pointer_over_ui) {
                rt->frame_wheel_y += ev.wheel.y;
            } else {
                SDL_Keymod mods = SDL_GetModState();
                if ((mods & SDL_KMOD_ALT) != 0) {
                    /* Alt/Option + Scroll adjusts brush size smoothly on macOS/Windows/Linux */
                    float f = ev.wheel.y > 0 ? 1.12f : (ev.wheel.y < 0 ? 0.89f : 1.0f);
                    rt->app.brush.radius *= f;
                    nebel_brush_clamp(&rt->app.brush);
                    rt->app.brush_hud_until_ms = SDL_GetTicks() + 1400u;
                } else {
                    float factor = ev.wheel.y > 0 ? 1.12f : (ev.wheel.y < 0 ? 0.89f : 1.0f);
                    nebel_app_zoom_at(&rt->app, vw, vh, rt->mouse_x, rt->mouse_y, factor);
                }
            }
            break;
        }

        case SDL_EVENT_FINGER_DOWN: {
            float fx = ev.tfinger.x * (float)vw;
            float fy = ev.tfinger.y * (float)vh;
            rt->mouse_x = fx; rt->mouse_y = fy;
            rt->mouse_down = true; rt->mouse_pressed = true;
            if (rt->app.ui.modal_active) break;
            float u = 0.0f, v = 0.0f;
            if (!rt->app.ui.pointer_over_ui &&
                nebel_app_screen_to_photo(&rt->app, vw, vh, fx, fy, &u, &v) &&
                hit_split_handle(&rt->app, vw, vh, fx, u, 28.0f, 0.055f)) {
                rt->split_dragging = true;
                break;
            }
            NebelGestureAction act = nebel_touch_finger_down(
                &rt->app.touch, (int64_t)ev.tfinger.fingerID, fx, fy, SDL_GetTicks());
            nebel_app_handle_gesture(&rt->app, vw, vh, act);
            break;
        }

        case SDL_EVENT_FINGER_MOTION: {
            float fx = ev.tfinger.x * (float)vw;
            float fy = ev.tfinger.y * (float)vh;
            rt->mouse_x = fx; rt->mouse_y = fy;
            if (rt->app.ui.modal_active) break;
            if (rt->split_dragging) {
                float u = 0.5f, v = 0.5f;
                nebel_app_screen_to_photo(&rt->app, vw, vh, fx, fy, &u, &v);
                if (u < 0.02f) u = 0.02f;
                if (u > 0.98f) u = 0.98f;
                rt->app.split_pos = u;
                break;
            }
            NebelGestureAction act = nebel_touch_finger_move(
                &rt->app.touch, (int64_t)ev.tfinger.fingerID, fx, fy, SDL_GetTicks());
            nebel_app_handle_gesture(&rt->app, vw, vh, act);
            break;
        }

        case SDL_EVENT_FINGER_UP: {
            float fx = ev.tfinger.x * (float)vw;
            float fy = ev.tfinger.y * (float)vh;
            rt->mouse_x = fx; rt->mouse_y = fy;
            rt->mouse_down = false; rt->mouse_released = true;
            if (rt->split_dragging) {
                rt->split_dragging = false;
                break;
            }
            if (rt->app.ui.modal_active) break;
            NebelGestureAction act = nebel_touch_finger_up(
                &rt->app.touch, (int64_t)ev.tfinger.fingerID, fx, fy, SDL_GetTicks());
            nebel_app_handle_gesture(&rt->app, vw, vh, act);
            break;
        }

        case SDL_EVENT_DROP_FILE:
            if (ev.drop.data) {
                const char *ext = strrchr(ev.drop.data, '.');
                if (ext && strcmp(ext, ".nebel") == 0) {
                    if (nebel_project_load_file(&rt->app, ev.drop.data)) {
                        nebel_app_set_status_key(&rt->app, "status_proj_loaded", "Project loaded");
                    } else {
                        nebel_app_set_status_key(&rt->app, "status_load_failed", "Failed to load project");
                    }
                } else if (ext && strcmp(ext, ".nebelpreset") == 0) {
                    FILE *pf = fopen(ev.drop.data, "rb");
                    if (pf) {
                        fseek(pf, 0, SEEK_END);
                        long sz = ftell(pf);
                        if (sz > 0 && sz <= 262144L) {
                            rewind(pf);
                            char *buf = (char *)malloc((size_t)sz + 1u);
                            if (buf) {
                                size_t got = fread(buf, 1u, (size_t)sz, pf);
                                buf[got] = '\0';
                                free(rt->app.preset_import_text);
                                rt->app.preset_import_text = buf;
                                nebel_app_set_status_key(&rt->app, "status_preset_imported", "Imported custom presets");
                            }
                        }
                        fclose(pf);
                    }
                } else {
                    nebel_app_load_image_file(&rt->app, ev.drop.data);
                }
            }
            break;

        default:
            break;
        }
    }
}

static void frame_tick(void *userdata) {
    NebelRuntime *rt = (NebelRuntime *)userdata;
    int vw = 1280, vh = 760;
    SDL_GetWindowSize(rt->window, &vw, &vh);
#if defined(__EMSCRIPTEN__)
    double css_w = 0.0, css_h = 0.0;
    if (emscripten_get_element_css_size("#canvas", &css_w, &css_h) == EMSCRIPTEN_RESULT_SUCCESS) {
        int iw = (int)css_w, ih = (int)css_h;
        if (iw > 64 && ih > 64 && (iw != vw || ih != vh)) {
            SDL_SetWindowSize(rt->window, iw, ih);
            vw = iw; vh = ih;
        }
    }
#endif
    nebel_touch_update_viewport(&rt->app.touch, vw, vh);

    handle_events(rt, vw, vh);

    /* Run Lua darkroom UI layout and collect immediate draw commands */
    nebel_ui_begin_frame(&rt->app.ui, vw, vh, rt->mouse_x, rt->mouse_y,
                         rt->mouse_down, rt->mouse_pressed, rt->mouse_released);
    nebel_ui_set_frame_extra(&rt->app.ui, rt->frame_wheel_y, SDL_GetTicks());
    nebel_lua_on_ui(&rt->lua, vw, vh);
    nebel_ui_end_frame(&rt->app.ui);

    if ((rt->app.ui.pointer_over_ui || rt->app.ui.modal_active) &&
        rt->mouse_pressed && rt->app.stroke_in_progress) {
        nebel_app_stroke_cancel(&rt->app);
    }

    if (rt->app.req_save_prefs) {
        rt->app.req_save_prefs = false;
        save_app_prefs(&rt->app);
    }

    if (rt->app.req_open_url[0]) {
#if defined(__EMSCRIPTEN__)
        nebel_js_open_url(rt->app.req_open_url);
#else
        if (!SDL_OpenURL(rt->app.req_open_url)) {
            char local_url[512];
            snprintf(local_url, sizeof(local_url), "file://%s/assets/help/index.html?lang=%s",
                     rt->app.asset_root, rt->app.lang);
            SDL_OpenURL(local_url);
        }
#endif
        rt->app.req_open_url[0] = '\0';
    }

    if (rt->app.req_reload_scripts) {
        rt->app.req_reload_scripts = false;
        bool ok_lua = nebel_lua_reload(&rt->lua);
        bool ok_gl = nebel_renderer_reload_shaders(&rt->renderer);
        nebel_app_set_status(&rt->app, (ok_lua && ok_gl) ? "Reloaded Lua scripts & shaders"
                                                         : "Reload completed with errors");
    }

    if (rt->app.dirty_depth_gpu && !rt->app.depth_is_neural) {
        nebel_app_compute_classical_depth(&rt->app);
    }

    nebel_file_dialog_poll(&rt->app, rt->window, &rt->renderer);
    nebel_depth_onnx_poll(&rt->app);
    nebel_audio_flush(&rt->audio, &rt->app);

    int rw = vw, rh = vh;
    SDL_GetWindowSizeInPixels(rt->window, &rw, &rh);
    nebel_renderer_draw(&rt->renderer, &rt->app, vw, vh, rw, rh);
    SDL_GL_SwapWindow(rt->window);
}

int main(int argc, char **argv) {
    (void)argc; (void)argv;
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fprintf(stderr, "[nebel] SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

#if defined(__EMSCRIPTEN__)
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
#else
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
  #if defined(__APPLE__)
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
  #endif
#endif
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

    NebelRuntime *rt = (NebelRuntime *)calloc(1, sizeof(NebelRuntime));
    if (!rt) return 1;

    rt->window = SDL_CreateWindow("Nebel — Atmospheric Fog Studio", 1280, 760,
                                  SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!rt->window) {
        fprintf(stderr, "[nebel] SDL_CreateWindow failed: %s\n", SDL_GetError());
        free(rt);
        SDL_Quit();
        return 1;
    }

    rt->gl_ctx = SDL_GL_CreateContext(rt->window);
    if (!rt->gl_ctx) {
        fprintf(stderr, "[nebel] SDL_GL_CreateContext failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(rt->window);
        free(rt);
        SDL_Quit();
        return 1;
    }
#if defined(__EMSCRIPTEN__)
    {
        EMSCRIPTEN_WEBGL_CONTEXT_HANDLE wctx = emscripten_webgl_get_current_context();
        emscripten_webgl_enable_extension(wctx, "EXT_color_buffer_float");
        emscripten_webgl_enable_extension(wctx, "EXT_color_buffer_half_float");
    }
#endif
    SDL_GL_SetSwapInterval(1);

    const char *base_path = SDL_GetBasePath();
    const char *asset_root = ".";
#if !defined(__EMSCRIPTEN__)
    if (base_path && base_path[0]) {
        char probe[512];
        snprintf(probe, sizeof(probe), "%sscripts/main.lua", base_path);
        FILE *pf = fopen(probe, "rb");
        if (pf) {
            fclose(pf);
            asset_root = base_path;
        }
    }
#else
    (void)base_path;
#endif

    nebel_app_init(&rt->app, asset_root);
#if defined(__EMSCRIPTEN__)
    snprintf(rt->app.pref_dir, sizeof(rt->app.pref_dir), "/tmp");
#else
    {
        char *pdir = SDL_GetPrefPath("Nebel", "NebelStudio");
        if (pdir) {
            size_t len = strlen(pdir);
            while (len > 1 && (pdir[len - 1] == '/' || pdir[len - 1] == '\\')) pdir[--len] = '\0';
            snprintf(rt->app.pref_dir, sizeof(rt->app.pref_dir), "%s", pdir);
            SDL_free(pdir);
        }
    }
#endif
    nebel_file_dialog_init(&rt->app);
    nebel_depth_onnx_init(&rt->app);
    nebel_audio_init(&rt->audio);

#if defined(__EMSCRIPTEN__)
    nebel_js_init_env();
#else
    {
        int nloc = 0;
        SDL_Locale **locs = SDL_GetPreferredLocales(&nloc);
        if (locs) {
            for (int i = 0; i < nloc; i++) {
                if (locs[i] && locs[i]->language) {
                    if (strncmp(locs[i]->language, "de", 2) == 0) { nebel_app_set_lang(&rt->app, "de"); break; }
                    if (strncmp(locs[i]->language, "pl", 2) == 0) { nebel_app_set_lang(&rt->app, "pl"); break; }
                    if (strncmp(locs[i]->language, "en", 2) == 0) { nebel_app_set_lang(&rt->app, "en"); break; }
                }
            }
            SDL_free(locs);
        }
    }
#endif
    load_app_prefs(&rt->app);

    if (!nebel_renderer_init(&rt->renderer, rt->app.asset_root)) {
        fprintf(stderr, "[nebel] renderer init failed\n");
        nebel_app_free(&rt->app);
        SDL_GL_DestroyContext(rt->gl_ctx);
        SDL_DestroyWindow(rt->window);
        free(rt);
        SDL_Quit();
        return 1;
    }

    nebel_lua_init(&rt->lua, &rt->app);
    nebel_lua_reload(&rt->lua);
    rt->running = true;

#if defined(__EMSCRIPTEN__)
    emscripten_set_main_loop_arg(frame_tick, rt, 0, 1);
#else
    while (rt->running) {
        frame_tick(rt);
    }
    nebel_lua_free(&rt->lua);
    nebel_renderer_free(&rt->renderer);
    nebel_audio_free(&rt->audio);
    nebel_app_free(&rt->app);
    SDL_GL_DestroyContext(rt->gl_ctx);
    SDL_DestroyWindow(rt->window);
    free(rt);
    SDL_Quit();
#endif
    return 0;
}
