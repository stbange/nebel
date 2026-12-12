#include "core/app_state.h"
#include "core/brush.h"
#include "core/cv_depth.h"
#include "core/fog_layer.h"
#include "core/image.h"
#include "core/manifest.h"
#include "core/project.h"
#include "core/touch.h"
#include "core/ui_state.h"
#include "core/undo.h"
#include "script/lua_bridge.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond) do { \
    if (cond) { g_pass++; } \
    else { \
        g_fail++; \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    } \
} while (0)

#define CHECK_NEAR(a, b, eps) CHECK(fabsf((a) - (b)) <= (eps))

static NebelImage make_synthetic_scene(int w, int h) {
    NebelImage img = {0};
    CHECK(nebel_image_alloc(&img, w, h));
    for (int y = 0; y < h; y++) {
        float v = (float)y / (float)(h - 1);
        for (int x = 0; x < w; x++) {
            float u = (float)x / (float)(w - 1);
            float *p = &img.rgba[((size_t)y * (size_t)w + (size_t)x) * 4u];
            /* Bright sky above horizon, darker valley below, sharp dark foreground block */
            if (v < 0.4f) {
                p[0] = 0.55f; p[1] = 0.70f; p[2] = 0.90f;
            } else {
                float grad = 0.25f * (1.0f - (v - 0.4f));
                p[0] = grad * 0.6f; p[1] = grad * 0.9f; p[2] = grad * 0.5f;
            }
            /* Bright sun highlight top-right */
            if (hypotf(u - 0.78f, v - 0.20f) < 0.08f) {
                p[0] = 0.98f; p[1] = 0.95f; p[2] = 0.85f;
            }
            /* Crisp dark foreground silhouette (like wildlife subject) */
            if (u > 0.40f && u < 0.60f && v > 0.45f && v < 0.85f) {
                p[0] = 0.03f; p[1] = 0.03f; p[2] = 0.03f;
            }
            /* Deterministic micro-noise so noise estimator measures non-zero grain */
            float n = ((float)(((x * 37 + y * 17) & 15) - 8)) * 0.0008f;
            p[0] = fmaxf(0.0f, fminf(1.0f, p[0] + n));
            p[1] = fmaxf(0.0f, fminf(1.0f, p[1] + n));
            p[2] = fmaxf(0.0f, fminf(1.0f, p[2] + n));
            p[3] = 1.0f;
        }
    }
    return img;
}

static void test_image_module(void) {
    /* sRGB <-> linear round-trip + clamping */
    CHECK_NEAR(nebel_srgb_to_linear(-0.5f), 0.0f, 1e-5f);
    CHECK_NEAR(nebel_srgb_to_linear(1.5f), 1.0f, 1e-5f);
    CHECK_NEAR(nebel_linear_to_srgb(-0.2f), 0.0f, 1e-5f);
    CHECK_NEAR(nebel_linear_to_srgb(2.0f), 1.0f, 1e-5f);
    for (int i = 0; i <= 20; i++) {
        float s = (float)i / 20.0f;
        float lin = nebel_srgb_to_linear(s);
        float back = nebel_linear_to_srgb(lin);
        CHECK_NEAR(back, s, 1e-4f);
    }

    /* Validation boundaries */
    NebelImage bad = {0};
    CHECK(!nebel_image_alloc(NULL, 10, 10));
    CHECK(!nebel_image_alloc(&bad, 0, 10));
    CHECK(!nebel_image_alloc(&bad, 10, -1));
    CHECK(!nebel_image_alloc(&bad, NEBEL_MAX_IMAGE_DIM + 1, 10));
    CHECK(!nebel_image_clone(NULL, &bad));
    CHECK(!nebel_image_from_rgba8(&bad, NULL, 4, 4));
    CHECK(!nebel_image_load_file(&bad, ""));
    CHECK(!nebel_image_load_file(&bad, "/nonexistent/file.png"));
    CHECK(!nebel_image_load_memory(&bad, NULL, 0));
    uint8_t junk[4] = {1, 2, 3, 4};
    CHECK(!nebel_image_load_memory(&bad, junk, sizeof(junk)));
    CHECK(!nebel_image_save_png(&bad, "x.png"));
    CHECK(!nebel_image_save_jpg(&bad, "x.jpg", 90));
    CHECK(!nebel_image_save_png16(&bad, "x16.png"));
    CHECK(!nebel_image_save_tiff16(&bad, "x16.tif"));
    CHECK(!nebel_image_downsample(&bad, &bad, 16));
    CHECK_NEAR(nebel_image_estimate_noise(&bad), 0.0f, 1e-6f);

    /* RGBA8 conversion + PNG/JPEG/PNG16/TIFF16 memory & file round-trip + downsample + airlight + noise */
    NebelImage img = make_synthetic_scene(64, 48);
    uint8_t *rgba8 = (uint8_t *)malloc(64u * 48u * 4u);
    nebel_image_to_rgba8(&img, rgba8);
    NebelImage from8 = {0};
    CHECK(nebel_image_from_rgba8(&from8, rgba8, 64, 48));
    free(rgba8);
    CHECK(from8.width == 64 && from8.height == 48);
    nebel_image_free(&from8);

    uint8_t *png_buf = NULL, *jpg_buf = NULL, *png16_buf = NULL, *tif16_buf = NULL;
    size_t png_len = 0, jpg_len = 0, png16_len = 0, tif16_len = 0;
    CHECK(!nebel_image_encode_png16_mem(&bad, &png16_buf, &png16_len));
    CHECK(!nebel_image_encode_tiff16_mem(&bad, &tif16_buf, &tif16_len));
    CHECK(nebel_image_encode_png_mem(&img, &png_buf, &png_len));
    CHECK(png_buf && png_len > 64);
    CHECK(nebel_image_encode_jpg_mem(&img, 5, &jpg_buf, &jpg_len));
    CHECK(jpg_buf && jpg_len > 64);
    free(jpg_buf);
    CHECK(nebel_image_encode_jpg_mem(&img, 120, &jpg_buf, &jpg_len));
    CHECK(jpg_buf && jpg_len > 64);

    /* 16-bit RGBA PNG header (bit_depth=16 at offset 24, color_type=6 at offset 25) + decode */
    CHECK(nebel_image_encode_png16_mem(&img, &png16_buf, &png16_len));
    CHECK(png16_buf && png16_len > 64);
    CHECK(png16_buf[0] == 137 && png16_buf[1] == 'P' && png16_buf[2] == 'N' && png16_buf[3] == 'G');
    CHECK(png16_buf[24] == 16 && png16_buf[25] == 6);
    NebelImage dec16 = {0};
    CHECK(nebel_image_load_memory(&dec16, png16_buf, png16_len));
    CHECK(dec16.width == 64 && dec16.height == 48);
    nebel_image_free(&dec16);
    free(png16_buf);

    /* 16-bit RGB Baseline TIFF header ('I','I',42,0) + exact byte size */
    CHECK(nebel_image_encode_tiff16_mem(&img, &tif16_buf, &tif16_len));
    CHECK(tif16_buf && tif16_len == (size_t)(8 + 2 + 11 * 12 + 4 + 12 + 64 * 48 * 6));
    CHECK(tif16_buf[0] == 'I' && tif16_buf[1] == 'I' && tif16_buf[2] == 42 && tif16_buf[3] == 0);
    free(tif16_buf);

    NebelImage dec = {0};
    CHECK(nebel_image_load_memory(&dec, png_buf, png_len));
    CHECK(dec.width == 64 && dec.height == 48);
    nebel_image_free(&dec);
    free(png_buf);
    free(jpg_buf);

    CHECK(nebel_image_save_png(&img, "/tmp/nebel_unit_test.png"));
    CHECK(nebel_image_save_jpg(&img, "/tmp/nebel_unit_test.jpg", 90));
    CHECK(nebel_image_save_png16(&img, "/tmp/nebel_unit_test_16.png"));
    CHECK(nebel_image_save_tiff16(&img, "/tmp/nebel_unit_test_16.tiff"));
    CHECK(nebel_image_load_file(&dec, "/tmp/nebel_unit_test.png"));
    CHECK(dec.width == 64 && dec.height == 48);
    nebel_image_free(&dec);
    CHECK(nebel_image_load_file(&dec, "/tmp/nebel_unit_test_16.png"));
    CHECK(dec.width == 64 && dec.height == 48);
    nebel_image_free(&dec);
    CHECK(nebel_image_load_file(&dec, "/tmp/nebel_unit_test.jpg"));
    CHECK(dec.width == 64 && dec.height == 48);
    nebel_image_free(&dec);

    /* Downsample both no-op (larger max_dim) and shrinking */
    NebelImage ds1 = {0}, ds2 = {0};
    CHECK(nebel_image_downsample(&img, &ds1, 128));
    CHECK(ds1.width == 64 && ds1.height == 48);
    CHECK(nebel_image_downsample(&img, &ds2, 32));
    CHECK(ds2.width == 32 && ds2.height == 24);
    nebel_image_free(&ds1);
    nebel_image_free(&ds2);

    float sigma = nebel_image_estimate_noise(&img);
    CHECK(sigma > 0.0f && sigma <= 0.08f);

    float air_auto[3] = {0}, air_pt[3] = {0}, air_null[3] = {0};
    nebel_image_sample_airlight(NULL, 0.5f, 0.5f, air_null);
    CHECK(air_null[2] > air_null[0]);
    nebel_image_sample_airlight(&img, -1.0f, -1.0f, air_auto);
    CHECK(air_auto[2] > 0.5f);
    nebel_image_sample_airlight(&img, 0.5f, 0.2f, air_pt);
    CHECK(air_pt[2] > air_pt[0]);
    nebel_image_free(&img);
    nebel_image_free(NULL);
}

