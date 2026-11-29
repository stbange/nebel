-- Nebel Quick-Start Guide & Shortcuts Window (EN / DE / PL) (MIT License)

local i18n = require("i18n")

local M = {
    open = false,
    initialized = false,
    tab = "guide", -- "guide" | "keys"
    step = 1,
    total_steps = 4,
}

function M.init()
    M.initialized = true
    M.open = not nebel.platform.tutorial_dismissed()
end

function M.toggle()
    if not M.initialized then M.init() end
    if M.open then
        M.close()
    else
        M.open = true
        if M.step < 1 or M.step > M.total_steps then M.step = 1 end
    end
end

function M.close()
    M.open = false
    nebel.platform.set_tutorial_dismissed(true)
end

function M.draw(vw, vh, touch)
    if not M.initialized then M.init() end
    if not M.open then return end

    local cw = touch and math.min(vw - 18, 372) or math.min(vw - 320, 456)
    local ch = touch and 272 or 236
    local cx = touch and ((vw - cw) * 0.5) or 16
    local cy = touch and math.max(58, vh - 176 - ch) or math.max(56, vh - ch - 42)

    -- Subtle glowing border + dark glass panel
    nebel.ui.panel(cx - 1, cy - 1, cw + 2, ch + 2, 0.30, 0.52, 0.72, 0.92)
    nebel.ui.panel(cx, cy, cw, ch, 0.075, 0.092, 0.122, 0.97)

    local pad = 12
    local body_w = cw - pad * 2

    -- Header row: Tabs (Guide | Shortcuts) + Close button
    local tw = touch and 88 or 92
    if nebel.ui.button(904, cx + pad, cy + 8, tw, 24, i18n.t("tut_tab_guide"), M.tab == "guide", -1) then
        M.tab = "guide"
    end
    if nebel.ui.button(905, cx + pad + tw + 6, cy + 8, tw + 8, 24, i18n.t("tut_tab_keys"), M.tab == "keys", -1) then
        M.tab = "keys"
    end
    if nebel.ui.button(900, cx + cw - 94, cy + 8, 84, 24, i18n.t("tut_skip"), false, -1) then
        M.close()
        return
    end

    local y = cy + 42
    local lh = touch and 16 or 17

    if M.tab == "guide" then
        local sk = "tut_step" .. M.step .. "_"
        local nh = nebel.ui.wrapped_label(cx + pad, y, body_w, lh,
            i18n.t(sk .. "h"), 0.96, 0.97, 1.00, 1.0)
        y = y + math.max(1, nh) * lh + 6
        local n1 = nebel.ui.wrapped_label(cx + pad, y, body_w, lh,
            i18n.t(sk .. "b1"), 0.80, 0.85, 0.92, 1.0)
        y = y + math.max(1, n1) * lh + 5
        local n2 = nebel.ui.wrapped_label(cx + pad, y, body_w, lh,
            i18n.t(sk .. "b2"), 0.80, 0.85, 0.92, 1.0)
        y = y + math.max(1, n2) * lh + 5
        nebel.ui.wrapped_label(cx + pad, y, body_w, lh,
            i18n.t(sk .. "b3"), 0.72, 0.80, 0.89, 1.0)

        -- Step progress indicator dots
        for i = 1, M.total_steps do
            local dx = cx + pad + (i - 1) * 18
            local dy = cy + ch - 48
            if i == M.step then
                nebel.ui.panel(dx, dy, 12, 5, 0.36, 0.72, 0.96, 1.0)
            else
                nebel.ui.panel(dx, dy, 12, 5, 0.24, 0.28, 0.34, 0.9)
            end
        end
    else
        local mod = nebel.platform.is_macos() and "Cmd" or "Ctrl"
        local rows = {
            i18n.t("key_tools"),
            i18n.t("key_alt"),
            i18n.t("key_brush"),
            i18n.t("key_view"),
            i18n.t("key_compare"),
            i18n.t("key_render") .. " | " .. mod .. "+Z/O/S/E",
        }
        for _, line in ipairs(rows) do
            if y + lh <= cy + ch - 40 then
                local nl = nebel.ui.wrapped_label(cx + pad, y, body_w, lh, line, 0.84, 0.89, 0.95, 1.0)
                y = y + math.max(1, nl) * lh + 4
            end
        end
    end

    -- Bottom action row: Online Help | Back | Next / Start
    local by = cy + ch - 34
    local bh = 26
    local help_w = touch and 126 or 140
    if nebel.ui.button(901, cx + pad, by, help_w, bh, i18n.t("tut_open_help"), false, -1) then
        nebel.platform.open_help(i18n.lang())
    end
    if M.tab == "guide" then
        if M.step > 1 then
            if nebel.ui.button(902, cx + cw - 156, by, 68, bh, i18n.t("tut_back"), false, -1) then
                M.step = M.step - 1
            end
        end
        local next_lbl = (M.step < M.total_steps) and i18n.t("tut_next") or i18n.t("tut_done")
        if nebel.ui.accent_button(903, cx + cw - 82, by, 72, bh, next_lbl, M.step == M.total_steps, -1) then
            if M.step < M.total_steps then
                M.step = M.step + 1
            else
                M.close()
            end
        end
    end
end

return M
