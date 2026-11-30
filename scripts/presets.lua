-- Nebel Photographer Fog Presets & Custom User Presets (MIT License)
-- Edit or add presets here without recompiling the C engine (press F5 to reload).

local i18n = require("i18n")

local M = {
    active_name = nil,
    custom_order = {},
    custom = {},
}

M.classic_order = {
    "Morning Valley", "Woodland Mist",
    "Backlit Wildlife", "Moody Overcast",
}

M.wesch_order = {
    "Birch Silence", "Autumn Veil",
    "White Stillness", "River Drift",
}

M.order = {
    "Morning Valley", "Woodland Mist",
    "Backlit Wildlife", "Moody Overcast",
    "Birch Silence", "Autumn Veil",
    "White Stillness", "River Drift",
}

M.label_keys = {
    ["Morning Valley"]   = "preset_valley",
    ["Woodland Mist"]    = "preset_woodland",
    ["Backlit Wildlife"] = "preset_wildlife",
    ["Moody Overcast"]   = "preset_overcast",
    ["Birch Silence"]    = "preset_birch",
    ["Autumn Veil"]      = "preset_autumn",
    ["White Stillness"]  = "preset_stillness",
    ["River Drift"]      = "preset_river",
}

M.tip_keys = {
    ["Morning Valley"]   = "tip_preset_valley",
    ["Woodland Mist"]    = "tip_preset_woodland",
    ["Backlit Wildlife"] = "tip_preset_wildlife",
    ["Moody Overcast"]   = "tip_preset_overcast",
    ["Birch Silence"]    = "tip_preset_birch",
    ["Autumn Veil"]      = "tip_preset_autumn",
    ["White Stillness"]  = "tip_preset_stillness",
    ["River Drift"]      = "tip_preset_river",
}

M.param_keys = {
    "density", "height_falloff", "horizon_y",
    "depth_min", "depth_max", "depth_feather", "opacity",
    "airlight_r", "airlight_g", "airlight_b",
    "sun_x", "sun_y", "sun_strength", "sun_anisotropy",
    "noise_scale", "noise_amount", "bloom_amount", "god_rays",
    "shadow_pool", "fluid_flow", "delight_strength",
    "grain_match", "edge_refine", "struct_procedural", "struct_texture",
}