static void test_cv_depth_module(void) {
    NebelImage img = make_synthetic_scene(64, 48);
    size_t n = 64u * 48u;
    float *depth = (float *)calloc(n, sizeof(float));
    float *guide = (float *)calloc(n, sizeof(float));
    float *src_m = (float *)calloc(n, sizeof(float));
    float *dst_m = (float *)calloc(n, sizeof(float));

    CHECK(!nebel_guided_filter(NULL, src_m, dst_m, 64, 48, 3, 0.01f));
    CHECK(!nebel_guided_filter(guide, src_m, dst_m, 0, 48, 3, 0.01f));
    CHECK(!nebel_depth_estimate_classical(NULL, 0.4f, depth));
    CHECK(!nebel_depth_refine_external(&img, NULL, 8, 8, depth));

    /* Step edge test: guided filter preserves crisp boundary in guide */
    for (int y = 0; y < 48; y++) {
        for (int x = 0; x < 64; x++) {
            guide[y * 64 + x] = x < 32 ? 0.05f : 0.95f;
            src_m[y * 64 + x] = x < 34 ? 0.0f : 1.0f; /* Slightly bleeding mask */
        }
    }
    CHECK(nebel_guided_filter(guide, src_m, dst_m, 64, 48, 4, 1e-4f));
    CHECK(dst_m[24 * 64 + 10] < 0.05f);
    CHECK(dst_m[24 * 64 + 54] > 0.95f);
    CHECK(nebel_guided_filter(guide, src_m, dst_m, 64, 48, 0, 0.0f));

    /* Classical depth estimation: sky/horizon farther than bottom ground */
    CHECK(nebel_depth_estimate_classical(&img, 0.40f, depth));
    float top_d = depth[4 * 64 + 16];
    float bot_d = depth[44 * 64 + 16];
    CHECK(top_d > bot_d);

    /* External depth upsampling + RGB Guided Filter refinement */
    float raw_d[16 * 12];
    for (int y = 0; y < 12; y++) {
        for (int x = 0; x < 16; x++) raw_d[y * 16 + x] = (float)(11 - y);
    }
    CHECK(nebel_depth_refine_external(&img, raw_d, 16, 12, depth));
    CHECK(depth[2 * 64 + 32] > depth[45 * 64 + 32]);

    /* 3-channel RGB covariance Guided Filter snaps isoluminant color boundary */
    NebelImage iso = {0};
    CHECK(nebel_image_alloc(&iso, 64, 48));
    for (int y = 0; y < 48; y++) {
        for (int x = 0; x < 64; x++) {
            float *p = &iso.rgba[(y * 64 + x) * 4];
            if (x < 32) { p[0] = 0.60f; p[1] = 0.14f; p[2] = 0.10f; } /* Reddish ~0.23 luma */
            else        { p[0] = 0.06f; p[1] = 0.30f; p[2] = 0.10f; } /* Greenish ~0.23 luma */
            p[3] = 1.0f;
            src_m[y * 64 + x] = (x < 35) ? 0.10f : 0.90f;
        }
    }
    float luma_g[64 * 48], dst_luma[64 * 48];
    for (size_t i = 0; i < n; i++) {
        const float *p = &iso.rgba[i * 4u];
        luma_g[i] = sqrtf(0.2126f * p[0] + 0.7152f * p[1] + 0.0722f * p[2]);
    }
    CHECK(!nebel_guided_filter_rgb(NULL, src_m, dst_m, 3, 0.001f));
    CHECK(nebel_guided_filter_rgb(&iso, src_m, dst_m, 8, 1e-4f));
    CHECK(nebel_guided_filter(luma_g, src_m, dst_luma, 64, 48, 8, 1e-4f));
    CHECK(dst_m[24 * 64 + 12] < 0.20f);
    CHECK(dst_m[24 * 64 + 52] > 0.80f);
    CHECK(dst_m[24 * 64 + 31] < 0.18f);
    CHECK(dst_m[24 * 64 + 33] > dst_m[24 * 64 + 31] + 0.35f); /* Sharp snap right at isoluminant edge x=32 */
    CHECK((dst_m[24 * 64 + 33] - dst_m[24 * 64 + 31]) >
          (dst_luma[24 * 64 + 33] - dst_luma[24 * 64 + 31]) + 0.25f); /* RGB clearly beats scalar luma */
    nebel_image_free(&iso);

    /* Multi-scale PatchFusion least-squares affine tile stitching */
    float g_map[16 * 12];
    for (int y = 0; y < 12; y++) {
        for (int x = 0; x < 16; x++) g_map[y * 16 + x] = (float)x / 15.0f;
    }
    float t0_d[16 * 16], t1_d[16 * 16];
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            float u0 = ((float)x / 15.0f) * 0.6f;
            float u1 = 0.4f + ((float)x / 15.0f) * 0.6f;
            t0_d[y * 16 + x] = u0 * 2.4f + 0.35f; /* Arbitrary scale + offset */
            t1_d[y * 16 + x] = u1 * 0.4f - 0.10f;
        }
    }
    NebelDepthTile tiles[2] = {
        { t0_d, 16, 16, 0.0f, 0.0f, 0.6f, 1.0f },
        { t1_d, 16, 16, 0.4f, 0.0f, 1.0f, 1.0f }
    };
    CHECK(!nebel_depth_fuse_tiles(NULL, 16, 12, tiles, 2, 64, 48, depth));
    CHECK(nebel_depth_fuse_tiles(g_map, 16, 12, NULL, 0, 64, 48, depth));
    CHECK(nebel_depth_fuse_tiles(g_map, 16, 12, tiles, 2, 64, 48, depth));
    CHECK(depth[24 * 64 + 4] < 0.15f);
    CHECK(depth[24 * 64 + 60] > 0.85f);

    /* Interactive Depth Touch-Up brush (Closer & Farther) */
    for (size_t i = 0; i < n; i++) depth[i] = 0.60f;
    nebel_depth_paint_brush(depth, 64, 48, 0.5f, 0.5f, 0.52f, 0.5f, 0.15f, 1.0f, true);
    CHECK(depth[24 * 64 + 32] < 0.56f);
    CHECK_NEAR(depth[0], 0.60f, 1e-5f);
    float d_near = depth[24 * 64 + 32];
    nebel_depth_paint_brush(depth, 64, 48, 0.5f, 0.5f, 0.5f, 0.5f, 0.15f, 1.0f, false);
    CHECK(depth[24 * 64 + 32] > d_near + 0.02f);

    free(depth); free(guide); free(src_m); free(dst_m);
    nebel_image_free(&img);
}

