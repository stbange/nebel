-- Nebel Render Pipeline Configuration (MIT License)
-- Defines default sample photos, localized layer templates, and grouped atmosphere sliders.

local i18n = require("i18n")

local M = {}

M.default_samples = {
    { label_key = "btn_sample_valley",   path = "assets/samples/alpine_valley.jpg" },
    { label_key = "btn_sample_wildlife", path = "assets/samples/forest_stag.jpg" },
}

M.depth_sliders = {
    { key = "depth_min",        label_key = "sl_depth_min",      tip_key = "tip_depth_min",      min = 0.0,  max = 0.95, def = 0.40, fmt = "pct" },
    { key = "depth_max",        label_key = "sl_depth_max",      tip_key = "tip_depth_max",      min = 0.15, max = 1.0,  def = 1.00, fmt = "pct" },
    { key = "depth_feather",    label_key = "sl_depth_feather",  tip_key = "tip_depth_feather",  min = 0.02, max = 0.35, def = 0.09, fmt = "pct" },
}

M.atmo_sliders = {
    { key = "density",          label_key = "sl_density",        tip_key = "tip_density",        min = 0.0,  max = 4.0,  def = 1.55, fmt = "num" },
    { key = "horizon_y",        label_key = "sl_horizon_y",      tip_key = "tip_horizon_y",      min = 0.05, max = 0.85, def = 0.40, fmt = "pct" },
    { key = "height_falloff",   label_key = "sl_height_falloff", tip_key = "tip_height_falloff", min = 0.0,  max = 6.0,  def = 1.40, fmt = "num" },
    { key = "noise_amount",     label_key = "sl_noise_amount",   tip_key = "tip_noise_amount",   min = 0.0,  max = 1.0,  def = 0.72, fmt = "pct" },
    { key = "noise_scale",      label_key = "sl_noise_scale",    tip_key = "tip_noise_scale",    min = 1.5,  max = 14.0, def = 5.00, fmt = "num1" },
    { key = "fluid_flow",       label_key = "sl_fluid_flow",     tip_key = "tip_fluid_flow",     min = 0.0,  max = 1.0,  def = 0.68, fmt = "pct" },
    { key = "shadow_pool",      label_key = "sl_shadow_pool",    tip_key = "tip_shadow_pool",    min = 0.0,  max = 1.0,  def = 0.55, fmt = "pct" },
    { key = "delight_strength", label_key = "sl_delight",        tip_key = "tip_delight",        min = 0.0,  max = 1.0,  def = 0.25, fmt = "pct" },
}

M.light_sliders = {
    { key = "sun_strength",     label_key = "sl_sun_strength",   tip_key = "tip_sun_strength",   min = 0.0,  max = 1.6,  def = 0.45, fmt = "pct" },
    { key = "god_rays",         label_key = "sl_god_rays",       tip_key = "tip_god_rays",       min = 0.0,  max = 1.5,  def = 0.35, fmt = "pct" },
    { key = "bloom_amount",     label_key = "sl_bloom",          tip_key = "tip_bloom",          min = 0.0,  max = 1.2,  def = 0.35, fmt = "pct" },
}

M.detail_sliders = {
    { key = "edge_refine",      label_key = "sl_edge_refine",    tip_key = "tip_edge_refine",    min = 0.0,  max = 1.0,  def = 0.90, fmt = "pct" },
    { key = "grain_match",      label_key = "sl_grain",          tip_key = "tip_grain",          min = 0.0,  max = 2.0,  def = 1.00, fmt = "pct" },
}

M.sliders = {}
for _, group in ipairs({ M.depth_sliders, M.atmo_sliders, M.light_sliders, M.detail_sliders }) do
    for _, sl in ipairs(group) do
        M.sliders[#M.sliders + 1] = sl
    end
end

function M.format_value(val, fmt)
    if fmt == "pct" then
        return string.format("%d%%", math.floor(val * 100.0 + 0.5))
    elseif fmt == "signed" then
        local iv = math.floor(val * 100.0 + (val >= 0 and 0.5 or -0.5))
        if iv > 0 then return "+" .. iv end
        return tostring(iv)
    elseif fmt == "num1" then
        return string.format("%.1f", val)
    end
    return string.format("%.2f", val)
end

function M.add_named_layer()
    local n = nebel.layers.count()
    local keys = { "layer_valley", "layer_ridge", "layer_forest", "layer_drift" }
    local title = i18n.t(keys[(n % #keys) + 1])
    local idx = nebel.layers.add(title)
    if idx > 0 and idx == 2 then
        nebel.layers.set(idx, "depth_min", 0.62)
        nebel.layers.set(idx, "depth_max", 1.0)
        nebel.layers.set(idx, "height_falloff", 0.6)
        nebel.layers.set(idx, "density", 1.8)
    end
    return idx
end

return M
