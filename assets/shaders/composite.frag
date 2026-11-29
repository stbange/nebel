in vec2 v_uv;
out vec4 frag_color;

uniform sampler2D u_orig;      /* Original linear photo */
uniform sampler2D u_fog;       /* Fogged linear RGB + fog opacity in .a */
uniform sampler2D u_bloom;     /* Blurred highlight veiling glare */
uniform sampler2D u_depth;     /* Normalized 3D depth map */
uniform sampler2D u_mask_vis;  /* Active layer painted mask for Mark Mode overlay */
uniform sampler2D u_prot_vis;  /* Protected foreground mask for Mark Mode overlay */

uniform float u_bloom_amount;
uniform float u_grain_sigma;
uniform float u_split_enabled;
uniform float u_split_pos;
uniform float u_show_depth;
uniform float u_show_mask;
uniform float u_show_zone;
uniform float u_show_before;
uniform float u_mask_depth_min;
uniform float u_mask_depth_max;
uniform float u_mask_depth_feather;
uniform vec2  u_sun_pos;
uniform float u_god_rays;

vec3 linear_to_srgb(vec3 c) {
    c = clamp(c, 0.0, 1.0);
    vec3 lo = c * 12.92;
    vec3 hi = 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055;
    return mix(hi, lo, step(c, vec3(0.0031308)));
}

float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

vec3 apply_paintable_zone_dots(vec3 srgb, float d_here, float pr) {
    float df = max(0.02, u_mask_depth_feather);
    float d_enter = smoothstep(u_mask_depth_min - df * 0.33, u_mask_depth_min + df * 0.67, d_here);
    float d_exit = (u_mask_depth_max < 0.985)
        ? (1.0 - smoothstep(u_mask_depth_max - 0.08, u_mask_depth_max + 0.04, d_here))
        : 1.0;
    float paintable = d_enter * d_exit * (1.0 - pr);
    if (paintable <= 0.01) return srgb;

    /* Subtle staggered screen-space polka-dot grid with soft dark halo for dark/bright legibility */
    vec2 p = gl_FragCoord.xy;
    float row = floor(p.y / 9.0);
    vec2 q = vec2(mod(p.x + mod(row, 2.0) * 4.5, 9.0), mod(p.y, 9.0)) - vec2(4.5);
    float dist = length(q);
    float dot_core = 1.0 - smoothstep(1.05, 1.80, dist);
    float dot_halo = 1.0 - smoothstep(1.55, 2.50, dist);

    vec3 c = mix(srgb, srgb * 0.45, dot_halo * paintable * 0.28);
    c = mix(c, vec3(0.30, 0.92, 0.86), dot_core * paintable * 0.62);
    return c;
}

