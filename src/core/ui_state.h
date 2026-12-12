#ifndef NEBEL_CORE_UI_STATE_H
#define NEBEL_CORE_UI_STATE_H

#include <stdbool.h>
#include <stdint.h>

#define NEBEL_UI_MAX_CMDS 1536
#define NEBEL_UI_TEXT_LEN 128

typedef enum {
    NEBEL_UI_CMD_RECT = 0,
    NEBEL_UI_CMD_TEXT = 1,
    NEBEL_UI_CMD_ICON = 2,
    NEBEL_UI_CMD_RING = 3,
    NEBEL_UI_CMD_CLIP_PUSH = 4,
    NEBEL_UI_CMD_CLIP_POP = 5,
    NEBEL_UI_CMD_LINE = 6
} NebelUiCmdType;

typedef struct {
    NebelUiCmdType type;
    float x, y, w, h;
    float radius;
    float color[4];
    int icon_id;
    char text[NEBEL_UI_TEXT_LEN];
} NebelUiDrawCmd;

typedef struct {
    int viewport_w;
    int viewport_h;
    float mouse_x;
    float mouse_y;
    float wheel_y;
    uint64_t time_ms;
    bool mouse_down;
    bool mouse_pressed;
    bool mouse_released;
    bool pointer_over_ui;
    bool modal_active;
    bool last_hovered;
    bool last_released;
    uint32_t active_widget;
    uint32_t hovered_widget;
    uint32_t last_click_widget;
    uint64_t last_click_ms;

    bool clip_active;
    float clip_x, clip_y, clip_w, clip_h;

    bool has_tooltip;
    char tooltip_text[256];

    NebelUiDrawCmd cmds[NEBEL_UI_MAX_CMDS];
    int cmd_count;
} NebelUiState;

int nebel_utf8_char_count(const char *s);

void nebel_ui_init(NebelUiState *ui);
void nebel_ui_begin_frame(NebelUiState *ui, int vw, int vh,
                          float mx, float my, bool down, bool pressed, bool released);
void nebel_ui_set_frame_extra(NebelUiState *ui, float wheel_y, uint64_t time_ms);
void nebel_ui_end_frame(NebelUiState *ui);

void nebel_ui_push_clip(NebelUiState *ui, float x, float y, float w, float h);
void nebel_ui_pop_clip(NebelUiState *ui);

void nebel_ui_panel(NebelUiState *ui, float x, float y, float w, float h,
                    float r, float g, float b, float a);
void nebel_ui_panel_ex(NebelUiState *ui, float x, float y, float w, float h,
                       float r, float g, float b, float a, bool block_input);
void nebel_ui_card(NebelUiState *ui, float x, float y, float w, float h);
void nebel_ui_label(NebelUiState *ui, float x, float y, const char *text,
                    float r, float g, float b, float a);
int nebel_ui_wrapped_label(NebelUiState *ui, float x, float y, float max_w, float line_h,
                           const char *text, float r, float g, float b, float a);
void nebel_ui_ring(NebelUiState *ui, float cx, float cy, float radius,
                   float r, float g, float b, float a);
void nebel_ui_line(NebelUiState *ui, float x0, float y0, float x1, float y1, float thickness,
                   float r, float g, float b, float a);

bool nebel_ui_button_ex(NebelUiState *ui, uint32_t id, float x, float y, float w, float h,
                        const char *label, bool active_highlight, bool disabled, int icon_id);
bool nebel_ui_button(NebelUiState *ui, uint32_t id, float x, float y, float w, float h,
                     const char *label, bool active_highlight, int icon_id);

bool nebel_ui_accent_button(NebelUiState *ui, uint32_t id, float x, float y, float w, float h,
                            const char *label, bool pulsing, int icon_id);

bool nebel_ui_slider_ex(NebelUiState *ui, uint32_t id, float x, float y, float w, float h,
                        const char *label, float *value, float min_v, float max_v,
                        float default_v, bool has_default, const char *val_text);
bool nebel_ui_slider(NebelUiState *ui, uint32_t id, float x, float y, float w, float h,
                     const char *label, float *value, float min_v, float max_v);

bool nebel_ui_checkbox(NebelUiState *ui, uint32_t id, float x, float y, float w, float h,
                       const char *label, bool checked);

void nebel_ui_progress_bar(NebelUiState *ui, float x, float y, float w, float h,
                           float progress, const char *label);

void nebel_ui_tooltip(NebelUiState *ui, const char *text);

#endif /* NEBEL_CORE_UI_STATE_H */
