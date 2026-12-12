-- Nebel v3.1 Photographer Darkroom UI (EN / DE / PL) (MIT License)

local i18n     = require("i18n")
local tools    = require("tools")
local presets  = require("presets")
local pipeline = require("pipeline")
local tutorial = require("tutorial")

local M = {
    mobile_tab = "tools", -- "tools" | "fog" | "presets" | "layers"
    drawer_open = true,
    last_phase = "mark",
    file_menu_open = false,
    export_menu_open = false,
    jpg_quality = 92,
    sidebar_scroll = 0,
    sidebar_content_h = 920,
    sec_open = {
        presets = true,
        tools   = true,
        layers  = true,
        atmo    = true,
        detail  = false,
        quality = true,
    },
    show_sun_guide = false,
    show_horizon_guide = false,
}

local SL_H = 27
local SL_STEP = 29

local function clamp(v, lo, hi)
    if v < lo then return lo end
    if v > hi then return hi end
    return v
end

local function close_popovers()
    M.file_menu_open = false
    M.export_menu_open = false
end

tools.on_escape = function()
    if M.file_menu_open or M.export_menu_open then
        close_popovers()
        return true
    end
    return false
end

local function tip(key)
    if key and nebel.ui.last_hovered() and not nebel.ui.is_touch_mode() then
        nebel.ui.tooltip(i18n.t(key))
    end
end

local function is_rendering_phase(ph)
    return ph == "depth" or ph == "fluid" or ph == "rendering"
end

local function draw_preset_pill(id, x, y, w, h, pname, label)
    local is_active = (presets.active_name == pname)
    local clicked = nebel.ui.button(id, x, y, w, h, label, is_active, -1)
    tip((presets.tip_keys and presets.tip_keys[pname]) or "tip_preset")
    local sr, sg, sb = presets.swatch_rgb(pname)
    nebel.ui.panel(x + 6, y + h - 3.5, w - 12, 2.5, sr, sg, sb, is_active and 1.0 or 0.78)
    if clicked then
        presets.apply(pname)
    end
    return clicked
end

local function draw_layer_slider(id, x, y, w, active, sl)
    local val = nebel.layers.get(active, sl.key) or sl.min
    local vtxt = pipeline.format_value(val, sl.fmt)
    local nv, ch, rel = nebel.ui.slider(id, x, y, w, SL_H, i18n.t(sl.label_key), val, sl.min, sl.max, sl.def, vtxt)
    local hov = nebel.ui.last_hovered()
    tip(sl.tip_key)
    if sl.key == "horizon_y" or sl.key == "height_falloff" then
        if hov or ch then M.show_horizon_guide = true end
    elseif sl.key == "sun_strength" or sl.key == "god_rays" then
        if hov or ch then M.show_sun_guide = true end
    end
    if ch then
        nebel.layers.set(active, sl.key, nv)
        presets.clear_active()
        if sl.key == "depth_min" and nebel.brush.get_auto_depth() then
            nebel.brush.set_auto_depth(false)
        end
    end
    if rel then
        nebel.view.push_undo()
    end
end

local function draw_brush_cursor()
    if nebel.ui.pointer_over_ui() or nebel.ui.is_touch_mode() then return end
    if M.file_menu_open or M.export_menu_open then return end
    local cx, cy, cw, ch = nebel.view.canvas_rect()
    local mx, my = nebel.ui.pointer_pos()
    if mx < cx or mx > cx + cw or my < cy or my > cy + ch then return end
    local t = nebel.brush.get_tool()
    if t == "sun" then
        nebel.ui.ring(mx, my, 12, 1.0, 0.86, 0.45, 0.9)
        return
    elseif t == "gradient" then
        nebel.ui.ring(mx, my, 7, 0.55, 0.88, 1.00, 0.9)
        nebel.ui.line(mx - 10, my, mx + 10, my, 1.4, 0.55, 0.88, 1.00, 0.85)
        nebel.ui.line(mx, my - 10, mx, my + 10, 1.4, 0.55, 0.88, 1.00, 0.85)
        return
    elseif t == "eyedropper" then
        nebel.ui.ring(mx, my, 9, 0.96, 0.86, 0.55, 0.95)
        nebel.ui.ring(mx, my, 2.5, 1.0, 1.0, 1.0, 0.95)
        return
    end
    local r = nebel.brush.get_radius() * math.min(cw, ch)
    local soft = nebel.brush.get_softness()
    local cr, cg, cb, ca = 0.55, 0.88, 1.00, 0.82
    if t == "protect" then
        cr, cg, cb, ca = 0.35, 0.90, 0.55, 0.85
    elseif t == "eraser" then
        cr, cg, cb, ca = 0.95, 0.45, 0.45, 0.85
    elseif t == "depth_near" then
        cr, cg, cb, ca = 0.30, 0.65, 1.00, 0.85
    elseif t == "depth_far" then
        cr, cg, cb, ca = 1.00, 0.82, 0.40, 0.85
    end
    nebel.ui.ring(mx, my, r, cr, cg, cb, ca)
    -- Dual-circle soft edge preview (Lightroom style) for Fog, Erase, Protect & Depth
    if soft > 0.03 and soft < 0.97 then
        local inner_r = r * (1.0 - soft)
        if inner_r >= 3.0 then
            nebel.ui.ring(mx, my, inner_r, cr, cg, cb, 0.42)
        end
    end
end

