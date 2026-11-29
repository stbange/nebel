#include "core/project.h"
#include "core/image.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const uint8_t NEBEL_PROJ_MAGIC[4] = { 'N', 'B', 'E', 'L' };
#define NEBEL_PROJ_VERSION 1u

static void wr_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static uint32_t rd_u32(const uint8_t *p) {
    return (uint32_t)p[0]
         | ((uint32_t)p[1] << 8)
         | ((uint32_t)p[2] << 16)
         | ((uint32_t)p[3] << 24);
}

static void wr_f32(uint8_t *p, float f) {
    uint32_t u = 0;
    memcpy(&u, &f, 4);
    wr_u32(p, u);
}

static float rd_f32(const uint8_t *p) {
    uint32_t u = rd_u32(p);
    float f = 0.0f;
    memcpy(&f, &u, 4);
    return f;
}

typedef struct {
    uint8_t *data;
    size_t len;
    size_t cap;
} ByteBuf;

static bool bb_append(ByteBuf *b, const void *src, size_t n) {
    if (n == 0) return true;
    if (b->len + n > b->cap) {
        size_t next = b->cap ? b->cap * 2u : 4096u;
        while (next < b->len + n) next *= 2u;
        uint8_t *p = (uint8_t *)realloc(b->data, next);
        if (!p) return false;
        b->data = p;
        b->cap = next;
    }
    memcpy(b->data + b->len, src, n);
    b->len += n;
    return true;
}

static bool bb_u32(ByteBuf *b, uint32_t v) {
    uint8_t tmp[4]; wr_u32(tmp, v);
    return bb_append(b, tmp, 4u);
}

static bool bb_f32(ByteBuf *b, float f) {
    uint8_t tmp[4]; wr_f32(tmp, f);
    return bb_append(b, tmp, 4u);
}

static bool bb_blob(ByteBuf *b, const uint8_t *raw, size_t raw_len) {
    if (!raw || raw_len == 0) return bb_u32(b, 0u);
    uint8_t *z = NULL;
    size_t zlen = 0;
    if (!nebel_zlib_compress(raw, raw_len, &z, &zlen)) return false;
    bool ok = bb_u32(b, (uint32_t)zlen) && bb_append(b, z, zlen);
    free(z);
    return ok;
}

static bool rd_blob(const uint8_t *buf, size_t len, size_t *pos,
                    uint8_t **out_raw, size_t *out_len) {
    *out_raw = NULL;
    *out_len = 0;
    if (*pos + 4u > len) return false;
    uint32_t zlen = rd_u32(buf + *pos);
    *pos += 4u;
    if (zlen == 0u) return true;
    if (*pos + (size_t)zlen > len) return false;
    bool ok = nebel_zlib_decompress(buf + *pos, (size_t)zlen, out_raw, out_len);
    *pos += (size_t)zlen;
    return ok;
}

static bool write_params(ByteBuf *b, const NebelFogParams *p) {
    uint32_t flags = (p->struct_procedural ? 1u : 0u)
                   | (p->struct_texture    ? 2u : 0u)
                   | (p->visible           ? 4u : 0u);
    return bb_f32(b, p->density) && bb_f32(b, p->height_falloff) &&
           bb_f32(b, p->horizon_y) && bb_f32(b, p->depth_min) &&
           bb_f32(b, p->depth_max) && bb_f32(b, p->depth_feather) &&
           bb_f32(b, p->opacity) && bb_f32(b, p->airlight[0]) &&
           bb_f32(b, p->airlight[1]) && bb_f32(b, p->airlight[2]) &&
           bb_f32(b, p->sun_x) && bb_f32(b, p->sun_y) &&
           bb_f32(b, p->sun_strength) && bb_f32(b, p->sun_anisotropy) &&
           bb_f32(b, p->noise_scale) && bb_f32(b, p->noise_amount) &&
           bb_f32(b, p->bloom_amount) && bb_f32(b, p->god_rays) &&
           bb_f32(b, p->shadow_pool) && bb_f32(b, p->fluid_flow) &&
           bb_f32(b, p->delight_strength) && bb_f32(b, p->grain_match) &&
           bb_f32(b, p->edge_refine) && bb_u32(b, p->noise_seed) &&
           bb_u32(b, flags);
}