void main() {
    float d_here = texture(u_depth, v_uv).r;
    float pr_here = texture(u_prot_vis, v_uv).r;

    if (u_show_depth > 0.5) {
        vec3 near_c = vec3(0.05, 0.11, 0.24);
        vec3 mid_c  = vec3(0.18, 0.58, 0.68);
        vec3 far_c  = vec3(0.96, 0.94, 0.86);
        vec3 vis = d_here < 0.5 ? mix(near_c, mid_c, d_here * 2.0) : mix(mid_c, far_c, (d_here - 0.5) * 2.0);
        if (u_show_zone > 0.5) {
            vis = apply_paintable_zone_dots(vis, d_here, pr_here);
        }
        frag_color = vec4(vis, 1.0);
        return;
    }

    vec3 orig = texture(u_orig, v_uv).rgb;
    if (u_show_before > 0.5) {
        frag_color = vec4(linear_to_srgb(orig), 1.0);
        return;
    }

    vec4 fog = texture(u_fog, v_uv);
    vec3 bloom = texture(u_bloom, v_uv).rgb;

    /* Depth-weighted atmospheric PSF halation */
    float depth_w_psf = 0.68 + 0.32 * smoothstep(0.20, 0.60, d_here);
    vec3 col = fog.rgb + bloom * (fog.a * u_bloom_amount * depth_w_psf * 0.75);

    /* Volumetric crepuscular sunbeams occluded by foreground 3D depth */
    if (u_god_rays > 0.001 && fog.a > 0.001) {
        float fg_vis = smoothstep(0.18, 0.46, d_here);
        if (fg_vis > 0.001) {
            float jitter = hash12(gl_FragCoord.xy);
            vec2 step_uv = (u_sun_pos - v_uv) * (0.85 / 16.0);
            vec2 s_uv = v_uv + step_uv * jitter;
            float decay = 1.0;
            float shaft = 0.0;
            for (int i = 0; i < 16; i++) {
                s_uv += step_uv;
                if (s_uv.x < 0.0 || s_uv.x > 1.0 || s_uv.y < 0.0 || s_uv.y > 1.0) break;
                float sd = texture(u_depth, s_uv).r;
                vec3 sc = texture(u_orig, s_uv).rgb;
                float slum = dot(sc, vec3(0.2126, 0.7152, 0.0722));
                float open = smoothstep(0.38, 0.68, sd);
                float bright = smoothstep(0.28, 0.88, sqrt(max(slum, 0.0)));
                shaft += open * bright * decay;
                decay *= 0.90;
            }
            float fog_w = smoothstep(0.0, 0.25, fog.a) * (0.30 + 0.70 * fog.a);
            float gain = (shaft / 16.0) * u_god_rays * fog_w * fg_vis * 0.65;
            col += vec3(1.18, 0.98, 0.70) * gain;
        }
    }

    if (u_grain_sigma > 0.00001 && fog.a > 0.001) {
        float g = (hash12(gl_FragCoord.xy) + hash12(gl_FragCoord.xy + vec2(17.1, 31.7)) - 1.0)
                  * u_grain_sigma * fog.a;
        col += vec3(g);
    }

    if (u_split_enabled > 0.5) {
        if (v_uv.x < u_split_pos) {
            col = orig;
        }
        if (abs(v_uv.x - u_split_pos) < 0.0020) {
            frag_color = vec4(0.95, 0.97, 1.0, 1.0);
            return;
        }
    }

    vec3 out_srgb = linear_to_srgb(col);
    bool on_before_side = (u_split_enabled > 0.5 && v_uv.x < u_split_pos);

    /* Optional subtle dotted color markings showing currently paintable fog area */
    if (u_show_zone > 0.5 && !on_before_side) {
        out_srgb = apply_paintable_zone_dots(out_srgb, d_here, pr_here);
    }

    /* Interactive Mark Mode overlay: translucent depth-aware cyan fog mask + emerald protect mask */
    if (u_show_mask > 0.5 && !on_before_side) {
        float m = texture(u_mask_vis, v_uv).r;
        float df = max(0.02, u_mask_depth_feather);
        float d_in = smoothstep(u_mask_depth_min - df * 0.33, u_mask_depth_min + df * 0.67, d_here);
        float d_out = (u_mask_depth_max < 0.985)
            ? (1.0 - smoothstep(u_mask_depth_max - 0.08, u_mask_depth_max + 0.04, d_here))
            : 1.0;
        float d_ok = d_in * d_out;
        float m_eff = m * (1.0 - pr_here);
        /* Show full brush stroke subtly, stronger where depth allows fog */
        float tint_a = clamp(m_eff * (0.12 + 0.34 * d_ok), 0.0, 0.48);
        vec3 marker_col = mix(vec3(0.45, 0.62, 0.78), vec3(0.32, 0.78, 0.98), d_ok);
        out_srgb = mix(out_srgb, marker_col, tint_a);
        if (pr_here > 0.001) {
            out_srgb = mix(out_srgb, vec3(0.22, 0.88, 0.52), clamp(pr_here * 0.42, 0.0, 0.42));
        }
    }

    frag_color = vec4(out_srgb, 1.0);
}