local function draw_canvas_overlays(vw, vh, touch)
    local cx, cy, cw, ch = nebel.view.canvas_rect()
    local lcount = nebel.layers.count()
    local active = nebel.layers.active()
    local top_h = touch and 52 or 46

    -- 1. Draggable Sun Reticle when Sun tool active or hovering Sun Glow / God Rays
    if lcount > 0 and (nebel.brush.get_tool() == "sun" or M.show_sun_guide) then
        local sx = cx + (nebel.layers.get(active, "sun_x") or 0.72) * cw
        local sy = cy + (nebel.layers.get(active, "sun_y") or 0.22) * ch
        nebel.ui.ring(sx, sy, 16, 1.00, 0.84, 0.42, 0.85)
        nebel.ui.ring(sx, sy, 5,  1.00, 0.94, 0.72, 0.95)
        nebel.ui.line(sx - 24, sy, sx - 18, sy, 1.6, 1.00, 0.84, 0.42, 0.82)
        nebel.ui.line(sx + 18, sy, sx + 24, sy, 1.6, 1.00, 0.84, 0.42, 0.82)
        nebel.ui.line(sx, sy - 24, sx, sy - 18, 1.6, 1.00, 0.84, 0.42, 0.82)
        nebel.ui.line(sx, sy + 18, sx, sy + 24, 1.6, 1.00, 0.84, 0.42, 0.82)
    end

    -- 2. Horizontal Fog Ceiling guide when adjusting Fog Ceiling / Height Falloff
    if lcount > 0 and M.show_horizon_guide then
        local hy = cy + (nebel.layers.get(active, "horizon_y") or 0.40) * ch
        local seg = 14
        local x0 = cx
        while x0 < cx + cw do
            local x1 = math.min(x0 + 8, cx + cw)
            nebel.ui.line(x0, hy, x1, hy, 1.5, 0.62, 0.88, 1.00, 0.72)
            x0 = x0 + seg
        end
        nebel.ui.panel(cx + 8, hy - 22, 118, 18, 0.06, 0.08, 0.12, 0.86, true)
        nebel.ui.label(cx + 14, hy - 19, i18n.t("sl_horizon_y"), 0.76, 0.92, 1.00, 1.0)
    end

    -- 3. Live Linear Gradient vector overlay
    local g_act, gx0, gy0, gx1, gy1 = nebel.brush.gradient_line()
    if g_act then
        local sx0, sy0 = cx + gx0 * cw, cy + gy0 * ch
        local sx1, sy1 = cx + gx1 * cw, cy + gy1 * ch
        nebel.ui.line(sx0, sy0, sx1, sy1, 2.0, 0.56, 0.88, 1.00, 0.92)
        nebel.ui.ring(sx0, sy0, 6, 0.98, 0.99, 1.00, 0.95)
        nebel.ui.ring(sx1, sy1, 5, 0.46, 0.82, 1.00, 0.92)
    end

    -- 4. Split View draggable handle + Before / After badges (passthrough so handle is draggable!)
    if nebel.view.split_enabled() and not nebel.view.show_before() then
        local spx = cx + nebel.view.split_pos() * cw
        local spy = cy + ch * 0.5
        local mx, my = nebel.ui.pointer_pos()
        local over_split = math.abs(mx - spx) <= 22 and my >= cy and my <= cy + ch
        if over_split then
            nebel.ui.panel(spx - 20, spy - 13, 40, 26, 0.24, 0.52, 0.78, 0.96, true)
        else
            nebel.ui.panel(spx - 19, spy - 12, 38, 24, 0.08, 0.11, 0.16, 0.92, true)
        end
        nebel.ui.label(spx - 12, spy - 6, "< >", 0.94, 0.97, 1.00, 1.0)
        -- Before / After badges at top of photo frame
        local by = math.max(top_h + 6, cy + 8)
        nebel.ui.panel(cx + 8, by, 68, 20, 0.07, 0.09, 0.12, 0.82, true)
        nebel.ui.label(cx + 16, by + 4, i18n.t("lbl_before"), 0.86, 0.90, 0.95, 1.0)
        nebel.ui.panel(cx + cw - 76, by, 68, 20, 0.07, 0.09, 0.12, 0.82, true)
        nebel.ui.label(cx + cw - 68, by + 4, i18n.t("lbl_after"), 0.58, 0.86, 1.00, 1.0)
    end

    -- 5. Instant Hold-\ Before Badge
    if nebel.view.show_before() then
        local bw = 96
        local bx = cx + (cw - bw) * 0.5
        local by = math.max(top_h + 8, cy + 10)
        nebel.ui.panel(bx, by, bw, 24, 0.10, 0.13, 0.18, 0.92, true)
        nebel.ui.label(bx + 22, by + 6, i18n.t("lbl_before"), 1.00, 0.86, 0.48, 1.0)
    end

    -- 6. Floating Toast Notification Banner (empty-mask guardrail, preset saved, etc.)
    local toast = nebel.view.toast()
    if toast and toast ~= "" then
        local tw = clamp(#toast * 7.6 + 28, 160, math.max(200, (touch and vw or (vw - 300)) - 24))
        local area_w = touch and vw or (vw - 294)
        local tx = (area_w - tw) * 0.5
        local ty = top_h + 10
        nebel.ui.panel(tx - 1, ty - 1, tw + 2, 28, 0.86, 0.56, 0.18, 0.92, true)
        nebel.ui.panel(tx, ty, tw, 26, 0.08, 0.10, 0.14, 0.95, true)
        nebel.ui.label(tx + 12, ty + 7, toast, 0.98, 0.94, 0.86, 1.0)
    end

    -- 7. Export busy progress overlay
    local exp_busy, exp_p = nebel.render.export_busy()
    if exp_busy then
        local area_w = touch and vw or (vw - 294)
        local pw = math.min(300, area_w - 32)
        nebel.ui.progress_bar((area_w - pw) * 0.5, top_h + 44, pw, 22, exp_p, i18n.t("phase_exporting"))
    end

    -- 8. Floating Brush Resize HUD (shown briefly on +/- or Alt+Scroll)
    if not touch and nebel.brush.hud_active() then
        local area_w = vw - 294
        local txt = string.format("%s: %d%%  |  %s: %d%%",
            i18n.t("sl_brush_size"), math.floor(nebel.brush.get_radius() * 250 + 0.5),
            i18n.t("sl_softness"), math.floor(nebel.brush.get_softness() * 100 + 0.5))
        local hw = clamp(#txt * 7.4 + 24, 180, area_w - 30)
        local hx = (area_w - hw) * 0.5
        local hy = vh - 62
        nebel.ui.panel(hx, hy, hw, 24, 0.07, 0.09, 0.13, 0.90, true)
        nebel.ui.label(hx + 12, hy + 6, txt, 0.78, 0.92, 1.00, 1.0)
    end
end

local function draw_top_bar(vw, touch)
    local h = touch and 52 or 46
    nebel.ui.panel(0, 0, vw, h, 0.075, 0.085, 0.105, 0.97)
    nebel.ui.line(0, h - 0.5, vw, h - 0.5, 1.0, 0.18, 0.21, 0.26, 0.9)

    local bh = touch and 36 or 30
    local by = (h - bh) * 0.5
    local ph = nebel.render.phase()
    local busy = is_rendering_phase(ph)
    local dirty = nebel.render.is_dirty()

    if touch then
        -- Mobile compact top bar: Open | Render | <- -> || Export | Lang | ?
        local x = 6
        if nebel.ui.button(10, x, by, 64, bh, i18n.t("btn_open"), false, -1) then
            close_popovers()
            nebel.io.open_photo()
        end
        x = x + 68

        local r_lbl = busy and i18n.t("btn_cancel") or (dirty and i18n.t("btn_render_dirty") or i18n.t("btn_render"))
        if nebel.ui.accent_button(15, x, by, 80, bh, r_lbl, dirty or busy, -1) then
            close_popovers()
            if busy then
                nebel.render.cancel()
                nebel.view.set_status(i18n.t("status_cancelled"))
            else
                tools.trigger_render()
            end
        end
        x = x + 84

        if nebel.ui.button(44, x, by, 30, bh, "<", false, -1, not nebel.view.can_undo()) then
            nebel.view.undo()
        end
        x = x + 33
        if nebel.ui.button(43, x, by, 30, bh, ">", false, -1, not nebel.view.can_redo()) then
            nebel.view.redo()
        end

        local rx = vw - 6
        rx = rx - 28
        if nebel.ui.button(47, rx, by, 28, bh, i18n.t("btn_help"), tutorial.open, -1) then
            close_popovers()
            tutorial.toggle()
        end
        rx = rx - 32 - 4
        if nebel.ui.button(48, rx, by, 32, bh, i18n.t("lang_code"), false, -1) then
            close_popovers()
            i18n.cycle()
            nebel.view.set_status(i18n.t("status_ready"))
        end
        rx = rx - 66 - 4
        if nebel.ui.button(41, rx, by, 66, bh, i18n.t("btn_export"), M.export_menu_open, -1) then
            M.export_menu_open = not M.export_menu_open
            M.file_menu_open = false
        end
        return
    end

    -- Desktop 3-Zone Top Toolbar
    -- LEFT ZONE: Open | Files v | Undo | Redo
    local x = 8
    if nebel.ui.button(10, x, by, 76, bh, i18n.t("btn_open"), false, 4) then
        close_popovers()
        nebel.io.open_photo()
    end
    tip("tip_open")
    x = x + 81

    if nebel.ui.button(11, x, by, 68, bh, i18n.t("btn_file_menu") .. " v", M.file_menu_open, -1) then
        M.file_menu_open = not M.file_menu_open
        M.export_menu_open = false
    end
    tip("tip_file_menu")
    x = x + 76

    nebel.ui.line(x, by + 5, x, by + bh - 5, 1.0, 0.24, 0.28, 0.34, 0.8)
    x = x + 8

    if nebel.ui.button(44, x, by, 62, bh, i18n.t("btn_undo"), false, -1, not nebel.view.can_undo()) then
        nebel.view.undo()
    end
    tip("tip_undo")
    x = x + 66

    if nebel.ui.button(43, x, by, 54, bh, i18n.t("btn_redo"), false, -1, not nebel.view.can_redo()) then
        nebel.view.redo()
    end
    tip("tip_redo")
    local left_end = x + 62

    -- RIGHT ZONE: Export v | EN/DE/PL | ? | Sfx
    local rx = vw - 8
    rx = rx - 40
    if nebel.ui.button(40, rx, by, 40, bh, nebel.audio.is_muted() and i18n.t("btn_sfx_off") or i18n.t("btn_sfx_on"), not nebel.audio.is_muted(), -1) then
        nebel.audio.set_muted(not nebel.audio.is_muted())
    end
    tip("tip_sfx")

    rx = rx - 30 - 5
    if nebel.ui.button(47, rx, by, 30, bh, i18n.t("btn_help"), tutorial.open, -1) then
        close_popovers()
        tutorial.toggle()
    end
    tip("tip_help")

    rx = rx - 36 - 5
    if nebel.ui.button(48, rx, by, 36, bh, i18n.t("lang_code"), false, -1) then
        close_popovers()
        i18n.cycle()
        nebel.view.set_status(i18n.t("status_ready"))
    end
    tip("tip_lang")

    rx = rx - 94 - 8
    if nebel.ui.button(41, rx, by, 94, bh, i18n.t("btn_export") .. " v", M.export_menu_open, 5) then
        M.export_menu_open = not M.export_menu_open
        M.file_menu_open = false
    end
    tip("tip_export")
    local right_start = rx - 8

    -- CENTER ZONE: Render | Mask | Depth | Split | HD 3D (centered over canvas or clamped cleanly)
    local cluster_w = 96 + 10 + 58 + 3 + 58 + 3 + 58 + 8 + 64
    local ideal_cx = (vw - 294 - cluster_w) * 0.5
    local cx0 = clamp(ideal_cx, left_end, math.max(left_end, right_start - cluster_w))

    local r_lbl = busy and i18n.t("btn_cancel") or (dirty and i18n.t("btn_render_dirty") or i18n.t("btn_render"))
    if nebel.ui.accent_button(15, cx0, by, 96, bh, r_lbl, dirty or busy, -1) then
        close_popovers()
        if busy then
            nebel.render.cancel()
            nebel.view.set_status(i18n.t("status_cancelled"))
        else
            tools.trigger_render()
        end
    end
    tip(busy and "tip_cancel" or "tip_render")
    cx0 = cx0 + 106

    if cx0 + 58 <= right_start then
        if nebel.ui.button(29, cx0, by, 58, bh, i18n.t("btn_mask"), nebel.view.show_mask(), -1) then
            nebel.view.set_show_mask(not nebel.view.show_mask())
        end
        tip("tip_mask")
        cx0 = cx0 + 61
    end
    if cx0 + 58 <= right_start then
        if nebel.ui.button(32, cx0, by, 58, bh, i18n.t("btn_depth"), nebel.view.show_depth(), -1) then
            nebel.view.set_show_depth(not nebel.view.show_depth())
        end
        tip("tip_depth")
        cx0 = cx0 + 61
    end
    if cx0 + 58 <= right_start then
        if nebel.ui.button(31, cx0, by, 58, bh, i18n.t("btn_split"), nebel.view.split_enabled(), -1) then
            nebel.view.set_split(not nebel.view.split_enabled())
        end
        tip("tip_split")
        cx0 = cx0 + 66
    end
    if cx0 + 64 <= right_start then
        local depth_lbl = nebel.view.is_hd_depth() and i18n.t("btn_auto3d_done") or i18n.t("btn_auto3d")
        if nebel.ui.button(30, cx0, by, 64, bh, depth_lbl, nebel.view.is_neural_depth(), -1) then
            nebel.view.trigger_auto_depth()
        end
        tip("tip_auto3d")
    end
end

local function draw_popovers(vw, touch)
    local top_h = touch and 52 or 46
    if M.file_menu_open or M.export_menu_open then
        nebel.ui.set_modal(true)
    end
    if M.file_menu_open then
        local pw, ph = 228, 152
        local px, py = 86, top_h + 2
        nebel.ui.panel(px - 1, py - 1, pw + 2, ph + 2, 0.30, 0.50, 0.72, 0.90)
        nebel.ui.panel(px, py, pw, ph, 0.08, 0.095, 0.125, 0.98)
        local y = py + 8
        local bw = pw - 16
        if nebel.ui.button(501, px + 8, y, bw, 28, i18n.t("btn_open_project"), false, -1) then
            close_popovers()
            nebel.io.open_project()
        end
        y = y + 32
        if nebel.ui.button(502, px + 8, y, bw, 28, i18n.t("btn_save_project"), false, -1) then
            close_popovers()
            nebel.io.save_project()
        end
        y = y + 36
        nebel.ui.line(px + 10, y - 4, px + pw - 10, y - 4, 1.0, 0.24, 0.28, 0.36, 0.8)
        for i, s in ipairs(pipeline.default_samples) do
            if nebel.ui.button(502 + i, px + 8, y, bw, 28, i18n.t(s.label_key), false, -1) then
                close_popovers()
                presets.clear_active()
                if nebel.io.load_sample(s.path) then
                    nebel.view.set_status(i18n.t("status_ready"))
                end
            end
            tip("tip_sample")
            y = y + 32
        end
    end

    if M.export_menu_open then
        local pw, ph = 256, 214
        local px = clamp(vw - pw - 10, 8, vw - pw - 8)
        local py = top_h + 2
        nebel.ui.panel(px - 1, py - 1, pw + 2, ph + 2, 0.30, 0.50, 0.72, 0.90)
        nebel.ui.panel(px, py, pw, ph, 0.08, 0.095, 0.125, 0.98)
        local y = py + 8
        local bw = pw - 16
        if nebel.ui.button(511, px + 8, y, bw, 28, i18n.t("exp_tiff16"), false, -1) then
            close_popovers(); nebel.io.export_tiff16()
        end
        y = y + 32
        if nebel.ui.button(512, px + 8, y, bw, 28, i18n.t("exp_png16"), false, -1) then
            close_popovers(); nebel.io.export_png16()
        end
        y = y + 32
        if nebel.ui.button(513, px + 8, y, bw, 28, i18n.t("exp_fog_only"), false, -1) then
            close_popovers(); nebel.io.export_fog_png16()
        end
        y = y + 32
        if nebel.ui.button(514, px + 8, y, bw, 28, i18n.t("exp_png8"), false, -1) then
            close_popovers(); nebel.io.export_png()
        end
        y = y + 32
        local q_int = math.floor(M.jpg_quality + 0.5)
        if nebel.ui.button(515, px + 8, y, bw, 28, i18n.t("exp_jpg") .. " (" .. q_int .. "%)", false, -1) then
            close_popovers(); nebel.io.export_jpg(q_int)
        end
        y = y + 34
        local nq, cq = nebel.ui.slider(516, px + 8, y, bw, SL_H, i18n.t("sl_jpg_quality"),
            M.jpg_quality, 60.0, 100.0, 92.0, tostring(q_int) .. "%")
        if cq then M.jpg_quality = nq end
    end
end

local function draw_bottom_status_bar(vw, vh, touch)
    local ph = nebel.render.phase()
    local busy = is_rendering_phase(ph)
    local tier = nebel.platform.tier()
    local tier_lbl = i18n.t("tier_" .. tier)
    local backend = nebel.platform.gpu_backend()

    if ph == "done" and M.last_phase ~= "done" then
        nebel.view.set_status(i18n.t("status_rendered"))
    end
    M.last_phase = ph

    if touch then return end

    local bar_w = vw - 294
    local by = vh - 28
    nebel.ui.panel(0, by, bar_w, 28, 0.065, 0.075, 0.095, 0.94)
    nebel.ui.line(0, by, bar_w, by, 1.0, 0.16, 0.19, 0.24, 0.85)

    -- Right-aligned Zoom & Live Depth Readout inside footer bar
    local rx = bar_w - 8
    rx = rx - 48
    if nebel.ui.button(702, rx, by + 4, 48, 20, "100%", false, -1) then
        nebel.view.zoom_100()
    end
    rx = rx - 58 - 4
    if nebel.ui.button(701, rx, by + 4, 58, 20, i18n.t("btn_fit"), false, -1) then
        nebel.view.reset()
    end
    local zoom_txt = string.format("%d%%", math.floor(nebel.view.zoom() * 100 + 0.5))
    rx = rx - 44
    nebel.ui.label(rx, by + 8, zoom_txt, 0.72, 0.82, 0.92, 1.0)

    -- Live cursor depth readout when Depth View or AutoLock is active
    if nebel.view.show_depth() or nebel.brush.get_auto_depth() then
        local cx, cy, cw, ch = nebel.view.canvas_rect()
        local mx, my = nebel.ui.pointer_pos()
        if cw > 1 and ch > 1 and mx >= cx and mx <= cx + cw and my >= cy and my <= cy + ch then
            local dval = nebel.view.depth_at((mx - cx) / cw, (my - cy) / ch)
            local dtxt = string.format("D: %.2f", dval)
            rx = rx - 62
            nebel.ui.label(rx, by + 8, dtxt, 0.55, 0.86, 1.00, 1.0)
        end
    end
    local status_max_w = rx - 16

    if busy then
        local done, total = nebel.render.samples()
        local p = nebel.render.progress()
        local txt = i18n.t("phase_rendering") .. " (" .. done .. "/" .. total .. ") [" .. tier_lbl .. "]"
        if ph == "depth" then
            txt = i18n.t("phase_depth") .. " [" .. tier_lbl .. "]"
        elseif ph == "fluid" then
            txt = i18n.t("phase_fluid") .. " [" .. tier_lbl .. "]"
        end
        local pw = math.max(120, status_max_w - 76)
        nebel.ui.progress_bar(10, by + 4, pw, 20, p, txt)
        if nebel.ui.button(890, 10 + pw + 6, by + 4, 66, 20, i18n.t("btn_cancel"), false, -1) then
            nebel.render.cancel()
            nebel.view.set_status(i18n.t("status_cancelled"))
        end
        tip("tip_cancel")
    else
        local sk = nebel.view.status_key()
        local st = (sk and sk ~= "") and i18n.t(sk) or nebel.view.status()
        local info = st .. "   [" .. tier_lbl .. " | " .. backend .. "]"
        nebel.ui.label(12, by + 8, info, 0.66, 0.74, 0.82, 1.0)
    end
end

local function draw_card_header(id, x, y, w, title, open)
    local prefix = open and "v " or "> "
    local clicked = nebel.ui.button(id, x, y, w, 24, prefix .. title, false, -1)
    return clicked
end

local function draw_desktop_sidebar(vw, vh)
    local sw = 294
    local sx = vw - sw
    local top_y = 46
    local view_h = vh - top_y
    nebel.ui.panel(sx, top_y, sw, view_h, 0.082, 0.092, 0.112, 0.97)
    nebel.ui.line(sx, top_y, sx, vh, 1.0, 0.18, 0.21, 0.27, 0.90)

    -- Mouse wheel scrolling when pointer is over the sidebar
    local mx, my = nebel.ui.pointer_pos()
    if mx >= sx and my >= top_y and not M.file_menu_open and not M.export_menu_open then
        local wy = nebel.ui.wheel_y()
        if wy ~= 0 then
            M.sidebar_scroll = M.sidebar_scroll - wy * 36.0
        end
    end
    local max_scroll = math.max(0.0, M.sidebar_content_h - (view_h - 12))
    M.sidebar_scroll = clamp(M.sidebar_scroll, 0.0, max_scroll)

    nebel.ui.push_clip(sx, top_y, sw, view_h)

    local card_x = sx + 8
    local card_w = sw - 20 -- leaves room for sleek scrollbar thumb on right
    local in_x = card_x + 8
    local iw = card_w - 16
    local y0 = top_y + 8 - M.sidebar_scroll
    local y = y0

    local lcount = nebel.layers.count()
    local active = nebel.layers.active()
    local show_depth = nebel.view.show_depth()

    -- =====================================================================
    -- CARD 1: PRESETS (Classic + Felix Wesch + Custom User Presets)
    -- =====================================================================
    local custom_rows = #presets.custom_order
    local c1_h = 38
    if M.sec_open.presets then
        -- header(24) + gap(6) + Classic lbl(15) + 2 rows(52) + Wesch lbl(17) + 2 rows(52)
        -- + Custom lbl(17) + Load/Save row(26) + custom_rows*26 + bottom(8)
        c1_h = 8 + 24 + 6 + 15 + 52 + 17 + 52 + 17 + 26 + custom_rows * 26 + 8
    end
    nebel.ui.card(card_x, y, card_w, c1_h)
    local cy = y + 7
    if draw_card_header(601, in_x, cy, iw - 84, i18n.t("sec_presets"), M.sec_open.presets) then
        M.sec_open.presets = not M.sec_open.presets
    end
    if nebel.ui.button(602, in_x + iw - 80, cy, 80, 24, i18n.t("btn_save_preset"), false, -1, lcount < 1 or custom_rows >= 16) then
        presets.save_current()
    end
    tip("tip_save_preset")
    cy = cy + 30

    if M.sec_open.presets then
        local pw = (iw - 6) * 0.5
        nebel.ui.label(in_x, cy, i18n.t("sec_presets_classic"), 0.58, 0.66, 0.76, 1.0)
        cy = cy + 15
        for i, pname in ipairs(presets.classic_order) do
            local col = (i - 1) % 2
            local row = math.floor((i - 1) / 2)
            local plbl = i18n.t(presets.label_keys[pname] or pname)
            draw_preset_pill(300 + i, in_x + col * (pw + 6), cy + row * 26, pw, 23, pname, plbl)
        end
        cy = cy + 54

        nebel.ui.label(in_x, cy, i18n.t("sec_presets_wesch"), 0.78, 0.74, 0.62, 1.0)
        cy = cy + 15
        for i, pname in ipairs(presets.wesch_order) do
            local col = (i - 1) % 2
            local row = math.floor((i - 1) / 2)
            local plbl = i18n.t(presets.label_keys[pname] or pname)
            draw_preset_pill(310 + i, in_x + col * (pw + 6), cy + row * 26, pw, 23, pname, plbl)
        end
        cy = cy + 54

        nebel.ui.label(in_x, cy, i18n.t("sec_presets_custom"), 0.62, 0.78, 0.90, 1.0)
        cy = cy + 15
        if nebel.ui.button(610, in_x, cy, pw, 22, i18n.t("btn_load_presets"), false, -1) then
            presets.import_file()
        end
        tip("tip_load_presets")
        if nebel.ui.button(611, in_x + pw + 6, cy, pw, 22, i18n.t("btn_export_presets"), false, -1, lcount < 1 and custom_rows == 0) then
            presets.export_file()
        end
        tip("tip_export_presets")
        cy = cy + 26

        for i = 1, custom_rows do
            local cname = presets.custom_order[i]
            if cname then
                draw_preset_pill(350 + i, in_x, cy, iw - 28, 22, cname, cname)
                if nebel.ui.button(370 + i, in_x + iw - 24, cy, 24, 22, "X", false, -1) then
                    presets.delete_custom(cname)
                    break
                end
                cy = cy + 26
            end
        end
    end
    y = y + c1_h + 8

    -- =====================================================================
    -- CARD 2: BRUSH & DEPTH ZONE
    -- =====================================================================
    local c2_h = 38
    if M.sec_open.tools then
        -- header(30) + 2 tool rows(54) + depth row(28 if show_depth) + 3 brush sliders(87)
        -- + checkbox(24) + clear protect(26) + depth sliders(3 * 29 if lcount>0) + pad(8)
        c2_h = 7 + 30 + 54 + (show_depth and 28 or 0) + (3 * SL_STEP) + 25 + 28 + (lcount > 0 and (3 * SL_STEP + 6) or 0) + 6
    end
    nebel.ui.card(card_x, y, card_w, c2_h)
    cy = y + 7
    if draw_card_header(603, in_x, cy, iw - 82, i18n.t("sec_tools"), M.sec_open.tools) then
        M.sec_open.tools = not M.sec_open.tools
    end
    local auto_lock = nebel.brush.get_auto_depth()
    if nebel.ui.button(115, in_x + iw - 78, cy, 78, 24, i18n.t("btn_autolock"), auto_lock, -1) then
        nebel.brush.set_auto_depth(not auto_lock)
        nebel.view.set_status((not auto_lock) and i18n.t("status_autolock_on") or i18n.t("status_autolock_off"))
    end
    tip("tip_autolock")
    cy = cy + 30

    if M.sec_open.tools then
        local cur_tool = nebel.brush.get_tool()
        local tw = (iw - 8) / 3
        for i, t in ipairs(tools.tools) do
            local col = (i - 1) % 3
            local row = math.floor((i - 1) / 3)
            if nebel.ui.button(100 + i, in_x + col * (tw + 4), cy + row * 27, tw, 24, i18n.t(t.label_key), cur_tool == t.id, -1) then
                nebel.brush.set_tool(t.id)
            end
            tip(t.tip_key)
        end
        cy = cy + 54

        if show_depth then
            local dw = (iw - 8) / 3
            for i, dt in ipairs(tools.depth_tools) do
                if nebel.ui.button(110 + i, in_x + (i - 1) * (dw + 4), cy, dw, 23, i18n.t(dt.label_key), cur_tool == dt.id, -1) then
                    nebel.brush.set_tool(dt.id)
                end
                tip(dt.tip_key)
            end
            if nebel.ui.button(113, in_x + 2 * (dw + 4), cy, dw, 23, i18n.t("btn_reset_depth"), false, -1) then
                nebel.view.reset_depth()
            end
            tip("tip_reset_depth")
            cy = cy + 28
        end

        local rad_v = nebel.brush.get_radius()
        local rad, c1 = nebel.ui.slider(120, in_x, cy, iw, SL_H, i18n.t("sl_brush_size"),
            rad_v, 0.01, 0.40, 0.11, string.format("%d%%", math.floor(rad_v * 250 + 0.5)))
        tip("tip_brush_size")
        if c1 then nebel.brush.set_radius(rad) end
        cy = cy + SL_STEP

        local op_v = nebel.brush.get_opacity()
        local op, c2 = nebel.ui.slider(121, in_x, cy, iw, SL_H, i18n.t("sl_opacity"),
            op_v, 0.05, 1.0, 0.65, pipeline.format_value(op_v, "pct"))
        tip("tip_opacity")
        if c2 then nebel.brush.set_opacity(op) end
        cy = cy + SL_STEP

        local sf_v = nebel.brush.get_softness()
        local sf, c3 = nebel.ui.slider(122, in_x, cy, iw, SL_H, i18n.t("sl_softness"),
            sf_v, 0.0, 1.0, 0.55, pipeline.format_value(sf_v, "pct"))
        tip("tip_softness")
        if c3 then nebel.brush.set_softness(sf) end
        cy = cy + SL_STEP

        local show_z = nebel.view.show_zone()
        if nebel.ui.checkbox(123, in_x, cy, iw, 21, i18n.t("chk_paint_zone"), show_z) then
            nebel.view.set_show_zone(not show_z)
        end
        tip("tip_paint_zone")
        cy = cy + 25

        if nebel.ui.button(124, in_x, cy, iw, 22, i18n.t("btn_clear_protect"), false, -1) then
            nebel.brush.clear_protect()
        end
        tip("tip_clear_protect")
        cy = cy + 28

        if lcount > 0 then
            nebel.ui.line(in_x, cy - 2, in_x + iw, cy - 2, 1.0, 0.20, 0.24, 0.30, 0.7)
            cy = cy + 4
            for i, sl in ipairs(pipeline.depth_sliders) do
                draw_layer_slider(200 + i, in_x, cy, iw, active, sl)
                cy = cy + SL_STEP
            end
        end
    end
    y = y + c2_h + 8

    -- =====================================================================
    -- CARD 3: FOG LAYERS (+ Add | Fill | Dup + Layer List + Opacity)
    -- =====================================================================
    local c3_h = 38
    if M.sec_open.layers then
        c3_h = 7 + 30 + 27 + (lcount * 25) + (lcount > 0 and (SL_STEP + 4) or 0) + 6
    end
    nebel.ui.card(card_x, y, card_w, c3_h)
    cy = y + 7
    if draw_card_header(604, in_x, cy, iw, i18n.t("sec_layers"), M.sec_open.layers) then
        M.sec_open.layers = not M.sec_open.layers
    end
    cy = cy + 30

    if M.sec_open.layers then
        local aw = (iw - 8) / 3
        if nebel.ui.button(140, in_x, cy, aw, 23, i18n.t("btn_add_layer"), false, -1, lcount >= 8) then
            pipeline.add_named_layer()
        end
        tip("tip_add_layer")
        if nebel.ui.button(141, in_x + aw + 4, cy, aw, 23, i18n.t("btn_fill_layer"), false, -1, lcount < 1) then
            nebel.layers.fill(active)
        end
        tip("tip_fill_layer")
        if nebel.ui.button(142, in_x + 2 * (aw + 4), cy, aw, 23, i18n.t("btn_dup_layer"), false, -1, lcount < 1 or lcount >= 8) then
            nebel.layers.duplicate(active)
        end
        tip("tip_dup_layer")
        cy = cy + 27

        for i = 1, lcount do
            local name = nebel.layers.name(i) or ("Layer " .. i)
            local vis = (nebel.layers.get(i, "visible") or 1) >= 0.5
            if nebel.ui.button(150 + i, in_x, cy, iw - 84, 22, name, i == active, -1) then
                nebel.layers.select(i)
            end
            if nebel.ui.button(160 + i, in_x + iw - 80, cy, 24, 22, vis and "V" or "-", vis, -1) then
                nebel.layers.set(i, "visible", vis and 0 or 1)
                nebel.view.push_undo()
            end
            tip("tip_layer_vis")
            if nebel.ui.button(170 + i, in_x + iw - 52, cy, 24, 22, "C", false, -1) then
                nebel.layers.clear(i)
            end
            tip("tip_layer_clear")
            if nebel.ui.button(180 + i, in_x + iw - 24, cy, 24, 22, "X", false, -1, lcount <= 1) then
                nebel.layers.remove(i)
                break
            end
            tip("tip_layer_del")
            cy = cy + 25
        end

        if lcount > 0 then
            cy = cy + 4
            local lop = nebel.layers.get(active, "opacity") or 1.0
            local nop, cop, rel = nebel.ui.slider(189, in_x, cy, iw, SL_H, i18n.t("sl_layer_opacity"),
                lop, 0.0, 1.0, 1.0, pipeline.format_value(lop, "pct"))
            tip("tip_layer_opacity")
            if cop then nebel.layers.set(active, "opacity", nop) end
            if rel then nebel.view.push_undo() end
        end
    end
    y = y + c3_h + 8

    -- =====================================================================
    -- CARD 4: ATMOSPHERE & LIGHT (+ Live Preview, Color, Fine Detail)
    -- =====================================================================
    if lcount > 0 then
        local c4_h = 38
        if M.sec_open.atmo then
            local n_sl = #pipeline.atmo_sliders + #pipeline.light_sliders + 2 -- + Warmth + Tint
            local det_h = 26 + (M.sec_open.detail and (#pipeline.detail_sliders * SL_STEP + 4) or 0)
            c4_h = 7 + 30 + 24 + 27 + 25 + (n_sl * SL_STEP) + 6 + det_h + 6
        end
        nebel.ui.card(card_x, y, card_w, c4_h)
        cy = y + 7
        if draw_card_header(605, in_x, cy, iw, i18n.t("sec_atmosphere"), M.sec_open.atmo) then
            M.sec_open.atmo = not M.sec_open.atmo
        end
        cy = cy + 30

        if M.sec_open.atmo then
            -- Optional Live Preview toggle (P5)
            local lp = nebel.render.live_preview()
            if nebel.ui.checkbox(192, in_x, cy, iw, 21, i18n.t("chk_live_preview"), lp) then
                nebel.render.set_live_preview(not lp)
            end
            tip("tip_live_preview")
            cy = cy + 24

            local half = (iw - 6) * 0.5
            if nebel.ui.button(184, in_x, cy, half, 23, i18n.t("btn_seed"), false, -1) then
                local cur = nebel.layers.get(active, "noise_seed") or 1337
                nebel.layers.set(active, "noise_seed", ((cur * 1664525 + 1013904223) % 9000) + 1)
                nebel.view.push_undo()
                nebel.view.set_status(i18n.t("status_seed"))
            end
            tip("tip_seed")
            if nebel.ui.button(185, in_x + half + 6, cy, half, 23, i18n.t("btn_skytint"), false, -1) then
                nebel.view.sample_airlight(-1, -1)
                presets.clear_active()
                nebel.view.push_undo()
            end
            tip("tip_skytint")
            cy = cy + 27

            local use_proc = (nebel.layers.get(active, "struct_procedural") or 1) >= 0.5
            if nebel.ui.checkbox(190, in_x, cy, half, 21, i18n.t("chk_struct_proc"), use_proc) then
                nebel.layers.set(active, "struct_procedural", use_proc and 0 or 1)
                presets.clear_active()
                nebel.view.push_undo()
            end
            tip("tip_struct_proc")
            local use_tex = (nebel.layers.get(active, "struct_texture") or 1) >= 0.5
            if nebel.ui.checkbox(191, in_x + half + 6, cy, half, 21, i18n.t("chk_struct_tex"), use_tex) then
                nebel.layers.set(active, "struct_texture", use_tex and 0 or 1)
                presets.clear_active()
                nebel.view.push_undo()
            end
            tip("tip_struct_tex")
            cy = cy + 25

            for i, sl in ipairs(pipeline.atmo_sliders) do
                draw_layer_slider(210 + i, in_x, cy, iw, active, sl)
                cy = cy + SL_STEP
            end

            for i, sl in ipairs(pipeline.light_sliders) do
                draw_layer_slider(220 + i, in_x, cy, iw, active, sl)
                cy = cy + SL_STEP
            end

            -- Orthogonal Fog Warmth (Blue <-> Gold) & Tint (Green <-> Rose)
            local ar = nebel.layers.get(active, "airlight_r") or 0.80
            local ag = nebel.layers.get(active, "airlight_g") or 0.85
            local ab = nebel.layers.get(active, "airlight_b") or 0.90
            local base_l = clamp((ar + ag + ab) / 3.0, 0.55, 0.94)
            local warmth = clamp((ar - ab) / 0.36, -1.0, 1.0)
            local tint   = clamp(((ar + ab) * 0.5 - ag) / 0.14, -1.0, 1.0)

            local nw, cw, rw = nebel.ui.slider(240, in_x, cy, iw, SL_H, i18n.t("sl_warmth"),
                warmth, -1.0, 1.0, 0.0, pipeline.format_value(warmth, "signed"))
            tip("tip_warmth")
            if cw then
                nebel.layers.set(active, "airlight_r", clamp(base_l + 0.18 * nw + 0.045 * tint, 0.15, 1.0))
                nebel.layers.set(active, "airlight_g", clamp(base_l - 0.095 * tint, 0.15, 1.0))
                nebel.layers.set(active, "airlight_b", clamp(base_l - 0.18 * nw + 0.045 * tint, 0.15, 1.0))
                presets.clear_active()
                warmth = nw
            end
            if rw then nebel.view.push_undo() end
            cy = cy + SL_STEP

            local nt, ct, rt = nebel.ui.slider(241, in_x, cy, iw, SL_H, i18n.t("sl_tint"),
                tint, -1.0, 1.0, 0.0, pipeline.format_value(tint, "signed"))
            tip("tip_tint")
            if ct then
                nebel.layers.set(active, "airlight_r", clamp(base_l + 0.18 * warmth + 0.045 * nt, 0.15, 1.0))
                nebel.layers.set(active, "airlight_g", clamp(base_l - 0.095 * nt, 0.15, 1.0))
                nebel.layers.set(active, "airlight_b", clamp(base_l - 0.18 * warmth + 0.045 * nt, 0.15, 1.0))
                presets.clear_active()
            end
            if rt then nebel.view.push_undo() end
            cy = cy + SL_STEP + 4

            -- Collapsible Fine Detail sub-section (Edge Matting & Grain Match)
            if draw_card_header(606, in_x, cy, iw, i18n.t("sec_detail"), M.sec_open.detail) then
                M.sec_open.detail = not M.sec_open.detail
            end
            cy = cy + 28
            if M.sec_open.detail then
                for i, sl in ipairs(pipeline.detail_sliders) do
                    draw_layer_slider(230 + i, in_x, cy, iw, active, sl)
                    cy = cy + SL_STEP
                end
            end
        end
        y = y + c4_h + 8
    end

    -- =====================================================================
    -- CARD 5: RENDER ENGINE (Fast / Studio / Ultra)
    -- =====================================================================
    local c5_h = M.sec_open.quality and (7 + 30 + 26 + 8) or 38
    nebel.ui.card(card_x, y, card_w, c5_h)
    cy = y + 7
    if draw_card_header(607, in_x, cy, iw, i18n.t("sec_quality"), M.sec_open.quality) then
        M.sec_open.quality = not M.sec_open.quality
    end
    cy = cy + 30

    if M.sec_open.quality then
        local cur_q = nebel.render.quality()
        local q_list = {
            { id = "fast",   key = "q_fast" },
            { id = "studio", key = "q_studio" },
            { id = "ultra",  key = "q_ultra" },
        }
        local qw = (iw - 8) / 3
        for i, q in ipairs(q_list) do
            if nebel.ui.button(90 + i, in_x + (i - 1) * (qw + 4), cy, qw, 24, i18n.t(q.key), cur_q == q.id, -1) then
                nebel.render.set_quality(q.id)
            end
            tip("tip_quality")
        end
    end
    y = y + c5_h + 10

    M.sidebar_content_h = (y - y0) + 8
    nebel.ui.pop_clip()

    -- Subtle vertical scrollbar thumb
    if M.sidebar_content_h > view_h - 12 then
        local track_h = view_h - 16
        local thumb_h = clamp(track_h * (view_h / M.sidebar_content_h), 26, track_h)
        local ratio = max_scroll > 0 and (M.sidebar_scroll / max_scroll) or 0
        local thumb_y = top_y + 8 + ratio * (track_h - thumb_h)
        nebel.ui.panel(sx + sw - 7, thumb_y, 4, thumb_h, 0.36, 0.44, 0.56, 0.72)
    end
end

local function draw_mobile_drawer(vw, vh)
    local dh = M.drawer_open and 172 or 44
    local dy = vh - dh
    nebel.ui.panel(0, dy, vw, dh, 0.08, 0.09, 0.115, 0.97)
    nebel.ui.line(0, dy, vw, dy, 1.0, 0.20, 0.24, 0.30, 0.9)

    local ph = nebel.render.phase()
    if is_rendering_phase(ph) then
        nebel.ui.progress_bar(8, dy - 24, vw - 16, 20, nebel.render.progress(), i18n.t("phase_rendering"))
    end

    -- 4 Tabs (Brush | Fog | Presets | Layers) + Hide/Show
    local tabs = {
        { "tools",   i18n.t("tab_tools") },
        { "fog",     i18n.t("tab_fog") },
        { "presets", i18n.t("tab_presets") },
        { "layers",  i18n.t("tab_layers") },
    }
    local hide_w = 46
    local tw = (vw - hide_w - 30) / 4
    for i, tb in ipairs(tabs) do
        if nebel.ui.button(400 + i, 6 + (i - 1) * (tw + 4), dy + 6, tw, 32, tb[2], M.mobile_tab == tb[1], -1) then
            M.mobile_tab = tb[1]
            M.drawer_open = true
        end
    end
    if nebel.ui.button(410, vw - hide_w - 6, dy + 6, hide_w, 32, M.drawer_open and i18n.t("btn_hide") or i18n.t("btn_show"), false, -1) then
        M.drawer_open = not M.drawer_open
    end

    if not M.drawer_open then return end
    local cy = dy + 44
    local active = nebel.layers.active()
    local lcount = nebel.layers.count()

    if M.mobile_tab == "tools" then
        -- 6 tools compact strip (Fog, Erase, Protect, Grad, Sun, Tint)
        local bw = (vw - 32) / 6
        local cur = nebel.brush.get_tool()
        for i, t in ipairs(tools.tools) do
            if nebel.ui.button(420 + i, 6 + (i - 1) * (bw + 4), cy, bw, 32, i18n.t(t.label_key), cur == t.id, -1) then
                nebel.brush.set_tool(t.id)
            end
        end
        -- Quick view toggles: Zone | AutoLock | Depth | Split
        local qw = (vw - 24) / 4
        if nebel.ui.button(427, 6, cy + 36, qw, 28, i18n.t("btn_mask"), nebel.view.show_mask(), -1) then
            nebel.view.set_show_mask(not nebel.view.show_mask())
        end
        if nebel.ui.button(428, 6 + qw + 4, cy + 36, qw, 28, i18n.t("btn_autolock"), nebel.brush.get_auto_depth(), -1) then
            nebel.brush.set_auto_depth(not nebel.brush.get_auto_depth())
        end
        if nebel.ui.button(429, 6 + 2 * (qw + 4), cy + 36, qw, 28, i18n.t("btn_depth"), nebel.view.show_depth(), -1) then
            nebel.view.set_show_depth(not nebel.view.show_depth())
        end
        if nebel.ui.button(432, 6 + 3 * (qw + 4), cy + 36, qw, 28, i18n.t("btn_split"), nebel.view.split_enabled(), -1) then
            nebel.view.set_split(not nebel.view.split_enabled())
        end
        local half = (vw - 24) * 0.5
        local rv = nebel.brush.get_radius()
        local r, cr = nebel.ui.slider(430, 8, cy + 72, half, 34, i18n.t("sl_brush_size"),
            rv, 0.01, 0.40, 0.11, string.format("%d%%", math.floor(rv * 250 + 0.5)))
        if cr then nebel.brush.set_radius(r) end
        local sv = nebel.brush.get_softness()
        local sf, cs = nebel.ui.slider(431, 16 + half, cy + 72, half, 34, i18n.t("sl_softness"),
            sv, 0.0, 1.0, 0.55, pipeline.format_value(sv, "pct"))
        if cs then nebel.brush.set_softness(sf) end

    elseif M.mobile_tab == "fog" and lcount > 0 then
        local half = (vw - 24) * 0.5
        local use_proc = (nebel.layers.get(active, "struct_procedural") or 1) >= 0.5
        if nebel.ui.checkbox(438, 8, cy, half, 26, i18n.t("chk_struct_proc"), use_proc) then
            nebel.layers.set(active, "struct_procedural", use_proc and 0 or 1)
            presets.clear_active()
        end
        local use_tex = (nebel.layers.get(active, "struct_texture") or 1) >= 0.5
        if nebel.ui.checkbox(439, 16 + half, cy, half, 26, i18n.t("chk_struct_tex"), use_tex) then
            nebel.layers.set(active, "struct_texture", use_tex and 0 or 1)
            presets.clear_active()
        end
        local dv = nebel.layers.get(active, "density") or 1.6
        local d, cd, rd = nebel.ui.slider(440, 8, cy + 32, half, 36, i18n.t("sl_density"),
            dv, 0.0, 4.0, 1.55, pipeline.format_value(dv, "num"))
        if cd then nebel.layers.set(active, "density", d); presets.clear_active() end
        if rd then nebel.view.push_undo() end

        local nv = nebel.layers.get(active, "depth_min") or 0.40
        local n, cn, rn = nebel.ui.slider(441, 16 + half, cy + 32, half, 36, i18n.t("sl_depth_min"),
            nv, 0.0, 0.95, 0.40, pipeline.format_value(nv, "pct"))
        if cn then
            nebel.layers.set(active, "depth_min", n); presets.clear_active()
            if nebel.brush.get_auto_depth() then nebel.brush.set_auto_depth(false) end
        end
        if rn then nebel.view.push_undo() end

        local hv = nebel.layers.get(active, "height_falloff") or 1.4
        local hf, ch, rh = nebel.ui.slider(442, 8, cy + 74, half, 36, i18n.t("sl_height_falloff"),
            hv, 0.0, 6.0, 1.40, pipeline.format_value(hv, "num"))
        if ch then nebel.layers.set(active, "height_falloff", hf); presets.clear_active() end
        if rh then nebel.view.push_undo() end

        local ar = nebel.layers.get(active, "airlight_r") or 0.80
        local ag = nebel.layers.get(active, "airlight_g") or 0.85
        local ab = nebel.layers.get(active, "airlight_b") or 0.90
        local base_l = clamp((ar + ag + ab) / 3.0, 0.55, 0.94)
        local wv = clamp((ar - ab) / 0.36, -1.0, 1.0)
        local nw, cw, rw = nebel.ui.slider(443, 16 + half, cy + 74, half, 36, i18n.t("sl_warmth"),
            wv, -1.0, 1.0, 0.0, pipeline.format_value(wv, "signed"))
        if cw then
            nebel.layers.set(active, "airlight_r", clamp(base_l + 0.18 * nw, 0.15, 1.0))
            nebel.layers.set(active, "airlight_b", clamp(base_l - 0.18 * nw, 0.15, 1.0))
            presets.clear_active()
        end
        if rw then nebel.view.push_undo() end

    elseif M.mobile_tab == "presets" then
        -- Full-name 2x4 preset grid with swatch mood bars + Save / Load / Export row
        local pw = (vw - 22) * 0.5
        for i, pname in ipairs(presets.order) do
            local col = (i - 1) % 2
            local row = math.floor((i - 1) / 2)
            local plbl = i18n.t(presets.label_keys[pname] or pname)
            draw_preset_pill(460 + i, 8 + col * (pw + 6), cy + row * 24, pw, 22, pname, plbl)
        end
        local bw3 = (vw - 28) / 3
        local by3 = cy + 98
        if nebel.ui.button(475, 8, by3, bw3, 24, i18n.t("btn_save_preset"), false, -1, lcount < 1) then
            presets.save_current()
        end
        if nebel.ui.button(476, 8 + bw3 + 6, by3, bw3, 24, i18n.t("btn_load_presets"), false, -1) then
            presets.import_file()
        end
        if nebel.ui.button(477, 8 + 2 * (bw3 + 6), by3, bw3, 24, i18n.t("btn_export_presets"), false, -1, lcount < 1 and #presets.custom_order == 0) then
            presets.export_file()
        end

    elseif M.mobile_tab == "layers" then
        local aw = (vw - 28) / 4
        if nebel.ui.button(450, 8, cy, aw, 32, i18n.t("btn_add_layer"), false, -1, lcount >= 8) then
            pipeline.add_named_layer()
        end
        if nebel.ui.button(455, 8 + aw + 4, cy, aw, 32, i18n.t("btn_fill_layer"), false, -1, lcount < 1) then
            nebel.layers.fill(active)
        end
        if nebel.ui.button(456, 8 + 2 * (aw + 4), cy, aw, 32, i18n.t("btn_dup_layer"), false, -1, lcount < 1 or lcount >= 8) then
            nebel.layers.duplicate(active)
        end
        if nebel.ui.button(457, 8 + 3 * (aw + 4), cy, aw, 32, i18n.t("btn_file_menu"), false, -1) then
            nebel.io.save_project()
        end
        local l_show = math.min(lcount, 3)
        if l_show > 0 then
            local lw = (vw - 16 - (l_show - 1) * 6) / l_show
            for i = 1, l_show do
                if nebel.ui.button(450 + i, 8 + (i - 1) * (lw + 6), cy + 38, lw, 30, nebel.layers.name(i) or ("L" .. i), i == active, -1) then
                    nebel.layers.select(i)
                end
            end
            local lop = nebel.layers.get(active, "opacity") or 1.0
            local nop, cop, rop = nebel.ui.slider(459, 8, cy + 76, vw - 16, 36, i18n.t("sl_layer_opacity"),
                lop, 0.0, 1.0, 1.0, pipeline.format_value(lop, "pct"))
            if cop then nebel.layers.set(active, "opacity", nop) end
            if rop then nebel.view.push_undo() end
        end
    end
end

function M.draw(vw, vh)
    presets.poll_imports()
    M.show_sun_guide = false
    M.show_horizon_guide = false

    local touch = nebel.ui.is_touch_mode()
    draw_top_bar(vw, touch)
    if touch then
        draw_mobile_drawer(vw, vh)
    else
        draw_desktop_sidebar(vw, vh)
    end
    draw_bottom_status_bar(vw, vh, touch)
    draw_canvas_overlays(vw, vh, touch)
    draw_popovers(vw, touch)
    tutorial.draw(vw, vh, touch)
    draw_brush_cursor()
end

return M
