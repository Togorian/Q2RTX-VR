// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2020-2021, NVIDIA CORPORATION. All rights reserved.
// Copyright (C) 2021 Frank Richter
// Copyright (C) 2026 Togorian, to the extent of rights held in project additions.
// Capsule fade/finite-thickness coverage follows the selected NVIDIA beam shader
// in source/baseline/b2-consolidated215/shaders/baseline/vkpt/shader/
// path_tracer_hit_shaders.h (pt_logic_beam and pt_logic_beam_intersection).
// Adapted to orthogonal rays against a flat surface, with CPU alpha-run caching.
// This is a flat-surface geometry preview, without
// world lighting, tone mapping or reflected imagery; it creates no GPU resources.
#ifndef B2_CROSSHAIR_PREVIEW_H
#define B2_CROSSHAIR_PREVIEW_H

#define B2_CH_PREVIEW_WIDTH 106
#define B2_CH_PREVIEW_HEIGHT 88
// Four background fills plus these mark fills: at most 1,024 fill quads.
// Existing menu text/caption glyphs are separate ordinary UI primitives.
#define B2_CH_PREVIEW_SPANS 1020
typedef struct { unsigned char x,y,width,alpha,panel; } b2_crosshair_span_t;
typedef struct {
    bool valid;
    float key[B2_CH_COUNT+5];
    unsigned rebuilds,count;
    b2_crosshair_span_t spans[B2_CH_PREVIEW_SPANS];
    unsigned char pixels[2][B2_CH_PREVIEW_HEIGHT][B2_CH_PREVIEW_WIDTH];
} b2_crosshair_preview_t;

static inline float b2_crosshair_capsule_coverage(float x,float y,
    const b2_crosshair_segment_t *segment,float radius,float alpha,float softness)
{
    float dx=segment->x1-segment->x0,dy=segment->y1-segment->y0;
    float length2=dx*dx+dy*dy;
    if (!isfinite(radius) || radius<=0 || radius>65504.f ||
        !isfinite(softness) || length2<=.000000000001f) return 0;
    float t=Q_clipf(((x-segment->x0)*dx+(y-segment->y0)*dy)/length2,0,1);
    dx=x-(segment->x0+t*dx);dy=y-(segment->y0+t*dy);
    float distance2=dx*dx+dy*dy;
    if (distance2>=radius*radius) return 0;
    float half_chord=sqrtf(max(0.f,radius*radius-distance2));
    if (half_chord<=0) return 0;
    float fade=(1.f-sqrtf(distance2)/radius)*(half_chord/radius);
    float factor=softness<=0 ? 1.f : powf(Q_clipf(fade,0,1),softness);
    factor=Q_clipf(factor,0,1);
    float smooth=factor*factor*(3.f-2.f*factor);
    // World marks sit .35 units in front of an opaque surface. Its depth clips
    // the back of the rounded beam just as maxT clips the shader's ray interval.
    float surface=Q_clipf((.35f+half_chord)/(2.f*half_chord),0,1);
    return alpha*(.75f*factor+.25f*smooth)*surface;
}

static inline bool b2_crosshair_preview_runs(b2_crosshair_preview_t *cache,int levels)
{
    cache->count=0;
    for (int panel=0;panel<2;panel++) for (int y=0;y<B2_CH_PREVIEW_HEIGHT;y++) {
        for (int x=0;x<B2_CH_PREVIEW_WIDTH;) {
            int value=(cache->pixels[panel][y][x]*levels+127)/255;
            int first=x++;
            while (x<B2_CH_PREVIEW_WIDTH &&
                (cache->pixels[panel][y][x]*levels+127)/255==value) x++;
            if (!value) continue;
            if (cache->count>=B2_CH_PREVIEW_SPANS) return false;
            cache->spans[cache->count++]=(b2_crosshair_span_t){
                (unsigned char)first,(unsigned char)y,(unsigned char)(x-first),
                (unsigned char)((value*255+levels/2)/levels),(unsigned char)panel};
        }
    }
    return true;
}

static inline void b2_crosshair_preview_update(b2_crosshair_preview_t *cache,
    const float values[B2_CH_COUNT],int shape,float radius_percent,float scale,
    float beam_width,float softness)
{
    float key[B2_CH_COUNT+5];
    memcpy(key,values,sizeof(float)*B2_CH_COUNT);
    // RGB is applied by the draw consumer, so colour-only changes reuse coverage.
    for (unsigned i=B2_CH_RED;i<B2_CH_COUNT;i++) key[i]=0;
    key[B2_CH_COUNT]=(float)shape;key[B2_CH_COUNT+1]=radius_percent;
    key[B2_CH_COUNT+2]=scale;key[B2_CH_COUNT+3]=beam_width;key[B2_CH_COUNT+4]=softness;
    if (cache->valid && !memcmp(cache->key,key,sizeof(key))) return;
    memcpy(cache->key,key,sizeof(key));cache->valid=true;cache->rebuilds++;
    memset(cache->pixels,0,sizeof(cache->pixels));cache->count=0;
    if (!isfinite(beam_width) || beam_width<=0 || !isfinite(softness)) return;
    for (int panel=0;panel<2;panel++) {
        float distance=panel?512.f:256.f,projection=680.f/distance;
        b2_crosshair_layout_t mark;
        if (!b2_crosshair_layout(distance,scale,values,&mark)) return;
        float radius=beam_width*(float)mark.diameter*.5f;
        if (!isfinite(radius) || radius<=0 || radius>65504.f) return;
        b2_crosshair_segment_t segments[B2_CROSSHAIR_MAX_SEGMENTS];
        int count=b2_crosshair_segments(&mark,shape,radius_percent,segments);
        for (int y=0;y<B2_CH_PREVIEW_HEIGHT;y++) for (int x=0;x<B2_CH_PREVIEW_WIDTH;x++) {
            float px=((float)x+.5f-B2_CH_PREVIEW_WIDTH*.5f)/projection;
            float py=((float)y+.5f-B2_CH_PREVIEW_HEIGHT*.5f)/projection;
            float alpha=0;
            for (int i=0;i<count;i++) {
                float a=b2_crosshair_capsule_coverage(px,py,&segments[i],radius,mark.alpha,softness);
                alpha+=a*(1.f-alpha);
            }
            cache->pixels[panel][y][x]=(unsigned char)floorf(Q_clipf(alpha,0,1)*255.f+.5f);
        }
    }
    // Equal-alpha horizontal runs are batched by the existing white-picture UI
    // renderer. Bound emitted fill quads, not GPU draw calls. Reduce precision
    // only for an unusually fragmented mark, never truncate a partly drawn shape.
    const int levels[]={16,8,4,2,1};
    for (unsigned i=0;i<sizeof(levels)/sizeof(levels[0]);i++)
        if (b2_crosshair_preview_runs(cache,levels[i])) return;
    cache->count=0;
}
#endif
