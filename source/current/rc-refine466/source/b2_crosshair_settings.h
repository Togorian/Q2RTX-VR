// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Togorian, to the extent of rights held in project additions.
#ifndef B2_CROSSHAIR_SETTINGS_H
#define B2_CROSSHAIR_SETTINGS_H

// Shared by the world mark and its menu preview. Values are stored as percentages
// for shape and sRGB bytes for colour; no textures or render resources change.
enum { B2_CH_THICKNESS, B2_CH_LENGTH, B2_CH_GAP, B2_CH_RED, B2_CH_GREEN,
       B2_CH_BLUE, B2_CH_COUNT };
#define B2_CROSSHAIR_MAX_DIAMETER 9
enum { B2_CH_CROSS, B2_CH_CIRCLE };
#define B2_CROSSHAIR_MAX_SEGMENTS 24
typedef struct { float x0,y0,x1,y1; } b2_crosshair_segment_t;
static const struct {
    const char *name, *label, *initial;
    float minimum, maximum, step, fallback;
} b2_crosshair_fields[B2_CH_COUNT] = {
    {"b2_crosshair_thickness", "Arm thickness", "100", 50, 300, 25, 100},
    {"b2_crosshair_length", "Arm length", "100", 25, 300, 25, 100},
    {"b2_crosshair_gap", "Arm spread", "100", 0, 200, 10, 100},
    {"b2_crosshair_red", "Red", "255", 0, 255, 1, 255},
    {"b2_crosshair_green", "Green", "255", 0, 255, 1, 255},
    {"b2_crosshair_blue", "Blue", "255", 0, 255, 1, 255}
};
typedef struct {
    float inner, outer, alpha, base_outer;
    int diameter;
    unsigned char rgb[3];
} b2_crosshair_layout_t;

static inline float b2_crosshair_value(unsigned field, float value)
{
    if (field >= B2_CH_COUNT) return 0;
    if (!isfinite(value)) value = b2_crosshair_fields[field].fallback;
    return Q_clipf(value, b2_crosshair_fields[field].minimum,
                   b2_crosshair_fields[field].maximum);
}

static inline bool b2_crosshair_layout(float distance, float scale,
    const float values[B2_CH_COUNT], b2_crosshair_layout_t *out)
{
    if (!out || !values || !isfinite(distance) || distance <= .000001f ||
        !isfinite(scale)) return false;
    distance = max(4.f, distance);
    scale = Q_clipf(scale, .1f, 4.f);
    float near_scale = min(1.f, distance / 256.f);
    int base_diameter = max(1, min(3, (int)floorf(3.f * near_scale + .5f)));
    float base_outer = min(4.f, tanf(DEG2RAD(.75f * scale)) * distance);
    out->base_outer = base_outer;
    float base_inner = base_outer * .80f;
    float length = b2_crosshair_value(B2_CH_LENGTH, values[B2_CH_LENGTH]) / 100.f;
    float gap = b2_crosshair_value(B2_CH_GAP, values[B2_CH_GAP]) / 100.f;
    out->inner = base_inner * gap;
    // Preserve the original arithmetic at the default, including its rounding.
    out->outer = length == 1.f && gap == 1.f ? base_outer :
        out->inner + (base_outer - base_inner) * length;
    float thickness = b2_crosshair_value(B2_CH_THICKNESS, values[B2_CH_THICKNESS]) / 100.f;
    out->diameter = max(1, min(B2_CROSSHAIR_MAX_DIAMETER,
        (int)floorf((float)base_diameter * thickness + .5f)));
    // Retain near-surface coverage. Making the beam thicker must not fade it.
    out->alpha = .95f * min(1.f, 3.f * near_scale / (float)base_diameter);
    for (unsigned i = 0; i < 3; ++i)
        out->rgb[i] = (unsigned char)floorf(b2_crosshair_value(B2_CH_RED + i,
            values[B2_CH_RED + i]) + .5f);
    return true;
}

static inline int b2_crosshair_shape(float value)
{
    return isfinite(value) && value >= .5f ? B2_CH_CIRCLE : B2_CH_CROSS;
}

static inline int b2_crosshair_segment_count(int shape)
{
    return shape == B2_CH_CIRCLE ? B2_CROSSHAIR_MAX_SEGMENTS : 12;
}

static inline int b2_crosshair_segments(const b2_crosshair_layout_t *mark,
    int shape,float radius_percent,b2_crosshair_segment_t out[B2_CROSSHAIR_MAX_SEGMENTS])
{
    if (!mark || !out) return 0;
    if (shape == B2_CH_CIRCLE) {
        float radius=mark->base_outer*.9f*b2_crosshair_value(B2_CH_LENGTH,radius_percent)/100.f;
        for (int i=0;i<B2_CROSSHAIR_MAX_SEGMENTS;i++) {
            float a=DEG2RAD(360.f*(float)i/(float)B2_CROSSHAIR_MAX_SEGMENTS);
            float b=DEG2RAD(360.f*(float)(i+1)/(float)B2_CROSSHAIR_MAX_SEGMENTS);
            out[i]=(b2_crosshair_segment_t){radius*cosf(a),radius*sinf(a),radius*cosf(b),radius*sinf(b)};
        }
        // Exact closure avoids a floating-point seam at the final chord.
        out[B2_CROSSHAIR_MAX_SEGMENTS-1].x1=out[0].x0;
        out[B2_CROSSHAIR_MAX_SEGMENTS-1].y1=out[0].y0;
        return B2_CROSSHAIR_MAX_SEGMENTS;
    }
    const float signs[4]={1.f,-1.f,1.f,-1.f};
    for (int arm=0;arm<4;arm++) for (int segment=0;segment<3;segment++) {
        float a=signs[arm]*(mark->inner+(mark->outer-mark->inner)*(float)segment/3.f);
        float b=signs[arm]*(mark->inner+(mark->outer-mark->inner)*(float)(segment+1)/3.f);
        out[arm*3+segment]=arm<2 ? (b2_crosshair_segment_t){a,0,b,0} :
            (b2_crosshair_segment_t){0,a,0,b};
    }
    return 12;
}
#endif