M.presets = {
    ["Morning Valley"] = {
        density = 1.65,
        height_falloff = 2.6,
        horizon_y = 0.44,
        depth_min = 0.40,
        depth_max = 0.96,
        depth_feather = 0.09,
        opacity = 1.0,
        airlight_r = 0.80,
        airlight_g = 0.86,
        airlight_b = 0.94,
        sun_x = 0.74,
        sun_y = 0.24,
        sun_strength = 0.55,
        sun_anisotropy = 0.68,
        noise_scale = 5.5,
        noise_amount = 0.78,
        bloom_amount = 0.40,
        god_rays = 0.45,
        shadow_pool = 0.55,
        fluid_flow = 0.68,
        delight_strength = 0.18,
        grain_match = 1.0,
        edge_refine = 0.88,
        struct_procedural = 1,
        struct_texture = 1,
    },
    ["Woodland Mist"] = {
        density = 1.45,
        height_falloff = 1.1,
        horizon_y = 0.36,
        depth_min = 0.42,
        depth_max = 1.0,
        depth_feather = 0.12,
        opacity = 1.0,
        airlight_r = 0.70,
        airlight_g = 0.79,
        airlight_b = 0.80,
        sun_x = 0.28,
        sun_y = 0.22,
        sun_strength = 0.45,
        sun_anisotropy = 0.62,
        noise_scale = 6.5,
        noise_amount = 0.82,
        bloom_amount = 0.38,
        god_rays = 0.55,
        shadow_pool = 0.50,
        fluid_flow = 0.75,
        delight_strength = 0.22,
        grain_match = 1.1,
        edge_refine = 0.92,
        struct_procedural = 1,
        struct_texture = 1,
    },
    ["Backlit Wildlife"] = {
        density = 1.55,
        height_falloff = 0.75,
        horizon_y = 0.24,
        depth_min = 0.44,
        depth_max = 1.0,
        depth_feather = 0.10,
        opacity = 1.0,
        airlight_r = 0.96,
        airlight_g = 0.82,
        airlight_b = 0.60,
        sun_x = 0.22,
        sun_y = 0.24,
        sun_strength = 1.00,
        sun_anisotropy = 0.76,
        noise_scale = 4.8,
        noise_amount = 0.76,
        bloom_amount = 0.65,
        god_rays = 0.85,
        shadow_pool = 0.45,
        fluid_flow = 0.62,
        delight_strength = 0.14,
        grain_match = 1.0,
        edge_refine = 0.95,
        struct_procedural = 1,
        struct_texture = 1,
    },
    ["Moody Overcast"] = {
        density = 2.00,
        height_falloff = 0.85,
        horizon_y = 0.40,
        depth_min = 0.34,
        depth_max = 1.0,
        depth_feather = 0.11,
        opacity = 1.0,
        airlight_r = 0.64,
        airlight_g = 0.70,
        airlight_b = 0.78,
        sun_x = 0.50,
        sun_y = 0.15,
        sun_strength = 0.12,
        sun_anisotropy = 0.35,
        noise_scale = 5.2,
        noise_amount = 0.70,
        bloom_amount = 0.18,
        god_rays = 0.05,
        shadow_pool = 0.40,
        fluid_flow = 0.60,
        delight_strength = 0.35,
        grain_match = 1.15,
        edge_refine = 0.85,
        struct_procedural = 1,
        struct_texture = 1,
    },
    -- Fine-art quiet nature photography moods inspired by Felix Wesch (felixwesch.de)
    ["Birch Silence"] = {
        density = 1.38,
        height_falloff = 0.42,
        horizon_y = 0.22,
        depth_min = 0.36,
        depth_max = 1.0,
        depth_feather = 0.16,
        opacity = 1.0,
        airlight_r = 0.84,
        airlight_g = 0.86,
        airlight_b = 0.88,
        sun_x = 0.38,
        sun_y = 0.16,
        sun_strength = 0.26,
        sun_anisotropy = 0.52,
        noise_scale = 4.2,
        noise_amount = 0.56,
        bloom_amount = 0.36,
        god_rays = 0.14,
        shadow_pool = 0.28,
        fluid_flow = 0.56,
        delight_strength = 0.52,
        grain_match = 1.05,
        edge_refine = 0.94,
        struct_procedural = 1,
        struct_texture = 0,
    },
    ["Autumn Veil"] = {
        density = 1.48,
        height_falloff = 0.58,
        horizon_y = 0.24,
        depth_min = 0.40,
        depth_max = 1.0,
        depth_feather = 0.14,
        opacity = 1.0,
        airlight_r = 0.95,
        airlight_g = 0.86,
        airlight_b = 0.70,
        sun_x = 0.30,
        sun_y = 0.18,
        sun_strength = 0.72,
        sun_anisotropy = 0.66,
        noise_scale = 4.5,
        noise_amount = 0.58,
        bloom_amount = 0.46,
        god_rays = 0.44,
        shadow_pool = 0.32,
        fluid_flow = 0.70,
        delight_strength = 0.44,
        grain_match = 1.0,
        edge_refine = 0.94,
        struct_procedural = 1,
        struct_texture = 1,
    },
    ["White Stillness"] = {
        density = 2.45,
        height_falloff = 0.20,
        horizon_y = 0.12,
        depth_min = 0.36,
        depth_max = 1.0,
        depth_feather = 0.18,
        opacity = 1.0,
        airlight_r = 0.90,
        airlight_g = 0.92,
        airlight_b = 0.95,
        sun_x = 0.50,
        sun_y = 0.12,
        sun_strength = 0.14,
        sun_anisotropy = 0.40,
        noise_scale = 3.2,
        noise_amount = 0.24,
        bloom_amount = 0.36,
        god_rays = 0.0,
        shadow_pool = 0.18,
        fluid_flow = 0.35,
        delight_strength = 0.72,
        grain_match = 0.90,
        edge_refine = 0.95,
        struct_procedural = 0,
        struct_texture = 0,
    },
    ["River Drift"] = {
        density = 1.95,
        height_falloff = 3.30,
        horizon_y = 0.50,
        depth_min = 0.38,
        depth_max = 0.94,
        depth_feather = 0.08,
        opacity = 1.0,
        airlight_r = 0.76,
        airlight_g = 0.82,
        airlight_b = 0.90,
        sun_x = 0.72,
        sun_y = 0.22,
        sun_strength = 0.28,
        sun_anisotropy = 0.58,
        noise_scale = 4.6,
        noise_amount = 0.78,
        bloom_amount = 0.30,
        god_rays = 0.22,
        shadow_pool = 0.62,
        fluid_flow = 0.86,
        delight_strength = 0.32,
        grain_match = 1.05,
        edge_refine = 0.90,
        struct_procedural = 1,
        struct_texture = 1,
    },
}

function M.clear_active()
    M.active_name = nil
end

function M.swatch_rgb(name)
    local p = M.presets[name] or M.custom[name]
    if not p then return 0.75, 0.82, 0.90 end
    return p.airlight_r or 0.78, p.airlight_g or 0.84, p.airlight_b or 0.90
end

function M.apply(name)
    local p = M.presets[name] or M.custom[name]
    if not p or nebel.layers.count() < 1 then
        return false
    end
    local idx = nebel.layers.active()
    for k, v in pairs(p) do
        nebel.layers.set(idx, k, v)
    end
    M.active_name = name
    nebel.view.push_undo()
    nebel.view.set_status(i18n.t("status_preset"))
    nebel.audio.play("assets/sounds/ui_click.wav", 0.4)
    return true