static bool read_params(const uint8_t *buf, size_t len, size_t *pos, NebelFogParams *p) {
    if (*pos + 25u * 4u > len) return false;
    nebel_fog_params_default(p);
    p->density          = rd_f32(buf + *pos); *pos += 4u;
    p->height_falloff   = rd_f32(buf + *pos); *pos += 4u;
    p->horizon_y        = rd_f32(buf + *pos); *pos += 4u;
    p->depth_min        = rd_f32(buf + *pos); *pos += 4u;
    p->depth_max        = rd_f32(buf + *pos); *pos += 4u;
    p->depth_feather    = rd_f32(buf + *pos); *pos += 4u;
    p->opacity          = rd_f32(buf + *pos); *pos += 4u;
    p->airlight[0]      = rd_f32(buf + *pos); *pos += 4u;
    p->airlight[1]      = rd_f32(buf + *pos); *pos += 4u;
    p->airlight[2]      = rd_f32(buf + *pos); *pos += 4u;
    p->sun_x            = rd_f32(buf + *pos); *pos += 4u;
    p->sun_y            = rd_f32(buf + *pos); *pos += 4u;
    p->sun_strength     = rd_f32(buf + *pos); *pos += 4u;
    p->sun_anisotropy   = rd_f32(buf + *pos); *pos += 4u;
    p->noise_scale      = rd_f32(buf + *pos); *pos += 4u;
    p->noise_amount     = rd_f32(buf + *pos); *pos += 4u;
    p->bloom_amount     = rd_f32(buf + *pos); *pos += 4u;
    p->god_rays         = rd_f32(buf + *pos); *pos += 4u;
    p->shadow_pool      = rd_f32(buf + *pos); *pos += 4u;
    p->fluid_flow       = rd_f32(buf + *pos); *pos += 4u;
    p->delight_strength = rd_f32(buf + *pos); *pos += 4u;
    p->grain_match      = rd_f32(buf + *pos); *pos += 4u;
    p->edge_refine      = rd_f32(buf + *pos); *pos += 4u;
    p->noise_seed       = rd_u32(buf + *pos); *pos += 4u;
    uint32_t flags      = rd_u32(buf + *pos); *pos += 4u;
    p->struct_procedural = (flags & 1u) != 0u;
    p->struct_texture    = (flags & 2u) != 0u;
    p->visible           = (flags & 4u) != 0u;
    nebel_fog_params_clamp(p);
    return true;
}

bool nebel_project_encode_mem(const NebelAppState *app, uint8_t **out_buf, size_t *out_len) {
    if (!app || app->work_img.width <= 0 || app->work_img.height <= 0 ||
        app->layer_count <= 0 || !out_buf || !out_len) {
        return false;
    }
    ByteBuf b = {0};
    uint32_t path_len = (uint32_t)strlen(app->source_path);
    size_t wn = (size_t)app->work_img.width * (size_t)app->work_img.height;
    bool ok = bb_append(&b, NEBEL_PROJ_MAGIC, 4u) &&
              bb_u32(&b, NEBEL_PROJ_VERSION) &&
              bb_u32(&b, (uint32_t)app->work_img.width) &&
              bb_u32(&b, (uint32_t)app->work_img.height) &&
              bb_u32(&b, (uint32_t)app->layer_count) &&
              bb_u32(&b, (uint32_t)app->active_layer) &&
              bb_u32(&b, path_len) &&
              bb_append(&b, app->source_path, path_len) &&
              bb_blob(&b, app->protect_mask, wn);

    /* Store depth map as quantized 16-bit LE for compact lossless-grade compression */
    if (ok && app->depth_map) {
        uint8_t *d16 = (uint8_t *)malloc(wn * 2u);
        if (!d16) { free(b.data); return false; }
        for (size_t i = 0; i < wn; i++) {
            float d = app->depth_map[i];
            if (d < 0.0f) d = 0.0f;
            if (d > 1.0f) d = 1.0f;
            uint16_t v = (uint16_t)(d * 65535.0f + 0.5f);
            d16[i * 2u + 0u] = (uint8_t)(v & 0xFFu);
            d16[i * 2u + 1u] = (uint8_t)(v >> 8);
        }
        ok = bb_blob(&b, d16, wn * 2u);
        free(d16);
    } else if (ok) {
        ok = bb_u32(&b, 0u);
    }

    for (int i = 0; ok && i < app->layer_count; i++) {
        const NebelFogLayer *l = &app->layers[i];
        uint32_t nlen = (uint32_t)strlen(l->name);
        ok = bb_u32(&b, nlen) && bb_append(&b, l->name, nlen) &&
             write_params(&b, &l->params) &&
             bb_blob(&b, l->mask, (size_t)l->mask_w * (size_t)l->mask_h);
    }

    if (!ok) {
        free(b.data);
        return false;
    }
    *out_buf = b.data;
    *out_len = b.len;
    return true;
}