static void test_brush_and_fog_module(void) {
    NebelBrushParams bp;
    nebel_brush_defaults(&bp);
    bp.radius = -1.0f; bp.opacity = 5.0f; bp.softness = 2.0f;
    nebel_brush_clamp(&bp);
    CHECK_NEAR(bp.radius, 0.005f, 1e-5f);
    CHECK_NEAR(bp.opacity, 1.0f, 1e-5f);
    CHECK_NEAR(bp.softness, 1.0f, 1e-5f);

    uint8_t mask[64 * 48];
    memset(mask, 0, sizeof(mask));
    bp.radius = 0.15f; bp.opacity = 0.9f; bp.softness = 0.6f;
    nebel_brush_stroke(mask, 64, 48, 0.2f, 0.5f, 0.8f, 0.5f, &bp, false);
    CHECK(mask[24 * 64 + 32] > 100);
    /* Single-point stroke (zero length) */
    nebel_brush_stroke(mask, 64, 48, 0.5f, 0.5f, 0.5f, 0.5f, &bp, false);
    uint8_t before_erase = mask[24 * 64 + 32];
    nebel_brush_stroke(mask, 64, 48, 0.4f, 0.5f, 0.6f, 0.5f, &bp, true);
    CHECK(mask[24 * 64 + 32] < before_erase);
    nebel_brush_stamp(NULL, 64, 48, 10, 10, 5, 0.5f, 0.5f, false);

    /* Adjustable soft edge: softness=0.0 stays crisp near rim; softness=1.0 feathers smoothly on paint & erase */
    uint8_t m_hard[64 * 48], m_soft[64 * 48];
    memset(m_hard, 0, sizeof(m_hard));
    memset(m_soft, 0, sizeof(m_soft));
    nebel_brush_stamp(m_hard, 64, 48, 32.0f, 24.0f, 12.0f, 1.0f, 0.0f, false);
    nebel_brush_stamp(m_soft, 64, 48, 32.0f, 24.0f, 12.0f, 1.0f, 1.0f, false);
    CHECK(m_hard[24 * 64 + 41] == 255);                      /* Hard edge stays full strength at r=9.5/12 */
    CHECK(m_soft[24 * 64 + 32] > m_soft[24 * 64 + 37]);      /* Soft paint tapers smoothly center -> mid */
    CHECK(m_soft[24 * 64 + 37] > m_soft[24 * 64 + 41]);      /* Soft paint tapers smoothly mid -> outer rim */
    CHECK(m_soft[24 * 64 + 41] < 40);
    /* Soft eraser tapers cleanly without a sharp ring */
    memset(m_soft, 255, sizeof(m_soft));
    nebel_brush_stamp(m_soft, 64, 48, 32.0f, 24.0f, 12.0f, 1.0f, 1.0f, true);
    CHECK(m_soft[24 * 64 + 32] < m_soft[24 * 64 + 37]);
    CHECK(m_soft[24 * 64 + 37] < m_soft[24 * 64 + 41]);
    CHECK(m_soft[24 * 64 + 41] > 215);

    /* Non-compounding stroke envelope: 40 overlapping slow-drag moves keep soft rim intact on paint & erase */
    uint8_t env_buf[64 * 48], bak_buf[64 * 48];
    bp.radius = 0.25f; bp.opacity = 0.85f; bp.softness = 1.0f;
    memset(m_soft, 0, sizeof(m_soft));
    memset(bak_buf, 0, sizeof(bak_buf));
    memset(env_buf, 0, sizeof(env_buf));
    for (int step = 0; step < 40; step++) {
        float u0 = 0.48f + (float)(step % 2) * 0.02f;
        float u1 = 0.50f - (float)(step % 2) * 0.02f;
        nebel_brush_stroke_envelope(m_soft, bak_buf, env_buf, 64, 48, u0, 0.5f, u1, 0.5f, &bp, false);
    }
    CHECK(m_soft[24 * 64 + 32] > 200);
    CHECK(m_soft[24 * 64 + 41] < 60); /* Outer feather rim NEVER hardened by slow dragging! */
    /* Same non-compounding soft rim on Eraser */
    memset(m_soft, 255, sizeof(m_soft));
    memset(bak_buf, 255, sizeof(bak_buf));
    memset(env_buf, 0, sizeof(env_buf));
    for (int step = 0; step < 40; step++) {
        float u0 = 0.48f + (float)(step % 2) * 0.02f;
        float u1 = 0.50f - (float)(step % 2) * 0.02f;
        nebel_brush_stroke_envelope(m_soft, bak_buf, env_buf, 64, 48, u0, 0.5f, u1, 0.5f, &bp, true);
    }
    CHECK(m_soft[24 * 64 + 32] < 55);
    CHECK(m_soft[24 * 64 + 41] > 195);
    nebel_brush_stroke_envelope(NULL, bak_buf, env_buf, 64, 48, 0.5f, 0.5f, 0.5f, 0.5f, &bp, false);

    /* Fog params clamp & math */
    NebelFogParams fp;
    nebel_fog_params_default(&fp);
    fp.density = 99.0f; fp.depth_min = 0.7f; fp.depth_max = 0.3f;
    fp.sun_anisotropy = 2.0f; fp.airlight[0] = -1.0f;
    nebel_fog_params_clamp(&fp);
    CHECK_NEAR(fp.density, 4.0f, 1e-5f);
    CHECK_NEAR(fp.depth_max, 0.7f, 1e-5f);
    CHECK_NEAR(fp.sun_anisotropy, 0.88f, 1e-5f);
    CHECK_NEAR(fp.airlight[0], 0.0f, 1e-5f);

    CHECK(nebel_henyey_greenstein(1.0f, 0.7f) > nebel_henyey_greenstein(-1.0f, 0.7f));
    float n1 = nebel_fbm2d(1.5f, 2.3f, 42);
    CHECK(n1 >= 0.0f && n1 <= 1.0f);

    /* Multi-layer linear-light rendering invariants */
    NebelImage img = make_synthetic_scene(64, 48);
    float depth[64 * 48];
    CHECK(nebel_depth_estimate_classical(&img, 0.40f, depth));

    NebelFogLayer layers[2];
    CHECK(nebel_fog_layer_init(&layers[0], "L1", 64, 48));
    CHECK(nebel_fog_layer_init(&layers[1], "L2", 64, 48));
    memset(layers[0].mask, 220, 64u * 48u);
    memset(layers[1].mask, 220, 64u * 48u);
    layers[0].params.depth_min = 0.0f; layers[0].params.depth_max = 1.0f;
    layers[1].params.depth_min = 0.0f; layers[1].params.depth_max = 0.8f;

    uint8_t prot[64 * 48];
    memset(prot, 0, sizeof(prot));
    for (int y = 22; y < 40; y++) {
        for (int x = 26; x < 38; x++) prot[y * 64 + x] = 255;
    }

    NebelImage out1 = {0}, out2 = {0}, out0 = {0};
    CHECK(!nebel_fog_render_cpu(NULL, depth, 64, 48, prot, 64, 48, layers, 1, 0.01f, &out1));
    CHECK(nebel_fog_render_cpu(&img, depth, 64, 48, prot, 64, 48, NULL, 0, 0.01f, &out0));
    CHECK(nebel_fog_render_cpu(&img, depth, 64, 48, prot, 64, 48, layers, 1, 0.01f, &out1));
    CHECK(nebel_fog_render_cpu(&img, depth, 64, 48, prot, 64, 48, layers, 2, 0.01f, &out2));

    /* Background dark valley lifts with 1 layer and lifts further with 2 layers */
    size_t bg_idx = (30u * 64u + 10u) * 4u;
    size_t fg_idx = (30u * 64u + 32u) * 4u;
    CHECK(out1.rgba[bg_idx] > img.rgba[bg_idx] + 0.10f);
    CHECK(out2.rgba[bg_idx] > out1.rgba[bg_idx] + 0.05f);
    /* Protected foreground silhouette remains substantially darker than fogged background */
    CHECK(out1.rgba[fg_idx] < out1.rgba[bg_idx] - 0.15f);

    nebel_fog_layer_clear_mask(&layers[0]);
    CHECK(layers[0].mask[0] == 0);
    nebel_fog_layer_free(&layers[0]);
    nebel_fog_layer_free(&layers[1]);
    nebel_image_free(&out0); nebel_image_free(&out1); nebel_image_free(&out2);
    nebel_image_free(&img);

    /* Shadow pooling bias: dark hollow gets thicker fog while bright rock gets lighter fog */
    NebelImage pool_img = {0};
    CHECK(nebel_image_alloc(&pool_img, 64, 48));
    float pool_depth[64 * 48];
    for (int y = 0; y < 48; y++) {
        for (int x = 0; x < 64; x++) {
            float *px = &pool_img.rgba[(y * 64 + x) * 4];
            float v = (x < 32) ? 0.04f : 0.85f;
            px[0] = v; px[1] = v; px[2] = v; px[3] = 1.0f;
            pool_depth[y * 64 + x] = 0.85f;
        }
    }
    NebelFogLayer pl;
    CHECK(nebel_fog_layer_init(&pl, "Pool", 64, 48));
    memset(pl.mask, 255, 64u * 48u);
    pl.params.density = 1.2f;
    pl.params.depth_min = 0.2f; pl.params.depth_max = 1.0f;
    pl.params.height_falloff = 0.0f;
    pl.params.noise_amount = 0.0f;
    pl.params.sun_strength = 0.0f;
    pl.params.bloom_amount = 0.0f;
    pl.params.god_rays = 0.0f;
    pl.params.grain_match = 0.0f;
    pl.params.edge_refine = 0.0f;
    pl.params.delight_strength = 0.0f;
    pl.params.fluid_flow = 0.0f;
    pl.params.airlight[0] = 0.35f; pl.params.airlight[1] = 0.35f; pl.params.airlight[2] = 0.35f;

    NebelImage out_nopool = {0}, out_pool = {0};
    pl.params.shadow_pool = 0.0f;
    CHECK(nebel_fog_render_cpu(&pool_img, pool_depth, 64, 48, NULL, 0, 0, &pl, 1, 0.0f, &out_nopool));
    pl.params.shadow_pool = 1.0f;
    CHECK(nebel_fog_render_cpu(&pool_img, pool_depth, 64, 48, NULL, 0, 0, &pl, 1, 0.0f, &out_pool));

    size_t dark_px = (24u * 64u + 12u) * 4u;
    size_t bright_px = (24u * 64u + 52u) * 4u;
    /* In the dark hollow, shadow_pool=1.0 thickens fog (higher lift toward airlight) */
    CHECK(out_pool.rgba[dark_px] > out_nopool.rgba[dark_px] + 0.02f);
    /* On the bright sunlit face, shadow_pool=1.0 thins fog (less shift from original 0.85) */
    CHECK(fabsf(out_pool.rgba[bright_px] - pool_img.rgba[bright_px]) <
          fabsf(out_nopool.rgba[bright_px] - pool_img.rgba[bright_px]) - 0.01f);
    nebel_image_free(&out_nopool);
    nebel_image_free(&out_pool);

    /* Intrinsic shadow softening (de-lighting) reduces dark-vs-bright shadow contrast inside thick fog */
    NebelImage dl_img = {0};
    CHECK(nebel_image_alloc(&dl_img, 64, 48));
    for (int y = 0; y < 48; y++) {
        for (int x = 0; x < 64; x++) {
            float *px = &dl_img.rgba[(y * 64 + x) * 4];
            float v = (x >= 26 && x <= 38 && y >= 18 && y <= 30) ? 0.04f : 0.72f;
            px[0] = v; px[1] = v; px[2] = v; px[3] = 1.0f;
        }
    }
    NebelImage out_nodl = {0}, out_dl = {0};
    pl.params.shadow_pool = 0.0f;
    pl.params.density = 1.4f;
    pl.params.delight_strength = 0.0f;
    CHECK(nebel_fog_render_cpu(&dl_img, pool_depth, 64, 48, NULL, 0, 0, &pl, 1, 0.0f, &out_nodl));
    pl.params.delight_strength = 1.0f;
    pl.params.fluid_flow = 0.7f;
    CHECK(nebel_fog_render_cpu(&dl_img, pool_depth, 64, 48, NULL, 0, 0, &pl, 1, 0.0f, &out_dl));
    size_t shadow_center = (24u * 64u + 32u) * 4u;
    CHECK(out_dl.rgba[shadow_center] > out_nodl.rgba[shadow_center] + 0.015f);
    nebel_image_free(&out_nodl);
    nebel_image_free(&out_dl);
    nebel_image_free(&dl_img);

    /* GPU/CPU parity: noise_seed modulo 10000 produces identical volumetric fBm output */
    NebelImage out_s1 = {0}, out_s2 = {0};
    pl.params.noise_amount = 0.8f;
    pl.params.noise_seed = 42317u;
    CHECK(nebel_fog_render_cpu(&pool_img, pool_depth, 64, 48, NULL, 0, 0, &pl, 1, 0.0f, &out_s1));
    pl.params.noise_seed = 2317u;
    CHECK(nebel_fog_render_cpu(&pool_img, pool_depth, 64, 48, NULL, 0, 0, &pl, 1, 0.0f, &out_s2));
    CHECK(memcmp(out_s1.rgba, out_s2.rgba, 64u * 48u * 4u * sizeof(float)) == 0);
    nebel_image_free(&out_s1);
    nebel_image_free(&out_s2);

    /* Crepuscular sunbeams: warm light shafts brighten fogged background while foreground stays protected */
    NebelImage ray_img = {0};
    CHECK(nebel_image_alloc(&ray_img, 64, 48));
    float ray_depth[64 * 48];
    for (int y = 0; y < 48; y++) {
        for (int x = 0; x < 64; x++) {
            float *px = &ray_img.rgba[(y * 64 + x) * 4];
            if (y < 16) {
                px[0] = 0.96f; px[1] = 0.94f; px[2] = 0.90f; /* Bright sunlit sky */
                ray_depth[y * 64 + x] = 0.92f;
            } else {
                px[0] = 0.06f; px[1] = 0.08f; px[2] = 0.07f; /* Valley */
                ray_depth[y * 64 + x] = (x >= 44 && x <= 56 && y >= 24) ? 0.10f : 0.82f;
            }
            px[3] = 1.0f;
        }
    }
    pl.params.shadow_pool = 0.0f;
    pl.params.sun_x = 0.50f; pl.params.sun_y = 0.10f;
    NebelImage out_norays = {0}, out_rays = {0};
    pl.params.god_rays = 0.0f;
    CHECK(nebel_fog_render_cpu(&ray_img, ray_depth, 64, 48, NULL, 0, 0, &pl, 1, 0.0f, &out_norays));
    pl.params.god_rays = 1.2f;
    CHECK(nebel_fog_render_cpu(&ray_img, ray_depth, 64, 48, NULL, 0, 0, &pl, 1, 0.0f, &out_rays));

    size_t valley_px = (30u * 64u + 32u) * 4u;
    size_t fg_occ_px = (32u * 64u + 50u) * 4u;
    CHECK(out_rays.rgba[valley_px] > out_norays.rgba[valley_px] + 0.05f);
    CHECK_NEAR(out_rays.rgba[fg_occ_px], out_norays.rgba[fg_occ_px], 1e-4f);

    /* High-res export (128x96) with work-res mask (64x48): unpainted top half has zero fog bleed */
    NebelImage hires = make_synthetic_scene(128, 96);
    NebelFogLayer hlayer;
    CHECK(nebel_fog_layer_init(&hlayer, "HiRes", 64, 48));
    for (int y = 32; y < 48; y++) memset(&hlayer.mask[y * 64], 220, 64);
    hlayer.params.depth_min = 0.0f; hlayer.params.bloom_amount = 0.5f; hlayer.params.edge_refine = 0.9f;
    NebelImage hires_out = {0};
    CHECK(nebel_fog_render_cpu(&hires, ray_depth, 64, 48, NULL, 0, 0, &hlayer, 1, 0.0f, &hires_out));
    for (int y = 0; y < 40; y++) {
        size_t i = ((size_t)y * 128u + 64u) * 4u;
        CHECK_NEAR(hires_out.rgba[i], hires.rgba[i], 1e-5f);
    }
    nebel_fog_layer_free(&hlayer);
    nebel_image_free(&hires);
    nebel_image_free(&hires_out);

    /* Volumetric structure modes (Option A: 3D Billows, Option B: Fine Wisps, Hybrid A+B, Classic Smooth) */
    NebelImage struct_tex = {0};
    char stex_path[384];
    CHECK(!nebel_image_load_raw(&struct_tex, "/nonexistent/missing_tex.png"));
    CHECK(nebel_path_join_asset(NEBEL_SOURCE_DIR, "assets/textures/fog_structure.png", stex_path, sizeof(stex_path)));
    CHECK(nebel_image_load_raw(&struct_tex, stex_path));
    CHECK(struct_tex.width == 256 && struct_tex.height == 256);

    NebelImage dark_bg = {0};
    CHECK(nebel_image_alloc(&dark_bg, 64, 48));
    float flat_d[64 * 48];
    for (int i = 0; i < 64 * 48; i++) {
        dark_bg.rgba[i * 4 + 0] = 0.04f;
        dark_bg.rgba[i * 4 + 1] = 0.05f;
        dark_bg.rgba[i * 4 + 2] = 0.06f;
        dark_bg.rgba[i * 4 + 3] = 1.0f;
        flat_d[i] = 0.85f;
    }
    NebelFogLayer sl;
    CHECK(nebel_fog_layer_init(&sl, "StructTest", 64, 48));
    memset(sl.mask, 255, 64u * 48u);
    sl.params.density = 1.6f;
    sl.params.depth_min = 0.2f; sl.params.depth_max = 1.0f;
    sl.params.height_falloff = 0.0f;
    sl.params.noise_amount = 0.85f;
    sl.params.noise_scale = 5.5f;
    sl.params.bloom_amount = 0.0f;
    sl.params.god_rays = 0.0f;
    sl.params.grain_match = 0.0f;
    sl.params.edge_refine = 0.0f;
    sl.params.fluid_flow = 0.0f;
    NebelRenderQuality sq = { 10, 0, 0, &struct_tex, false };

    NebelImage m_out[4] = { {0}, {0}, {0}, {0} };
    float m_var[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    for (int mode = 0; mode < 4; mode++) {
        sl.params.struct_procedural = (mode & 1) != 0;
        sl.params.struct_texture    = (mode & 2) != 0;
        CHECK(nebel_fog_render_cpu_ex(&dark_bg, flat_d, 64, 48, NULL, 0, 0, &sl, 1, 0.0f, &sq, &m_out[mode]));
        double mean = 0.0, var = 0.0;
        for (int i = 0; i < 64 * 48; i++) mean += m_out[mode].rgba[i * 4];
        mean /= (64.0 * 48.0);
        for (int i = 0; i < 64 * 48; i++) {
            double d = m_out[mode].rgba[i * 4] - mean;
            var += d * d;
        }
        m_var[mode] = (float)(var / (64.0 * 48.0));
    }
    /* Option A (1), Option B (2), and Hybrid A+B (3) all exhibit dramatically stronger structure than Smooth (0) */
    CHECK(m_var[1] > m_var[0] * 1.5f);
    CHECK(m_var[2] > m_var[0] * 1.5f);
    CHECK(m_var[3] > m_var[0] * 1.5f);
    CHECK(memcmp(m_out[3].rgba, m_out[1].rgba, 64u * 48u * 4u * sizeof(float)) != 0);
    CHECK(memcmp(m_out[3].rgba, m_out[2].rgba, 64u * 48u * 4u * sizeof(float)) != 0);
    for (int mode = 0; mode < 4; mode++) nebel_image_free(&m_out[mode]);
    nebel_fog_layer_free(&sl);
    nebel_image_free(&dark_bg);
    nebel_image_free(&struct_tex);

    nebel_fog_layer_free(&pl);
    nebel_image_free(&pool_img);
    nebel_image_free(&ray_img);
    nebel_image_free(&out_norays);
    nebel_image_free(&out_rays);
}

static void test_undo_touch_ui_manifest(void) {
    /* Undo stack including wrap-around beyond NEBEL_MAX_UNDO */
    NebelUndoStack st;
    nebel_undo_init(&st);
    CHECK(!nebel_undo_can_undo(&st));
    CHECK(!nebel_undo_can_redo(&st));

    NebelFogLayer layers[2];
    CHECK(nebel_fog_layer_init(&layers[0], "Base", 8, 8));
    uint8_t prot[64] = {0};
    for (int i = 0; i < NEBEL_MAX_UNDO + 3; i++) {
        layers[0].mask[0] = (uint8_t)i;
        CHECK(nebel_undo_push(&st, layers, 1, 0, prot, 8, 8));
    }
    CHECK(nebel_undo_can_undo(&st));
    int lc = 1, act = 0;
    CHECK(nebel_undo_apply(&st, -1, layers, &lc, &act, prot, 8, 8));
    CHECK(layers[0].mask[0] == (uint8_t)(NEBEL_MAX_UNDO + 1));
    CHECK(nebel_undo_can_redo(&st));
    CHECK(nebel_undo_apply(&st, 1, layers, &lc, &act, prot, 8, 8));
    CHECK(layers[0].mask[0] == (uint8_t)(NEBEL_MAX_UNDO + 2));
    /* Pushing after undo truncates redo */
    CHECK(nebel_undo_apply(&st, -1, layers, &lc, &act, prot, 8, 8));
    layers[0].mask[0] = 99;
    CHECK(nebel_undo_push(&st, layers, 1, 0, prot, 8, 8));
    CHECK(!nebel_undo_can_redo(&st));
    CHECK(!nebel_undo_apply(&st, 1, layers, &lc, &act, prot, 8, 8));
    nebel_fog_layer_free(&layers[0]);
    nebel_undo_free(&st);

    /* Touch gesture recognizer: 1-finger stroke, 2-finger cancel+pinch, 2-tap undo, 3-tap redo */
    NebelTouchState ts;
    nebel_touch_init(&ts);
    nebel_touch_update_viewport(&ts, 1280, 760);
    CHECK(!ts.touch_mode);
    nebel_touch_update_viewport(&ts, 390, 844);
    CHECK(ts.touch_mode);

    NebelGestureAction a = nebel_touch_finger_down(&ts, 1, 100, 100, 10);
    CHECK(a.type == NEBEL_GESTURE_STROKE_BEGIN);
    a = nebel_touch_finger_move(&ts, 1, 120, 110, 20);
    CHECK(a.type == NEBEL_GESTURE_STROKE_MOVE);
    a = nebel_touch_finger_up(&ts, 1, 120, 110, 30);
    CHECK(a.type == NEBEL_GESTURE_STROKE_END);

    /* 2nd finger cancels tentative stroke and triggers pinch zoom */
    a = nebel_touch_finger_down(&ts, 1, 100, 100, 100);
    CHECK(a.type == NEBEL_GESTURE_STROKE_BEGIN);
    a = nebel_touch_finger_down(&ts, 2, 200, 100, 115);
    CHECK(a.type == NEBEL_GESTURE_STROKE_CANCEL);
    a = nebel_touch_finger_move(&ts, 2, 300, 100, 150);
    CHECK(a.type == NEBEL_GESTURE_ZOOM_PAN && a.zoom_scale > 1.5f);
    nebel_touch_finger_up(&ts, 1, 100, 100, 600);
    a = nebel_touch_finger_up(&ts, 2, 300, 100, 610);
    CHECK(a.type == NEBEL_GESTURE_NONE);

    /* 2-finger quick tap -> undo */
    nebel_touch_finger_down(&ts, 1, 100, 100, 1000);
    nebel_touch_finger_down(&ts, 2, 160, 100, 1010);
    nebel_touch_finger_up(&ts, 1, 102, 100, 1090);
    a = nebel_touch_finger_up(&ts, 2, 162, 100, 1100);
    CHECK(a.type == NEBEL_GESTURE_TAP_UNDO);

    /* 3-finger quick tap -> redo */
    nebel_touch_finger_down(&ts, 1, 100, 100, 2000);
    nebel_touch_finger_down(&ts, 2, 140, 100, 2005);
    nebel_touch_finger_down(&ts, 3, 180, 100, 2010);
    nebel_touch_finger_up(&ts, 1, 100, 100, 2090);
    nebel_touch_finger_up(&ts, 2, 140, 100, 2095);
    a = nebel_touch_finger_up(&ts, 3, 180, 100, 2100);
    CHECK(a.type == NEBEL_GESTURE_TAP_REDO);

    /* UI immediate-mode hit testing */
    NebelUiState ui;
    nebel_ui_init(&ui);
    nebel_ui_begin_frame(&ui, 800, 600, 50, 20, true, true, false);
    nebel_ui_panel(&ui, 0, 0, 800, 44, 0.1f, 0.1f, 0.1f, 1.0f);
    CHECK(!nebel_ui_button(&ui, 1, 10, 5, 80, 30, "Open", false, 4));
    float sval = 1.0f;
    CHECK(nebel_ui_slider(&ui, 2, 10, 10, 100, 30, "Density", &sval, 0.0f, 4.0f));
    nebel_ui_ring(&ui, 400, 300, 30, 1, 1, 1, 0.8f);
    nebel_ui_end_frame(&ui);
    CHECK(ui.pointer_over_ui && ui.cmd_count > 4);

    /* Release on button triggers click */
    nebel_ui_begin_frame(&ui, 800, 600, 50, 20, true, true, false);
    nebel_ui_button(&ui, 7, 10, 5, 80, 30, "Go", true, -1);
    nebel_ui_end_frame(&ui);
    nebel_ui_begin_frame(&ui, 800, 600, 50, 20, false, false, true);
    CHECK(nebel_ui_button(&ui, 7, 10, 5, 80, 30, "Go", false, -1));
    CHECK(ui.last_hovered);
    nebel_ui_end_frame(&ui);

    /* Checkbox widget: unchecked idle, hover+press+release click, checked state */
    nebel_ui_begin_frame(&ui, 800, 600, 40, 20, true, true, false);
    CHECK(!nebel_ui_checkbox(&ui, 12, 10, 10, 120, 22, "3D Billows", false));
    CHECK(!nebel_ui_checkbox(&ui, 13, 140, 10, 120, 22, "Fine Wisps", true));
    nebel_ui_end_frame(&ui);
    nebel_ui_begin_frame(&ui, 800, 600, 40, 20, false, false, true);
    CHECK(nebel_ui_checkbox(&ui, 12, 10, 10, 120, 22, "3D Billows", true));
    CHECK(ui.last_hovered && ui.pointer_over_ui);
    nebel_ui_end_frame(&ui);

    /* UTF-8 codepoint counting, accent button, progress bar & viewport-clamped German/Polish tooltip */
    CHECK(nebel_utf8_char_count("Größe Łódź") == 10);
    CHECK(nebel_utf8_char_count(NULL) == 0);
    nebel_ui_begin_frame(&ui, 640, 400, 630, 390, false, false, false);
    nebel_ui_accent_button(&ui, 9, 550, 360, 86, 30, "Rendern *", true, -1);
    nebel_ui_accent_button(&ui, 10, 450, 360, 86, 30, "Renderuj", false, -1);
    nebel_ui_progress_bar(&ui, 10, 370, 300, 20, 0.55f, "Berechne HD-Tiefe...");
    nebel_ui_tooltip(&ui, "Verlustfreies 16-Bit-TIFF für Lightroom, Darktable & Druck (Größe Łódź)\nZweite Zeile");
    nebel_ui_end_frame(&ui);
    CHECK(ui.cmd_count > 6);
    for (int i = 0; i < ui.cmd_count; i++) {
        if (ui.cmds[i].type == NEBEL_UI_CMD_RECT) {
            CHECK(ui.cmds[i].x >= 0.0f && ui.cmds[i].x + ui.cmds[i].w <= 641.0f);
            CHECK(ui.cmds[i].y >= 0.0f && ui.cmds[i].y + ui.cmds[i].h <= 401.0f);
        }
    }

    /* Manifest & path traversal safety */
    CHECK(nebel_path_is_safe("assets/shaders/fog_layer.frag"));
    CHECK(!nebel_path_is_safe(NULL));
    CHECK(!nebel_path_is_safe(""));
    CHECK(!nebel_path_is_safe("/etc/passwd"));
    CHECK(!nebel_path_is_safe("../secret.lua"));
    CHECK(!nebel_path_is_safe("assets/../secret"));
    CHECK(!nebel_path_is_safe("C:\\windows\\win.ini"));
    char joined[128];
    CHECK(nebel_path_join_asset(".", "scripts/main.lua", joined, sizeof(joined)));
    CHECK(strcmp(joined, "./scripts/main.lua") == 0);
    CHECK(nebel_path_join_asset("", "scripts/main.lua", joined, sizeof(joined)));
    CHECK(!nebel_path_join_asset(".", "../bad", joined, sizeof(joined)));

    const char *mjson = "{\"files\":[\"scripts/main.lua\",\"../evil\",\"assets/a.png\"]}";
    char parsed[8][NEBEL_PATH_MAX];
    int cnt = nebel_manifest_parse(mjson, parsed, 8);
    CHECK(cnt == 2);
    CHECK(strcmp(parsed[0], "scripts/main.lua") == 0);
    CHECK(strcmp(parsed[1], "assets/a.png") == 0);
    CHECK(nebel_manifest_parse("{}", parsed, 8) == 0);
}

static void test_app_and_lua_bridge(void) {
    NebelAppState app;
    nebel_app_init(&app, NEBEL_SOURCE_DIR);
    NebelImage img = make_synthetic_scene(64, 48);
    CHECK(nebel_app_load_image(&app, &img));
    nebel_image_free(&img);

    /* Layer param get/set + unknown key */
    const char *keys[] = {
        "density", "height_falloff", "horizon_y", "depth_min", "depth_max",
        "airlight_r", "airlight_g", "airlight_b", "sun_x", "sun_y",
        "sun_strength", "sun_anisotropy", "noise_scale", "noise_amount",
        "bloom_amount", "god_rays", "shadow_pool",
        "grain_match", "edge_refine", "noise_seed",
        "struct_procedural", "struct_texture", "visible"
    };
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        CHECK(nebel_app_set_layer_param(&app, 0, keys[i], 0.5f));
        float out = -1.0f;
        CHECK(nebel_app_get_layer_param(&app, 0, keys[i], &out));
    }
    float dummy = 0.0f;
    CHECK(!nebel_app_set_layer_param(&app, 0, "nope", 1.0f));
    CHECK(!nebel_app_get_layer_param(&app, 0, "nope", &dummy));

    /* Auto-anchored brush depth samples 5x5 local depth on Fog stroke begin */
    for (int i = 0; i < app.work_img.width * app.work_img.height; i++) {
        int x = i % app.work_img.width;
        app.depth_map[i] = (x > app.work_img.width / 2) ? 0.80f : 0.20f;
    }
    app.layers[0].params.depth_min = 0.10f;
    app.layers[0].params.depth_max = 1.00f;
    app.active_tool = NEBEL_TOOL_FOG;
    app.auto_depth_brush = true;
    nebel_app_stroke_begin(&app, 0.80f, 0.50f);
    nebel_app_stroke_end(&app);
    CHECK_NEAR(app.layers[0].params.depth_min, 0.66f, 0.02f);
    app.auto_depth_brush = false;

    /* 16-bit PNG & TIFF app export wrappers (valid & error paths) */
    CHECK(!nebel_app_export_png16(NULL, "/tmp/bad.png"));
    CHECK(!nebel_app_export_tiff16(NULL, "/tmp/bad.tiff"));
    CHECK(nebel_app_export_png16(&app, "/tmp/nebel_app_unit_16.png"));
    CHECK(nebel_app_export_tiff16(&app, "/tmp/nebel_app_unit_16.tiff"));

    /* Add/select/remove layer + sun tool + stroke cancel */
    int l2 = nebel_app_add_layer(&app, "Ridge Haze");
    CHECK(l2 == 1 && app.layer_count == 2);
    CHECK(nebel_app_select_layer(&app, 0));
    app.active_tool = NEBEL_TOOL_SUN;
    nebel_app_stroke_begin(&app, 0.3f, 0.2f);
    nebel_app_stroke_move(&app, 0.4f, 0.25f);
    nebel_app_stroke_end(&app);
    CHECK_NEAR(app.layers[0].params.sun_x, 0.4f, 1e-4f);

    app.active_tool = NEBEL_TOOL_FOG;
    nebel_app_stroke_begin(&app, 0.5f, 0.5f);
    nebel_app_stroke_cancel(&app);
    CHECK(app.layers[0].mask[24 * 64 + 32] == 0);

    CHECK(nebel_app_remove_layer(&app, 1));
    CHECK(app.layer_count == 1);
    CHECK(!nebel_app_remove_layer(&app, 0)); /* Cannot remove last layer */

    /* Lua bridge full coverage */
    NebelLuaBridge lua;
    CHECK(nebel_lua_init(&lua, &app));
    CHECK(nebel_lua_reload(&lua));
    CHECK(nebel_lua_apply_preset(&lua, "White Stillness"));
    CHECK(!app.layers[0].params.struct_procedural && !app.layers[0].params.struct_texture);
    CHECK(nebel_lua_apply_preset(&lua, "Birch Silence"));
    CHECK(app.layers[0].params.struct_procedural && !app.layers[0].params.struct_texture);
    CHECK(nebel_lua_apply_preset(&lua, "Autumn Veil"));
    CHECK(app.layers[0].params.struct_procedural && app.layers[0].params.struct_texture);
    CHECK(nebel_lua_apply_preset(&lua, "River Drift"));
    CHECK(app.layers[0].params.height_falloff > 3.0f);
    CHECK(nebel_lua_apply_preset(&lua, "Morning Valley"));
    CHECK(app.layers[0].params.struct_procedural && app.layers[0].params.struct_texture);
    CHECK(!nebel_lua_apply_preset(&lua, "Nonexistent Preset"));

    /* Exercise Lua API surface directly */
    const char *script =
        "assert(nebel.layers.count() >= 1)\n"
        "local idx = nebel.layers.add('Extra')\n"
        "assert(idx == 2)\n"
        "assert(nebel.layers.name(idx) == 'Extra')\n"
        "assert(nebel.layers.name(99) == nil)\n"
        "assert(nebel.layers.select(idx))\n"
        "assert(nebel.layers.set(idx, 'density', 1.7))\n"
        "assert(math.abs(nebel.layers.get(idx, 'density') - 1.7) < 0.01)\n"
        "assert(nebel.layers.set(idx, 'god_rays', 0.8))\n"
        "assert(nebel.layers.set(idx, 'shadow_pool', 0.6))\n"
        "assert(nebel.layers.get(idx, 'bad_key') == nil)\n"
        "assert(nebel.layers.clear(idx))\n"
        "assert(nebel.layers.remove(idx))\n"
        "assert(nebel.brush.set_tool('protect'))\n"
        "assert(nebel.brush.get_tool() == 'protect')\n"
        "assert(not nebel.brush.set_tool('invalid'))\n"
        "nebel.brush.set_auto_depth(true); assert(nebel.brush.get_auto_depth())\n"
        "nebel.brush.set_auto_depth(false); assert(not nebel.brush.get_auto_depth())\n"
        "nebel.brush.set_radius(0.12); assert(math.abs(nebel.brush.get_radius()-0.12)<0.01)\n"
        "nebel.brush.set_opacity(0.7); assert(math.abs(nebel.brush.get_opacity()-0.7)<0.01)\n"
        "nebel.brush.set_softness(0.5); assert(math.abs(nebel.brush.get_softness()-0.5)<0.01)\n"
        "nebel.brush.stroke_begin(0.2, 0.2); nebel.brush.stroke_move(0.3, 0.3); nebel.brush.stroke_end()\n"
        "nebel.view.set_zoom(2.0); assert(nebel.view.zoom() == 2.0)\n"
        "nebel.view.pan(10, -5); nebel.view.reset(); assert(nebel.view.zoom() == 1.0)\n"
        "nebel.view.set_split(true, 0.4); assert(nebel.view.split_enabled())\n"
        "assert(math.abs(nebel.view.split_pos() - 0.4) < 0.01)\n"
        "assert(nebel.view.can_undo()); assert(nebel.view.undo()); assert(nebel.view.redo())\n"
        "nebel.view.trigger_auto_depth(); nebel.view.sample_airlight(-1, -1)\n"
        "nebel.view.set_show_depth(true); assert(nebel.view.show_depth())\n"
        "nebel.view.set_show_depth(false); assert(not nebel.view.show_depth())\n"
        "nebel.view.set_status('ok'); assert(nebel.view.status() == 'ok')\n"
        "local cx,cy,cw,ch = nebel.view.canvas_rect(); assert(cw > 0 and ch > 0)\n"
        "nebel.io.open_photo(); nebel.io.export_png(); nebel.io.export_jpg(90)\n"
        "nebel.io.export_png16(); nebel.io.export_tiff16(); nebel.io.reload_scripts()\n"
        "assert(not nebel.io.load_sample('../bad.png'))\n"
        "nebel.audio.set_muted(true); assert(nebel.audio.is_muted())\n"
        "nebel.audio.set_muted(false); nebel.audio.play('assets/sounds/ui_click.wav', 0.5)\n"
        "local vw, vh = nebel.ui.viewport_size(); local mx, my = nebel.ui.pointer_pos()\n";
    CHECK(nebel_lua_eval(&lua, script));
    CHECK(app.req_export_png16 && app.req_export_tiff16);
    app.req_export_png16 = false;
    app.req_export_tiff16 = false;

    /* Memory load (valid & invalid), bad file load, classical depth recompute, layer-count undo */
    CHECK(!nebel_app_load_image_file(&app, "/nonexistent/nebel_missing.png"));
    uint8_t bad_bytes[4] = {0, 1, 2, 3};
    CHECK(!nebel_app_load_image_mem(&app, bad_bytes, sizeof(bad_bytes)));
    uint8_t *enc_png = NULL;
    size_t enc_len = 0;
    CHECK(nebel_image_encode_png_mem(&app.orig_img, &enc_png, &enc_len));
    CHECK(nebel_app_load_image_mem(&app, enc_png, enc_len));
    free(enc_png);
    app.dirty_masks_gpu = false;
    CHECK(nebel_app_set_layer_param(&app, 0, "edge_refine", 0.6f));
    CHECK(app.dirty_masks_gpu);
    CHECK(nebel_app_compute_classical_depth(&app));

    /* Undo/redo across adding and removing a second fog layer */
    CHECK(nebel_app_add_layer(&app, "Upper Haze") == 1);
    CHECK(app.layer_count == 2);
    CHECK(nebel_app_undo(&app));
    CHECK(app.layer_count == 1);
    CHECK(nebel_app_redo(&app));
    CHECK(app.layer_count == 2);

    /* Safe error isolation: bad Lua never crashes C (including inside callbacks) */
    CHECK(!nebel_lua_eval(&lua, "error('intentional boom')"));
    CHECK(lua.last_error[0] != '\0');
    CHECK(!nebel_lua_load_file(&lua, "../escape.lua"));
    CHECK(!nebel_lua_load_file(&lua, "scripts/does_not_exist.lua"));
    CHECK(nebel_lua_eval(&lua, "function on_ui() error('ui boom') end"));
    CHECK(!nebel_lua_on_ui(&lua, 100, 100));
    CHECK(nebel_lua_eval(&lua, "on_ui = nil; on_key = nil; apply_preset = nil"));
    CHECK(nebel_lua_on_ui(&lua, 100, 100));
    CHECK(nebel_lua_on_key(&lua, "B", false, false));
    CHECK(!nebel_lua_apply_preset(&lua, "Morning Valley"));
    CHECK(nebel_lua_eval(&lua, "function on_key() error('k') end; function apply_preset() error('p') end"));
    CHECK(!nebel_lua_on_key(&lua, "B", false, false));
    CHECK(!nebel_lua_apply_preset(&lua, "Morning Valley"));
    CHECK(nebel_lua_reload(&lua));

    /* UI + Keyboard hooks */
    nebel_ui_begin_frame(&app.ui, 1280, 760, 600, 400, false, false, false);
    CHECK(nebel_lua_on_ui(&lua, 1280, 760));
    nebel_ui_end_frame(&app.ui);
    CHECK(nebel_lua_on_key(&lua, "A", false, false));
    CHECK(app.auto_depth_brush);
    CHECK(nebel_lua_on_key(&lua, "A", false, false));
    CHECK(!app.auto_depth_brush);
    CHECK(nebel_lua_on_key(&lua, "B", false, false));
    CHECK(nebel_lua_on_key(&lua, "D", false, false));
    CHECK(nebel_lua_on_key(&lua, "D", false, false));
    CHECK(nebel_lua_on_key(&lua, "E", false, false));
    CHECK(nebel_lua_on_key(&lua, "P", false, false));
    CHECK(nebel_lua_on_key(&lua, "R", false, false));
    CHECK(nebel_lua_on_key(&lua, "S", false, false));
    CHECK(nebel_lua_on_key(&lua, "[", false, false));
    CHECK(nebel_lua_on_key(&lua, "]", false, false));
    CHECK(nebel_lua_on_key(&lua, "SPACE", false, false));
    CHECK(nebel_lua_on_key(&lua, "Z", true, false));
    CHECK(nebel_lua_on_key(&lua, "Z", true, true));
    CHECK(nebel_lua_on_key(&lua, "Y", true, false));
    CHECK(nebel_lua_on_key(&lua, "0", false, false));
    CHECK(nebel_lua_on_key(&lua, "M", false, false));
    CHECK(nebel_lua_on_key(&lua, "N", false, false));
    CHECK(nebel_lua_on_key(&lua, "F", false, false));
    CHECK(nebel_lua_on_key(&lua, "ENTER", false, false));
    CHECK(nebel_lua_on_key(&lua, "ESC", false, false));
    CHECK(nebel_lua_on_key(&lua, "F1", false, false));
    CHECK(nebel_lua_on_key(&lua, "F5", false, false));

    /* 3-tier render budgets across Desktop / Web Desktop / Web Mobile x Fast / Studio / Ultra */
    const NebelPlatformTier tiers[3] = { NEBEL_TIER_DESKTOP, NEBEL_TIER_WEB_DESKTOP, NEBEL_TIER_WEB_MOBILE };
    const NebelQualityPreset quals[3] = { NEBEL_QUALITY_FAST, NEBEL_QUALITY_STUDIO, NEBEL_QUALITY_ULTRA };
    for (int ti = 0; ti < 3; ti++) {
        nebel_app_set_platform_tier(&app, tiers[ti]);
        for (int qi = 0; qi < 3; qi++) {
            nebel_app_set_quality(&app, quals[qi]);
            int s = 0, sl = 0, sh = 0, fl = 0, tg = 0;
            nebel_app_get_render_budget(&app, &s, &sl, &sh, &fl, &tg);
            CHECK(s >= 1 && sl >= 6 && sh >= 4 && fl >= 2 && tg >= 1);
        }
    }
    nebel_app_set_platform_tier(&app, NEBEL_TIER_DESKTOP);
    nebel_app_set_quality(&app, NEBEL_QUALITY_STUDIO);
    nebel_app_set_gpu_backend(&app, "OpenGL 3.3 + CUDA");
    nebel_app_set_lang(&app, "de"); CHECK(strcmp(app.lang, "de") == 0);
    nebel_app_set_lang(&app, "pl"); CHECK(strcmp(app.lang, "pl") == 0);
    nebel_app_set_lang(&app, "xx"); CHECK(strcmp(app.lang, "en") == 0);

    /* Mark -> Render -> Cancel -> PatchFusion HD Depth -> Depth Brush strokes */
    app.depth_is_hd = false;
    nebel_app_render_start(&app);
    CHECK(app.render_phase == NEBEL_PHASE_DEPTH && app.req_hd_depth);
    float fg_d[8 * 8], ft_d[8 * 8];
    for (int i = 0; i < 64; i++) { fg_d[i] = (float)i / 63.0f; ft_d[i] = fg_d[i] * 1.5f + 0.2f; }
    NebelDepthTile ft = { ft_d, 8, 8, 0.0f, 0.0f, 1.0f, 1.0f };
    CHECK(nebel_app_set_external_depth_fused(&app, fg_d, 8, 8, &ft, 1));
    CHECK(app.depth_is_hd && app.render_phase == NEBEL_PHASE_FLUID);
    nebel_app_render_cancel(&app);
    CHECK(app.render_phase == NEBEL_PHASE_MARK && app.render_dirty);
    nebel_app_render_start(&app);
    CHECK(app.render_phase == NEBEL_PHASE_FLUID);
    nebel_app_render_cancel(&app);

    /* Depth Closer / Farther brush strokes */
    app.active_tool = NEBEL_TOOL_DEPTH_NEAR;
    nebel_app_stroke_begin(&app, 0.5f, 0.5f);
    nebel_app_stroke_move(&app, 0.55f, 0.5f);
    nebel_app_stroke_end(&app);
    app.active_tool = NEBEL_TOOL_DEPTH_FAR;
    nebel_app_stroke_begin(&app, 0.5f, 0.5f);
    nebel_app_stroke_move(&app, 0.45f, 0.5f);
    nebel_app_stroke_end(&app);

    /* Lua v3 render/platform/ui APIs + complete EN / DE / PL locale key parity */
    const char *v3_lua =
        "assert(nebel.platform.set_tier('web_desktop') and nebel.platform.tier() == 'web_desktop')\n"
        "assert(nebel.platform.set_tier('web_mobile') and nebel.platform.tier() == 'web_mobile')\n"
        "assert(nebel.platform.set_tier('desktop') and nebel.platform.tier() == 'desktop')\n"
        "assert(not nebel.platform.set_tier('invalid'))\n"
        "assert(#nebel.platform.gpu_backend() > 0)\n"
        "assert(nebel.render.set_quality('fast') and nebel.render.quality() == 'fast')\n"
        "assert(nebel.render.set_quality('ultra') and nebel.render.quality() == 'ultra')\n"
        "assert(nebel.render.set_quality('studio') and nebel.render.quality() == 'studio')\n"
        "assert(not nebel.render.set_quality('invalid'))\n"
        "nebel.render.start(); assert(nebel.render.phase() ~= 'mark')\n"
        "nebel.render.cancel(); assert(nebel.render.phase() == 'mark' and nebel.render.is_dirty())\n"
        "local sd, st = nebel.render.samples(); assert(st >= 1 and nebel.render.progress() >= 0)\n"
        "assert(nebel.brush.set_tool('depth_near') and nebel.brush.get_tool() == 'depth_near')\n"
        "assert(nebel.brush.set_tool('depth_far') and nebel.brush.get_tool() == 'depth_far')\n"
        "assert(nebel.brush.set_tool('fog'))\n"
        "nebel.view.set_show_mask(true); assert(nebel.view.show_mask())\n"
        "nebel.view.set_show_mask(false); assert(not nebel.view.show_mask())\n"
        "assert(not nebel.view.show_zone())\n"
        "nebel.view.set_show_zone(true); assert(nebel.view.show_zone())\n"
        "nebel.view.set_show_zone(false); assert(not nebel.view.show_zone())\n"
        "assert(type(nebel.view.is_hd_depth()) == 'boolean')\n"
        "assert(nebel.layers.set(1, 'fluid_flow', 0.7) and nebel.layers.set(1, 'delight_strength', 0.5))\n"
        "assert(math.abs(nebel.layers.get(1, 'fluid_flow') - 0.7) < 0.01)\n"
        "assert(math.abs(nebel.layers.get(1, 'delight_strength') - 0.5) < 0.01)\n"
        "nebel.platform.open_help('de')\n"
        "local i18n = require('i18n')\n"
        "local en = i18n.get_table('en'); local de = i18n.get_table('de'); local pl = i18n.get_table('pl')\n"
        "assert(en and de and pl)\n"
        "for k, v in pairs(en) do\n"
        "  assert(type(de[k]) == 'string' and #de[k] > 0, 'Missing DE key: ' .. k)\n"
        "  assert(type(pl[k]) == 'string' and #pl[k] > 0, 'Missing PL key: ' .. k)\n"
        "end\n"
        "local pr = require('presets')\n"
        "assert(#pr.order >= 8)\n"
        "for _, pn in ipairs(pr.order) do\n"
        "  assert(pr.presets[pn] and en[pr.label_keys[pn]] and en[pr.tip_keys[pn]], 'Invalid preset: ' .. pn)\n"
        "end\n"
        "i18n.set_lang('de'); assert(i18n.lang() == 'de'); assert(i18n.cycle() == 'pl'); assert(i18n.cycle() == 'en')\n";
    CHECK(nebel_lua_eval(&lua, v3_lua));

    /* Exercise Lua UI drawing in DE and PL + progress bar + tooltip + modal flag */
    nebel_app_set_lang(&app, "de");
    app.render_phase = NEBEL_PHASE_RENDERING;
    app.render_samples_done = 4; app.render_samples_total = 32; app.render_progress = 0.6f;
    nebel_ui_begin_frame(&app.ui, 1280, 760, 120, 20, false, false, false);
    CHECK(nebel_lua_on_ui(&lua, 1280, 760));
    nebel_ui_end_frame(&app.ui);
    CHECK(app.ui.cmd_count > 10);

    nebel_app_set_lang(&app, "pl");
    nebel_ui_begin_frame(&app.ui, 1280, 760, 120, 20, false, false, false);
    CHECK(nebel_lua_eval(&lua, "nebel.ui.set_modal(true); nebel.ui.set_modal(false)"));
    CHECK(nebel_lua_on_ui(&lua, 1280, 760));
    nebel_ui_end_frame(&app.ui);

    /* Click nebel.ui.checkbox from Lua to verify toggle + audio feedback path */
    nebel_ui_begin_frame(&app.ui, 1280, 760, 40, 20, true, true, false);
    CHECK(nebel_lua_eval(&lua, "assert(not nebel.ui.checkbox(701, 10, 10, 100, 20, 'OptA', true))"));
    nebel_ui_end_frame(&app.ui);
    nebel_ui_begin_frame(&app.ui, 1280, 760, 40, 20, false, false, true);
    CHECK(nebel_lua_eval(&lua, "assert(nebel.ui.checkbox(701, 10, 10, 100, 20, 'OptA', false))"));
    nebel_ui_end_frame(&app.ui);

    nebel_lua_free(&lua);
    nebel_app_free(&app);
}