end

local MAX_CUSTOM = 16

local valid_keys = {}
for _, k in ipairs(M.param_keys) do
    valid_keys[k] = true
end

local function capture_current_params()
    if nebel.layers.count() < 1 then return nil end
    local idx = nebel.layers.active()
    local p = {}
    for _, k in ipairs(M.param_keys) do
        local v = nebel.layers.get(idx, k)
        if v ~= nil then p[k] = v end
    end
    return p
end

function M.serialize_text(custom_only)
    local lines = { "# NEBEL_PRESET_V1" }
    local wrote = 0
    for _, name in ipairs(M.custom_order) do
        local p = M.custom[name]
        if p then
            lines[#lines + 1] = "[" .. name .. "]"
            for _, k in ipairs(M.param_keys) do
                if p[k] ~= nil then
                    lines[#lines + 1] = string.format("%s=%.4f", k, p[k])
                end
            end
            wrote = wrote + 1
        end
    end
    if wrote == 0 and not custom_only then
        local cur = capture_current_params()
        if cur then
            lines[#lines + 1] = "[Custom Look]"
            for _, k in ipairs(M.param_keys) do
                if cur[k] ~= nil then
                    lines[#lines + 1] = string.format("%s=%.4f", k, cur[k])
                end
            end
        end
    end
    return table.concat(lines, "\n") .. "\n"
end

function M.save_custom()
    return nebel.io.write_pref_text("user_presets.txt", M.serialize_text(true))
end

local function parse_into_custom(raw)
    if not raw or raw == "" then return 0, nil end
    local cur = nil
    local added = 0
    local first_name = nil
    for line in raw:gmatch("[^\r\n]+") do
        local trimmed = line:match("^%s*(.-)%s*$")
        if trimmed ~= "" and trimmed:sub(1, 1) ~= "#" then
            local header = trimmed:match("^%[(.+)%]$")
            if header and header ~= "" then
                header = header:sub(1, 28)
                if not M.custom[header] then
                    if #M.custom_order < MAX_CUSTOM then
                        M.custom[header] = {}
                        M.custom_order[#M.custom_order + 1] = header
                        cur = M.custom[header]
                        added = added + 1
                        if not first_name then first_name = header end
                    else
                        cur = nil
                    end
                else
                    M.custom[header] = {}
                    cur = M.custom[header]
                    added = added + 1
                    if not first_name then first_name = header end
                end
            elseif cur then
                local k, v = trimmed:match("^([%w_]+)%s*=%s*([%-%.%d]+)$")
                if k and v and valid_keys[k] then
                    local num = tonumber(v)
                    if num then cur[k] = num end
                end
            end
        end
    end
    return added, first_name
end

function M.load_custom()
    M.custom_order = {}
    M.custom = {}
    local raw = nebel.io.read_pref_text("user_presets.txt")
    parse_into_custom(raw)
end

function M.export_file()
    local text = M.serialize_text(false)
    if not text or text == "# NEBEL_PRESET_V1\n" then return false end
    return nebel.io.export_presets(text)
end

function M.import_file()
    nebel.io.import_presets()
end

function M.import_text(raw)
    local count, first = parse_into_custom(raw)
    if count > 0 then
        M.save_custom()
        if first and nebel.layers.count() > 0 then
            M.apply(first)
        end
        nebel.view.set_toast(i18n.t("status_preset_imported") .. " (" .. count .. ")", 2800)
        nebel.view.set_status(i18n.t("status_preset_imported"))
    end
    return count
end

function M.poll_imports()
    local raw = nebel.io.take_imported_presets()
    if raw and raw ~= "" then
        M.import_text(raw)
    end
end

function M.save_current()
    if nebel.layers.count() < 1 or #M.custom_order >= MAX_CUSTOM then
        return nil
    end
    local n = #M.custom_order + 1
    local name = "Look " .. n
    while M.custom[name] do
        n = n + 1
        name = "Look " .. n
    end
    local p = capture_current_params()
    if not p then return nil end
    M.custom[name] = p
    M.custom_order[#M.custom_order + 1] = name
    M.active_name = name
    M.save_custom()
    nebel.view.set_toast(i18n.t("status_preset_saved") .. ": " .. name, 2400)
    nebel.view.set_status(i18n.t("status_preset_saved"))
    return name
end

function M.delete_custom(name)
    if not M.custom[name] then return false end
    M.custom[name] = nil
    for i, k in ipairs(M.custom_order) do
        if k == name then
            table.remove(M.custom_order, i)
            break
        end
    end
    if M.active_name == name then M.active_name = nil end
    M.save_custom()
    return true
end

return M