static void resample_u8_mask(const uint8_t *src, int sw, int sh, uint8_t *dst, int dw, int dh) {
    if (sw == dw && sh == dh) {
        memcpy(dst, src, (size_t)dw * (size_t)dh);
        return;
    }
    for (int y = 0; y < dh; y++) {
        int sy = (int)((size_t)y * (size_t)sh / (size_t)dh);
        if (sy >= sh) sy = sh - 1;
        for (int x = 0; x < dw; x++) {
            int sx = (int)((size_t)x * (size_t)sw / (size_t)dw);
            if (sx >= sw) sx = sw - 1;
            dst[(size_t)y * (size_t)dw + (size_t)x] = src[(size_t)sy * (size_t)sw + (size_t)sx];
        }
    }
}

bool nebel_project_decode_mem(NebelAppState *app, const uint8_t *buf, size_t len) {
    if (!app || !buf || len < 28u || memcmp(buf, NEBEL_PROJ_MAGIC, 4u) != 0) return false;
    size_t pos = 4u;
    uint32_t ver = rd_u32(buf + pos); pos += 4u;
    if (ver != NEBEL_PROJ_VERSION) return false;
    uint32_t pw = rd_u32(buf + pos); pos += 4u;
    uint32_t ph = rd_u32(buf + pos); pos += 4u;
    uint32_t lcnt = rd_u32(buf + pos); pos += 4u;
    uint32_t act = rd_u32(buf + pos); pos += 4u;
    uint32_t plen = rd_u32(buf + pos); pos += 4u;
    if (pw == 0 || ph == 0 || pw > 4096 || ph > 4096 ||
        lcnt == 0 || lcnt > NEBEL_MAX_LAYERS || plen > 511 || pos + plen > len) {
        return false;
    }

    char src_path[512] = {0};
    if (plen > 0) {
        memcpy(src_path, buf + pos, plen);
        src_path[plen] = '\0';
        pos += plen;
    }
    /* Reload referenced photo if accessible and different from current */
    if (src_path[0] && strcmp(src_path, app->source_path) != 0) {
        FILE *probe = fopen(src_path, "rb");
        if (probe) {
            fclose(probe);
            (void)nebel_app_load_image_file(app, src_path);
        }
    }
    if (app->work_img.width <= 0 || app->work_img.height <= 0) return false;

    int dw = app->work_img.width;
    int dh = app->work_img.height;
    size_t pn = (size_t)pw * (size_t)ph;

    uint8_t *prot_raw = NULL; size_t prot_len = 0;
    if (!rd_blob(buf, len, &pos, &prot_raw, &prot_len)) return false;

    uint8_t *depth_raw = NULL; size_t depth_len = 0;
    if (!rd_blob(buf, len, &pos, &depth_raw, &depth_len)) {
        free(prot_raw);
        return false;
    }

    NebelFogLayer new_layers[NEBEL_MAX_LAYERS];
    memset(new_layers, 0, sizeof(new_layers));
    bool ok = true;
    for (uint32_t i = 0; i < lcnt; i++) {
        if (pos + 4u > len) { ok = false; break; }
        uint32_t nlen = rd_u32(buf + pos); pos += 4u;
        if (nlen > NEBEL_LAYER_NAME_LEN - 1u || pos + nlen > len) { ok = false; break; }
        char name[NEBEL_LAYER_NAME_LEN] = {0};
        memcpy(name, buf + pos, nlen);
        pos += nlen;
        if (!nebel_fog_layer_init(&new_layers[i], name, dw, dh)) { ok = false; break; }
        if (!read_params(buf, len, &pos, &new_layers[i].params)) { ok = false; break; }
        uint8_t *mraw = NULL; size_t mlen = 0;
        if (!rd_blob(buf, len, &pos, &mraw, &mlen)) { ok = false; break; }
        if (mraw && mlen == pn) {
            resample_u8_mask(mraw, (int)pw, (int)ph, new_layers[i].mask, dw, dh);
        }
        free(mraw);
    }

    if (!ok) {
        for (uint32_t i = 0; i < lcnt; i++) nebel_fog_layer_free(&new_layers[i]);
        free(prot_raw);
        free(depth_raw);
        return false;
    }

    for (int i = 0; i < app->layer_count; i++) nebel_fog_layer_free(&app->layers[i]);
    for (uint32_t i = 0; i < lcnt; i++) app->layers[i] = new_layers[i];
    app->layer_count = (int)lcnt;
    app->active_layer = (act < lcnt) ? (int)act : 0;

    if (prot_raw && prot_len == pn && app->protect_mask) {
        resample_u8_mask(prot_raw, (int)pw, (int)ph, app->protect_mask, dw, dh);
    }
    if (depth_raw && depth_len == pn * 2u && app->depth_map) {
        for (int y = 0; y < dh; y++) {
            int sy = (int)((size_t)y * (size_t)ph / (size_t)dh);
            if (sy >= (int)ph) sy = (int)ph - 1;
            for (int x = 0; x < dw; x++) {
                int sx = (int)((size_t)x * (size_t)pw / (size_t)dw);
                if (sx >= (int)pw) sx = (int)pw - 1;
                size_t si = ((size_t)sy * (size_t)pw + (size_t)sx) * 2u;
                uint16_t v = (uint16_t)depth_raw[si] | ((uint16_t)depth_raw[si + 1u] << 8);
                app->depth_map[(size_t)y * (size_t)dw + (size_t)x] = (float)v / 65535.0f;
            }
        }
        app->depth_is_neural = true;
        app->dirty_depth_gpu = true;
    }

    free(prot_raw);
    free(depth_raw);
    app->dirty_masks_gpu = true;
    app->dirty_fluid_gpu = true;
    nebel_app_push_undo(app);
    nebel_app_mark_dirty(app);
    return true;
}