/* Helpers to build synthetic TIFF (BE/LE, uncompressed/Deflate) & JPEG EXIF payloads */
static void put_u16_be(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)(v & 0xFF); }
static void put_u32_be(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)((v >> 16) & 0xFF);
    p[2] = (uint8_t)((v >> 8) & 0xFF); p[3] = (uint8_t)(v & 0xFF);
}
static void put_u16_le(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v & 0xFF); p[1] = (uint8_t)(v >> 8); }
static void put_u32_le(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFF); p[1] = (uint8_t)((v >> 8) & 0xFF);
    p[2] = (uint8_t)((v >> 16) & 0xFF); p[3] = (uint8_t)(v >> 24);
}

static uint8_t *build_synth_tiff(bool be, int w, int h, int spp, int bps, int comp,
                                 const uint8_t *strip, size_t strip_len, size_t *out_len) {
    uint32_t ifd_off = 8u;
    uint16_t nent = 8u;
    uint32_t bps_off = ifd_off + 2u + nent * 12u + 4u;
    uint32_t data_off = bps_off + (uint32_t)(spp * 2);
    size_t total = data_off + strip_len;
    uint8_t *buf = (uint8_t *)calloc(1, total);
    if (!buf) return NULL;
    buf[0] = be ? 'M' : 'I'; buf[1] = be ? 'M' : 'I';
    if (be) { put_u16_be(buf + 2, 42); put_u32_be(buf + 4, ifd_off); }
    else    { put_u16_le(buf + 2, 42); put_u32_le(buf + 4, ifd_off); }
    uint8_t *p = buf + ifd_off;
    if (be) put_u16_be(p, nent); else put_u16_le(p, nent);
    p += 2;

    uint16_t tags[8] = {256, 257, 258, 259, 273, 274, 277, 279};
    uint16_t types[8] = {4, 4, 3, 3, 4, 3, 3, 4};
    uint32_t cnts[8] = {1, 1, (uint32_t)spp, 1, 1, 1, 1, 1};
    uint32_t vals[8] = {(uint32_t)w, (uint32_t)h, bps_off, (uint32_t)comp, data_off, 1, (uint32_t)spp, (uint32_t)strip_len};
    for (int i = 0; i < 8; i++) {
        if (be) {
            put_u16_be(p, tags[i]); put_u16_be(p + 2, types[i]); put_u32_be(p + 4, cnts[i]);
            if (types[i] == 3 && cnts[i] == 1) put_u16_be(p + 8, (uint16_t)vals[i]);
            else put_u32_be(p + 8, vals[i]);
        } else {
            put_u16_le(p, tags[i]); put_u16_le(p + 2, types[i]); put_u32_le(p + 4, cnts[i]);
            if (types[i] == 3 && cnts[i] == 1) put_u16_le(p + 8, (uint16_t)vals[i]);
            else put_u32_le(p + 8, vals[i]);
        }
        p += 12;
    }
    for (int c = 0; c < spp; c++) {
        if (be) put_u16_be(buf + bps_off + c * 2, (uint16_t)bps);
        else    put_u16_le(buf + bps_off + c * 2, (uint16_t)bps);
    }
    memcpy(buf + data_off, strip, strip_len);
    *out_len = total;
    return buf;
}