bool nebel_project_save_file(const NebelAppState *app, const char *path) {
    if (!app || !path || !path[0]) return false;
    uint8_t *buf = NULL;
    size_t len = 0;
    if (!nebel_project_encode_mem(app, &buf, &len)) return false;
    FILE *f = fopen(path, "wb");
    bool ok = f && (fwrite(buf, 1u, len, f) == len);
    if (f) fclose(f);
    free(buf);
    return ok;
}

bool nebel_project_load_file(NebelAppState *app, const char *path) {
    if (!app || !path || !path[0]) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return false; }
    long sz = ftell(f);
    if (sz <= 0 || sz > 64L * 1024L * 1024L) { fclose(f); return false; }
    rewind(f);
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) { fclose(f); return false; }
    size_t got = fread(buf, 1u, (size_t)sz, f);
    fclose(f);
    bool ok = (got == (size_t)sz) && nebel_project_decode_mem(app, buf, got);
    free(buf);
    return ok;
}

bool nebel_prefs_serialize(const NebelAppState *app, char *out_buf, size_t out_cap) {
    if (!app || !out_buf || out_cap < 64u) return false;
    int n = snprintf(out_buf, out_cap,
                     "lang=%s\nquality=%d\ntutorial_dismissed=%d\nlive_preview=%d\nmuted=%d\n",
                     app->lang, (int)app->quality,
                     app->tutorial_dismissed ? 1 : 0,
                     app->live_preview ? 1 : 0,
                     app->muted ? 1 : 0);
    return n > 0 && (size_t)n < out_cap;
}

bool nebel_prefs_apply_text(NebelAppState *app, const char *text) {
    if (!app || !text) return false;
    const char *p = text;
    while (*p) {
        char line[128];
        size_t k = 0;
        while (*p && *p != '\n' && *p != '\r' && k + 1u < sizeof(line)) {
            line[k++] = *p++;
        }
        line[k] = '\0';
        while (*p == '\n' || *p == '\r') p++;
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        const char *val = eq + 1;
        if (strcmp(line, "lang") == 0) nebel_app_set_lang(app, val);
        else if (strcmp(line, "quality") == 0) {
            if (strcmp(val, "fast") == 0) nebel_app_set_quality(app, NEBEL_QUALITY_FAST);
            else if (strcmp(val, "studio") == 0) nebel_app_set_quality(app, NEBEL_QUALITY_STUDIO);
            else if (strcmp(val, "ultra") == 0) nebel_app_set_quality(app, NEBEL_QUALITY_ULTRA);
            else nebel_app_set_quality(app, (NebelQualityPreset)atoi(val));
        }
        else if (strcmp(line, "tutorial_dismissed") == 0) app->tutorial_dismissed = (atoi(val) != 0);
        else if (strcmp(line, "live_preview") == 0) app->live_preview = (atoi(val) != 0);
        else if (strcmp(line, "muted") == 0) app->muted = (atoi(val) != 0);
    }
    return true;
}

bool nebel_prefs_save_file(const NebelAppState *app, const char *path) {
    if (!app || !path || !path[0]) return false;
    char buf[256];
    if (!nebel_prefs_serialize(app, buf, sizeof(buf))) return false;
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    size_t len = strlen(buf);
    bool ok = (fwrite(buf, 1u, len, f) == len);
    fclose(f);
    return ok;
}

bool nebel_prefs_load_file(NebelAppState *app, const char *path) {
    if (!app || !path || !path[0]) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    char buf[512];
    size_t got = fread(buf, 1u, sizeof(buf) - 1u, f);
    fclose(f);
    buf[got] = '\0';
    return nebel_prefs_apply_text(app, buf);
}