static void test_v31_features(void) {
    /* 1. 16-bit PNG & TIFF decoding (LE/BE, uncompressed & Deflate, malformed) + Zlib */
    NebelImage src = make_synthetic_scene(24, 16);
    CHECK(nebel_image_save_png16(&src, "/tmp/nebel_v31_16.png"));
    NebelImage png16_in = {0};
    CHECK(nebel_image_load_file(&png16_in, "/tmp/nebel_v31_16.png"));
    CHECK(png16_in.width == 24 && png16_in.height == 16);
    CHECK_NEAR(png16_in.rgba[0], src.rgba[0], 0.02f);
    nebel_image_free(&png16_in);

    CHECK(nebel_image_save_tiff16(&src, "/tmp/nebel_v31_16.tiff"));
    NebelImage tif16_in = {0};
    CHECK(nebel_image_load_file(&tif16_in, "/tmp/nebel_v31_16.tiff"));
    CHECK(tif16_in.width == 24 && tif16_in.height == 16);
    CHECK_NEAR(tif16_in.rgba[0], src.rgba[0], 0.02f);
    nebel_image_free(&tif16_in);

    /* Big-Endian 8-bit RGB uncompressed TIFF */
    uint8_t raw8[4 * 3 * 3];
    for (size_t i = 0; i < sizeof(raw8); i++) raw8[i] = (uint8_t)(40 + (i * 7) % 200);
    size_t tlen = 0;
    uint8_t *be_tif = build_synth_tiff(true, 4, 3, 3, 8, 1, raw8, sizeof(raw8), &tlen);
    CHECK(be_tif != NULL);
    NebelImage decoded = {0};
    CHECK(nebel_image_load_memory(&decoded, be_tif, tlen));
    CHECK(decoded.width == 4 && decoded.height == 3);
    nebel_image_free(&decoded);
    free(be_tif);

    /* Little-Endian 8-bit RGBA Deflate TIFF (compression=8) */
    uint8_t raw8a[4 * 3 * 4];
    for (size_t i = 0; i < sizeof(raw8a); i++) raw8a[i] = (uint8_t)(20 + (i * 5) % 220);
    uint8_t *zbuf = NULL;
    size_t zlen = 0;
    CHECK(nebel_zlib_compress(raw8a, sizeof(raw8a), &zbuf, &zlen));
    uint8_t *zout = NULL;
    size_t zout_len = 0;
    CHECK(nebel_zlib_decompress(zbuf, zlen, &zout, &zout_len));
    CHECK(zout_len == sizeof(raw8a) && memcmp(zout, raw8a, sizeof(raw8a)) == 0);
    free(zout);
    CHECK(!nebel_zlib_compress(NULL, 0, &zbuf, &zlen));
    CHECK(!nebel_zlib_decompress(NULL, 0, &zout, &zout_len));

    uint8_t *def_tif = build_synth_tiff(false, 4, 3, 4, 8, 8, zbuf, zlen, &tlen);
    CHECK(def_tif != NULL);
    CHECK(nebel_image_load_memory(&decoded, def_tif, tlen));
    CHECK(decoded.width == 4 && decoded.height == 3);
    nebel_image_free(&decoded);
    free(def_tif);
    free(zbuf);

    /* Big-Endian 16-bit RGBA Deflate TIFF (compression=32946) */
    uint8_t raw16a[4 * 3 * 8];
    for (size_t i = 0; i < sizeof(raw16a); i += 2) { raw16a[i] = 0x80; raw16a[i + 1] = 0x20; }
    CHECK(nebel_zlib_compress(raw16a, sizeof(raw16a), &zbuf, &zlen));
    uint8_t *def16_tif = build_synth_tiff(true, 4, 3, 4, 16, 32946, zbuf, zlen, &tlen);
    CHECK(def16_tif != NULL);
    CHECK(nebel_image_load_memory(&decoded, def16_tif, tlen));
    CHECK(decoded.width == 4 && decoded.height == 3);
    nebel_image_free(&decoded);
    free(def16_tif);
    free(zbuf);

    /* Malformed TIFF header rejected safely */
    uint8_t bad_tif[16] = {'I','I',42,0, 99,0,0,0, 0,0,0,0, 0,0,0,0};
    CHECK(!nebel_image_load_memory(&decoded, bad_tif, sizeof(bad_tif)));

    /* JPEG EXIF orientation 1..8 (both LE & BE EXIF headers wrapped around valid JPEG!) */
    CHECK(nebel_image_save_jpg(&src, "/tmp/nebel_v31_exif.jpg", 90));
    FILE *jf = fopen("/tmp/nebel_v31_exif.jpg", "rb");
    CHECK(jf != NULL);
    fseek(jf, 0, SEEK_END);
    long jsz = ftell(jf);
    rewind(jf);
    uint8_t *jraw = (uint8_t *)malloc((size_t)jsz);
    CHECK(fread(jraw, 1, (size_t)jsz, jf) == (size_t)jsz);
    fclose(jf);
    for (int be_i = 0; be_i < 2; be_i++) {
        bool be = (be_i == 1);
        for (int orient = 2; orient <= 8; orient++) {
            uint8_t app1[34];
            memset(app1, 0, sizeof(app1));
            app1[0] = 0xFF; app1[1] = 0xE1;
            app1[2] = 0x00; app1[3] = 32;
            memcpy(app1 + 4, "Exif\0\0", 6);
            app1[10] = be ? 'M' : 'I'; app1[11] = be ? 'M' : 'I';
            if (be) {
                put_u16_be(app1 + 12, 42); put_u32_be(app1 + 14, 8);
                put_u16_be(app1 + 18, 1); put_u16_be(app1 + 20, 0x0112);
                put_u16_be(app1 + 22, 3); put_u32_be(app1 + 24, 1);
                put_u16_be(app1 + 28, (uint16_t)orient);
            } else {
                put_u16_le(app1 + 12, 42); put_u32_le(app1 + 14, 8);
                put_u16_le(app1 + 18, 1); put_u16_le(app1 + 20, 0x0112);
                put_u16_le(app1 + 22, 3); put_u32_le(app1 + 24, 1);
                put_u16_le(app1 + 28, (uint16_t)orient);
            }
            size_t mlen = (size_t)jsz + sizeof(app1);
            uint8_t *jex = (uint8_t *)malloc(mlen);
            jex[0] = jraw[0]; jex[1] = jraw[1];
            memcpy(jex + 2, app1, sizeof(app1));
            memcpy(jex + 2 + sizeof(app1), jraw + 2, (size_t)jsz - 2u);
            NebelImage oi = {0};
            CHECK(nebel_image_load_memory(&oi, jex, mlen));
            if (orient >= 5) {
                CHECK(oi.width == 16 && oi.height == 24);
            } else {
                CHECK(oi.width == 24 && oi.height == 16);
            }
            nebel_image_free(&oi);
            free(jex);
        }
    }
    free(jraw);
    CHECK(nebel_image_apply_orientation(&src, 1));
    CHECK(!nebel_image_apply_orientation(NULL, 6));

    /* 2. Linear Gradient brush & Soft Depth brush */
    uint8_t gmask[32 * 24];
    uint8_t gback[32 * 24];
    memset(gmask, 0, sizeof(gmask));
    memset(gback, 0, sizeof(gback));
    nebel_brush_linear_gradient(gmask, gback, 32, 24, 0.5f, 0.5f, 0.5f, 0.5f, 1.0f, false); /* degenerate */
    nebel_brush_linear_gradient(gmask, gback, 32, 24, 0.1f, 0.5f, 0.9f, 0.5f, 0.9f, false);
    CHECK(gmask[12 * 32 + 2] > gmask[12 * 32 + 30]);
    memcpy(gback, gmask, sizeof(gmask));
    nebel_brush_linear_gradient(gmask, gback, 32, 24, 0.1f, 0.5f, 0.9f, 0.5f, 1.0f, true);
    CHECK(gmask[12 * 32 + 2] == 0);

    float dmap[32 * 24];
    for (int i = 0; i < 32 * 24; i++) dmap[i] = 0.5f;
    nebel_depth_paint_brush_soft(dmap, 32, 24, 0.5f, 0.5f, 0.55f, 0.5f, 0.25f, 0.6f, 0.7f, true);
    CHECK(dmap[12 * 32 + 16] < 0.45f);
    nebel_depth_paint_brush_soft(dmap, 32, 24, 0.5f, 0.5f, 0.55f, 0.5f, 0.25f, 0.6f, 0.2f, false);
    CHECK(dmap[12 * 32 + 16] > 0.35f);

    /* 3. UI state v3.1: set_frame_extra, clip scissor, card, wrapped_label, line, disabled button, dblclick slider */
    NebelUiState ui;
    nebel_ui_init(&ui);
    nebel_ui_begin_frame(&ui, 800, 600, 50, 50, false, false, false);
    nebel_ui_set_frame_extra(&ui, -1.0f, 1000u);
    nebel_ui_card(&ui, 10, 10, 200, 120);
    CHECK(nebel_ui_wrapped_label(&ui, 20, 20, 120, 16, "A long photographer tooltip line that wraps across lines", 1, 1, 1, 1) >= 2);
    nebel_ui_line(&ui, 10, 10, 100, 50, 2.0f, 1, 1, 1, 1);
    CHECK(!nebel_ui_button_ex(&ui, 50, 20, 20, 80, 30, "Off", false, true, -1));
    nebel_ui_push_clip(&ui, 200, 200, 100, 100);
    /* Mouse at (50,50) is outside clip rect -> widget hit-test must return false */
    CHECK(!nebel_ui_button_ex(&ui, 51, 20, 20, 80, 30, "Clipped", false, false, -1));
    CHECK(!ui.last_hovered);
    /* Leave clip active to verify nebel_ui_end_frame auto-pops clip safely */
    nebel_ui_end_frame(&ui);
    CHECK(!ui.clip_active);

    /* Slider double-click reset & release detection */
    float sval = 0.85f;
    nebel_ui_begin_frame(&ui, 800, 600, 90, 50, true, true, false);
    nebel_ui_set_frame_extra(&ui, 0.0f, 2000u);
    nebel_ui_slider_ex(&ui, 60, 20, 40, 160, 28, "Density", &sval, 0.0f, 4.0f, 1.55f, true, "1.55");
    nebel_ui_end_frame(&ui);

    nebel_ui_begin_frame(&ui, 800, 600, 90, 50, false, false, true);
    nebel_ui_set_frame_extra(&ui, 0.0f, 2050u);
    nebel_ui_slider_ex(&ui, 60, 20, 40, 160, 28, "Density", &sval, 0.0f, 4.0f, 1.55f, true, "1.55");
    CHECK(ui.last_released);
    nebel_ui_end_frame(&ui);

    nebel_ui_begin_frame(&ui, 800, 600, 90, 50, true, true, false);
    nebel_ui_set_frame_extra(&ui, 0.0f, 2200u);
    CHECK(nebel_ui_slider_ex(&ui, 60, 20, 40, 160, 28, "Density", &sval, 0.0f, 4.0f, 1.55f, true, "1.55"));
    CHECK_NEAR(sval, 1.55f, 1e-4f);
    CHECK(ui.last_released);
    nebel_ui_end_frame(&ui);

    /* 4. AppState v3.1 + .nebel Project Save/Load + Prefs + Fog-Only RGBA + Lua Bridge */
    NebelAppState app;
    nebel_app_init(&app, NEBEL_SOURCE_DIR);
    snprintf(app.pref_dir, sizeof(app.pref_dir), "/tmp");
    nebel_app_set_source_name(&app, "/photos/2026/birch_morning.tiff");
    CHECK(strcmp(app.source_stem, "birch_morning") == 0);
    nebel_app_set_source_name(&app, "C:\\Camera\\stag.PNG");
    CHECK(strcmp(app.source_stem, "stag") == 0);
    CHECK(nebel_app_load_image(&app, &src));

    /* Fill, duplicate, clear protect, zoom_at, zoom_100, status_key, toast */
    CHECK(!nebel_app_has_any_mask(&app));
    CHECK(nebel_app_fill_layer_mask(&app, 0));
    CHECK(nebel_app_has_any_mask(&app));
    CHECK(nebel_app_duplicate_layer(&app, 0) == 1);
    CHECK(app.layer_count == 2);

    /* Alt-erase on Fog, Protect, Gradient + Eyedropper + Depth Reset + Depth Undo */
    app.active_tool = NEBEL_TOOL_PROTECT;
    nebel_app_stroke_begin_ex(&app, 0.5f, 0.5f, false);
    nebel_app_stroke_end(&app);
    CHECK(app.protect_mask[(app.work_img.height / 2) * app.work_img.width + (app.work_img.width / 2)] > 0);
    nebel_app_stroke_begin_ex(&app, 0.5f, 0.5f, true); /* Alt-erase Protect! */
    nebel_app_stroke_end(&app);
    CHECK(nebel_app_clear_protect(&app));

    app.active_tool = NEBEL_TOOL_FOG;
    nebel_app_stroke_begin_ex(&app, 0.5f, 0.5f, true); /* Alt-erase Fog! */
    nebel_app_stroke_move(&app, 0.6f, 0.5f);
    nebel_app_stroke_end(&app);

    app.active_tool = NEBEL_TOOL_GRADIENT;
    nebel_app_stroke_begin_ex(&app, 0.1f, 0.5f, false);
    nebel_app_stroke_move(&app, 0.8f, 0.5f);
    nebel_app_stroke_end(&app);
    nebel_app_stroke_begin_ex(&app, 0.1f, 0.5f, true);
    nebel_app_stroke_move(&app, 0.4f, 0.5f);
    nebel_app_stroke_end(&app);

    app.active_tool = NEBEL_TOOL_EYEDROPPER;
    nebel_app_stroke_begin_ex(&app, 0.2f, 0.2f, false);
    nebel_app_stroke_end(&app);

    /* Depth brush + depth undo + reset_depth */
    float d_orig_val = nebel_app_depth_at(&app, 0.5f, 0.5f);
    app.active_tool = NEBEL_TOOL_DEPTH_NEAR;
    nebel_app_stroke_begin_ex(&app, 0.5f, 0.5f, false);
    nebel_app_stroke_end(&app);
    float d_edited = nebel_app_depth_at(&app, 0.5f, 0.5f);
    CHECK(d_edited <= d_orig_val);
    CHECK(nebel_app_undo(&app));
    CHECK_NEAR(nebel_app_depth_at(&app, 0.5f, 0.5f), d_orig_val, 0.02f);
    CHECK(nebel_app_redo(&app));
    CHECK(nebel_app_reset_depth(&app));
    CHECK_NEAR(nebel_app_depth_at(&app, 0.5f, 0.5f), d_orig_val, 0.02f);

    /* Zoom to cursor + 100% zoom */
    nebel_app_zoom_at(&app, 1280, 760, 500, 380, 1.5f);
    CHECK(app.zoom > 1.4f);
    nebel_app_zoom_100(&app, 1280, 760);

    /* Live Preview OFF vs ON param dirty behavior */
    app.render_phase = NEBEL_PHASE_DONE;
    app.live_preview = false;
    CHECK(nebel_app_set_layer_param(&app, 0, "depth_feather", 0.14f));
    CHECK(app.render_phase == NEBEL_PHASE_MARK);
    app.live_preview = true;
    CHECK(nebel_app_set_layer_param(&app, 0, "opacity", 0.85f));
    CHECK(app.live_draft_active && app.render_phase == NEBEL_PHASE_FLUID);

    /* Fog-Only straight-alpha RGBA render & PNG16 export */
    NebelImage fog_only = {0};
    CHECK(nebel_app_render_fog_only(&app, &fog_only));
    CHECK(fog_only.width == src.width && fog_only.height == src.height);
    nebel_image_free(&fog_only);
    CHECK(nebel_app_export_fog_png16(&app, "/tmp/nebel_v31_fog_only16.png"));

    /* .nebel Project Save/Load + Resample to different size + Corrupted rejection */
    CHECK(nebel_project_save_file(&app, "/tmp/nebel_v31_test.nebel"));
    uint8_t *pbytes = NULL;
    size_t plen = 0;
    CHECK(nebel_project_encode_mem(&app, &pbytes, &plen));
    CHECK(plen > 32u && memcmp(pbytes, "NBEL", 4) == 0);

    NebelAppState app2;
    nebel_app_init(&app2, NEBEL_SOURCE_DIR);
    NebelImage diff_sz = make_synthetic_scene(32, 20);
    CHECK(nebel_app_load_image(&app2, &diff_sz));
    CHECK(nebel_project_load_file(&app2, "/tmp/nebel_v31_test.nebel"));
    CHECK(app2.layer_count == 2);
    CHECK_NEAR(app2.layers[0].params.depth_feather, 0.14f, 0.01f);
    CHECK_NEAR(app2.layers[0].params.opacity, 0.85f, 0.01f);

    /* Reject invalid magic / truncated project payloads */
    pbytes[0] = 'X';
    CHECK(!nebel_project_decode_mem(&app2, pbytes, plen));
    CHECK(!nebel_project_decode_mem(&app2, pbytes, 8u));
    CHECK(!nebel_project_load_file(&app2, "/nonexistent/missing.nebel"));
    free(pbytes);
    nebel_image_free(&diff_sz);
    nebel_app_free(&app2);

    /* User Preferences serialize / apply / file round-trip */
    app.tutorial_dismissed = true;
    app.live_preview = true;
    app.muted = true;
    nebel_app_set_lang(&app, "de");
    nebel_app_set_quality(&app, NEBEL_QUALITY_ULTRA);
    CHECK(nebel_prefs_save_file(&app, "/tmp/nebel_v31_prefs.cfg"));
    NebelAppState app3;
    nebel_app_init(&app3, NEBEL_SOURCE_DIR);
    CHECK(nebel_prefs_load_file(&app3, "/tmp/nebel_v31_prefs.cfg"));
    CHECK(strcmp(app3.lang, "de") == 0 && app3.quality == NEBEL_QUALITY_ULTRA);
    CHECK(app3.tutorial_dismissed && app3.live_preview && app3.muted);
    CHECK(nebel_prefs_apply_text(&app3, "lang=pl\nquality=fast\ntutorial_dismissed=0\nlive_preview=0\nmuted=0\n"));
    CHECK(strcmp(app3.lang, "pl") == 0 && app3.quality == NEBEL_QUALITY_FAST && !app3.tutorial_dismissed);
    CHECK(nebel_prefs_apply_text(&app3, "quality=studio\n"));
    CHECK(app3.quality == NEBEL_QUALITY_STUDIO);
    CHECK(!nebel_prefs_load_file(&app3, "/nonexistent/prefs.cfg"));
    nebel_app_free(&app3);

    /* Lua bridge v3.1 full API + UI cards/popovers/tabs/custom-presets coverage */
    NebelLuaBridge lua;
    CHECK(nebel_lua_init(&lua, &app));
    CHECK(nebel_lua_reload(&lua));
    const char *v31_lua =
        "assert(nebel.layers.fill(1))\n"
        "local d2 = nebel.layers.duplicate(1); assert(d2 >= 2)\n"
        "assert(nebel.layers.remove(d2))\n"
        "assert(nebel.brush.set_tool('gradient') and nebel.brush.get_tool() == 'gradient')\n"
        "assert(nebel.brush.set_tool('eyedropper') and nebel.brush.get_tool() == 'eyedropper')\n"
        "assert(nebel.brush.set_tool('eraser') and nebel.brush.get_tool() == 'eraser')\n"
        "assert(nebel.brush.set_tool('sun') and nebel.brush.get_tool() == 'sun')\n"
        "assert(nebel.brush.clear_protect())\n"
        "local ga = nebel.brush.gradient_line(); assert(type(ga) == 'boolean')\n"
        "assert(type(nebel.brush.hud_active()) == 'boolean')\n"
        "nebel.view.zoom_100()\n"
        "nebel.view.set_show_before(true); assert(nebel.view.show_before())\n"
        "nebel.view.set_show_before(false); assert(not nebel.view.show_before())\n"
        "assert(nebel.view.reset_depth())\n"
        "assert(nebel.view.depth_at(0.5, 0.5) >= 0)\n"
        "nebel.view.set_toast('Hello toast', 2000); assert(nebel.view.toast() == 'Hello toast')\n"
        "assert(type(nebel.view.status_key()) == 'string')\n"
        "nebel.render.set_live_preview(true); assert(nebel.render.live_preview())\n"
        "nebel.render.set_live_preview(false); assert(not nebel.render.live_preview())\n"
        "local eb, ep = nebel.render.export_busy(); assert(not eb and ep >= 0)\n"
        "assert(type(nebel.platform.is_macos()) == 'boolean')\n"
        "nebel.platform.set_tutorial_dismissed(true); assert(nebel.platform.tutorial_dismissed())\n"
        "nebel.io.export_fog_png16(); nebel.io.save_project(); nebel.io.open_project()\n"
        "assert(nebel.io.write_pref_text('test_pref.txt', 'hello=1'))\n"
        "assert(nebel.io.read_pref_text('test_pref.txt') == 'hello=1')\n"
        "assert(not nebel.io.write_pref_text('../escape.txt', 'x'))\n"
        "assert(nebel.io.read_pref_text('../escape.txt') == nil)\n"
        "local pr = require('presets')\n"
        "local cname = pr.save_current(); assert(cname ~= nil)\n"
        "pr.load_custom(); assert(#pr.custom_order >= 1)\n"
        "assert(pr.export_file()); assert(not nebel.io.export_presets(''))\n"
        "pr.import_file(); assert(nebel.io.take_imported_presets() == nil)\n"
        "assert(pr.apply(cname)); assert(pr.delete_custom(cname))\n"
        "local ui = require('ui')\n"
        "ui.file_menu_open = true; ui.export_menu_open = true\n"
        "ui.sec_open.detail = true\n"
        "local tut = require('tutorial')\n"
        "tut.open = true; tut.tab = 'keys'\n"
        "assert(type(nebel.ui.wheel_y()) == 'number')\n"
        "nebel.ui.tooltip('Tooltip coverage')\n";
    CHECK(nebel_lua_eval(&lua, v31_lua));
    CHECK(app.req_export_presets && app.preset_export_text != NULL);
    CHECK(app.req_import_presets);
    CHECK(strstr(app.preset_export_text, "# NEBEL_PRESET_V1") != NULL);
    /* Feed exported preset text back through preset_import_text -> poll_imports() */
    app.preset_import_text = app.preset_export_text;
    app.preset_export_text = NULL;
    app.req_export_presets = false;
    app.req_import_presets = false;
    CHECK(nebel_lua_eval(&lua, "local pr = require('presets'); pr.poll_imports(); assert(#pr.custom_order >= 1); assert(pr.delete_custom(pr.custom_order[1]))"));
    CHECK(app.preset_import_text == NULL);

    /* Draw Desktop UI with popovers, Detail expanded, Depth + Split + Before + Shortcuts tab */
    app.show_depth = true;
    app.split_enabled = true;
    app.show_before = true;
    app.render_phase = NEBEL_PHASE_DEPTH;
    nebel_ui_begin_frame(&app.ui, 1280, 760, 1100, 300, false, false, false);
    nebel_ui_set_frame_extra(&app.ui, -1.0f, 3000u);
    CHECK(nebel_lua_on_ui(&lua, 1280, 760));
    nebel_ui_end_frame(&app.ui);
    CHECK(app.ui.cmd_count > 40);

    app.render_phase = NEBEL_PHASE_DONE;
    app.show_before = false;
    /* Regression: hovering directly over Split View < > pill must NOT block dragging! */
    CHECK(nebel_lua_eval(&lua, "local u=require('ui'); u.file_menu_open=false; u.export_menu_open=false; require('tutorial').open=false"));
    {
        float cx = 0, cy = 0, cw = 0, ch = 0;
        nebel_app_canvas_rect(&app, 1280, 760, &cx, &cy, &cw, &ch);
        float spx = cx + app.split_pos * cw;
        float spy = cy + ch * 0.5f;
        nebel_ui_begin_frame(&app.ui, 1280, 760, spx, spy, false, false, false);
        CHECK(nebel_lua_on_ui(&lua, 1280, 760));
        nebel_ui_end_frame(&app.ui);
        CHECK(!app.ui.pointer_over_ui);
    }
    /* Exercise new keyboard shortcuts: G, I, +, -, Shift++, Shift+-, 1, Ctrl+O/S/E, ESC popover */
    CHECK(nebel_lua_on_key(&lua, "G", false, false));
    CHECK(nebel_lua_on_key(&lua, "I", false, false));
    CHECK(nebel_lua_on_key(&lua, "+", false, false));
    CHECK(nebel_lua_on_key(&lua, "-", false, false));
    CHECK(nebel_lua_on_key(&lua, "+", false, true));
    CHECK(nebel_lua_on_key(&lua, "-", false, true));
    CHECK(nebel_lua_on_key(&lua, "1", false, false));
    CHECK(nebel_lua_on_key(&lua, "O", true, false));
    CHECK(nebel_lua_on_key(&lua, "S", true, false));
    CHECK(nebel_lua_on_key(&lua, "E", true, false));
    CHECK(nebel_lua_on_key(&lua, "ESC", false, false));

    /* Empty-mask guardrail on ENTER shows toast instead of starting blank render */
    CHECK(nebel_app_clear_layer_mask(&app, 0));
    CHECK(nebel_app_clear_layer_mask(&app, 1));
    CHECK(nebel_lua_on_key(&lua, "ENTER", false, false));
    CHECK(app.toast_msg[0] != '\0');

    /* Draw Mobile UI across all 4 tabs (tools, fog, presets, layers) + tutorial guide */
    nebel_touch_update_viewport(&app.touch, 390, 844);
    const char *mtabs[4] = { "tools", "fog", "presets", "layers" };
    for (int ti = 0; ti < 4; ti++) {
        char cmd[128];
        snprintf(cmd, sizeof(cmd), "require('ui').mobile_tab='%s'; require('tutorial').tab='guide'", mtabs[ti]);
        CHECK(nebel_lua_eval(&lua, cmd));
        nebel_ui_begin_frame(&app.ui, 390, 844, 200, 400, false, false, false);
        CHECK(nebel_lua_on_ui(&lua, 390, 844));
        nebel_ui_end_frame(&app.ui);
    }

    nebel_lua_free(&lua);
    nebel_app_free(&app);
    nebel_image_free(&src);

    /* Clean up temporary test artifacts */
    remove("/tmp/nebel_v31_16.png");
    remove("/tmp/nebel_v31_16.tiff");
    remove("/tmp/nebel_v31_exif.jpg");
    remove("/tmp/nebel_v31_fog_only16.png");
    remove("/tmp/nebel_v31_test.nebel");
    remove("/tmp/nebel_v31_prefs.cfg");
    remove("/tmp/test_pref.txt");
    remove("/tmp/user_presets.txt");
}

int main(void) {
    test_image_module();
    test_cv_depth_module();
    test_brush_and_fog_module();
    test_undo_touch_ui_manifest();
    test_app_and_lua_bridge();
    test_v31_features();

    printf("Unit tests: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
