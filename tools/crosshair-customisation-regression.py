# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Togorian, to the extent of rights held in project additions.
"""Exercise the selected VR crosshair geometry, collision traces and menu handlers.

Run in an x64 MSVC developer shell with --output NEW_DIRECTORY outside source.
No game, graphics, headset or player files are opened. Pre-feature controls must
fail the new geometry and live-input cases, while defaults match rc.5 exactly.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import runpy
import subprocess

ROOT = Path(__file__).resolve().parents[1]
ENGINE = 'source/current/palace-fresh514/source/engine_037/reference_b_b2_polish93-r2.c'
MENU = 'source/current/rc-refine466/source/engine_022/menu.c'
VR = 'source/current/rc-refine466/source/vr_menu466.inc'
SETTINGS = 'source/current/rc-refine466/source/b2_crosshair_settings.h'
PREVIEW = 'source/current/rc-refine466/source/b2_crosshair_preview.h'
CONTROLS = 'source/current/rc-refine466/source/b2_crosshair_menu.inc'
UI = 'source/baseline/b2-comfort-feedback304/source/engine_027/ui.c'
TRANSPARENCY = 'source/baseline/b2-consolidated215/inputs/origin-003/src/refresh/vkpt/transparency.c'
REPEAT = 'source/baseline/b2-comfort-feedback304/source/b2_repeat304.inc'

# Exact pre-feature geometry body from 0.8.5-rc.5, commit 01bdd9283569e61b5d941c0784810bd14f5d6106.
# Only its function name changes in the fixture. This is the default-compatibility
# oracle and the negative control, not another implementation of the new settings.
LEGACY = r'''static int legacy_geometry(const b2_reticle_aim_t *aim, float scale, entity_t beams[12])
{
    vec3_t end,centre;
    trace_t trace;
    if (!aim || !beams || !isfinite(scale)) return 0;
    scale=Q_clipf(scale,.1f,4.f);
    VectorMA(aim->origin,8192.f,aim->forward,end);
    if (!b2_reticle_trace(aim->origin,end,&trace)) return 0;
    VectorCopy(trace.endpos,centre);
    float raw_distance=Distance(aim->origin,centre);
    if (!isfinite(raw_distance) || raw_distance<=.000001f) return 0;
    float distance=max(4.f,raw_distance);
    float near_scale=min(1.f,distance/256.f);
    int diameter=max(1,min(3,(int)floorf(3.f*near_scale+.5f)));
    float alpha=.95f*min(1.f,3.f*near_scale/(float)diameter);
    float outer=min(4.f,tanf(DEG2RAD(.75f*scale))*distance),inner=outer*.80f;
    float max_surface=max(2.f,outer*4.f),max_segment=max(.75f,((outer-inner)/3.f)*6.f);
    const float *axes[4]={aim->right,aim->right,aim->up,aim->up};
    const float signs[4]={1.f,-1.f,1.f,-1.f};
    int count=0;
    for (int arm=0;arm<4;arm++) for (int segment=0;segment<3;segment++) {
        vec3_t start,finish;
        float offset0=signs[arm]*(inner+(outer-inner)*(float)segment/3.f);
        float offset1=signs[arm]*(inner+(outer-inner)*(float)(segment+1)/3.f);
        if (!b2_reticle_project(aim->origin,centre,axes[arm],offset0,max_surface,start) ||
            !b2_reticle_project(aim->origin,centre,axes[arm],offset1,max_surface,finish)) continue;
        float span=Distance(start,finish);
        if (!isfinite(span) || span<=.000001f || span>max_segment) continue;
        entity_t *beam=&beams[count++];
        memset(beam,0,sizeof(*beam));
        beam->flags=RF_TRANSLUCENT|RF_BEAM|B2_RF_WORLD_RETICLE;
        beam->skinnum=-1;
        for (unsigned i=0;i<4;i++) beam->rgba.u8[i]=255;
        beam->alpha=alpha;beam->frame=diameter;
        VectorCopy(start,beam->origin);VectorCopy(finish,beam->oldorigin);
    }
    return count;
}'''

# Exact rc.6 preview, renamed only, retained to demonstrate its rectangular ends.
LEGACY_PREVIEW = r'''static void legacy_preview_mark(int x,int y,float distance,float scale,
    const float values[B2_CH_COUNT])
{
    b2_crosshair_layout_t mark;
    if (!b2_crosshair_layout(distance,scale,values,&mark)) return;
    // A shared illustrative projection keeps the near/far size relationship.
    // World surface projection, coverage and lighting remain game-dependent.
    const float projection=800.f/distance;
    int inner=(int)floorf(mark.inner*projection+.5f);
    int outer=(int)floorf(mark.outer*projection+.5f);
    int width=max(1,(int)floorf(mark.diameter*projection+.5f));
    int length=max(1,outer-inner);
    color_t colour;
    for (unsigned i=0;i<3;i++) colour.u8[i]=mark.rgb[i];
    colour.u8[3]=255;
    R_DrawFill32(x+inner,y-width/2,length,width,colour.u32);
    R_DrawFill32(x-outer,y-width/2,length,width,colour.u32);
    R_DrawFill32(x-width/2,y+inner,width,length,colour.u32);
    R_DrawFill32(x-width/2,y-outer,width,length,colour.u32);
}'''


def function(text, name):
    match = re.search(r'^(?:static )?(?:inline )?(?:bool|void|int|menuSound_t)\s+' + re.escape(name) +
                      r'\([^;]*?\)\s*\{', text, re.M)
    if not match:
        raise ValueError('Missing function: ' + name)
    end, depth = match.end(), 1
    while depth:
        depth += (text[end] == '{') - (text[end] == '}')
        end += 1
    return text[match.start():end]


def fixture(variant):
    proof = []

    def read(path):
        raw = (ROOT / path).read_bytes()
        proof.append(dict(path=path, sha256=hashlib.sha256(raw).hexdigest()))
        return raw.decode('utf-8').replace('\r\n', '\n')

    engine, menu, vr, controls, ui, trans = [read(p) for p in (ENGINE, MENU, VR, CONTROLS, UI, TRANSPARENCY)]
    settings = read(SETTINGS)
    preview = read(PREVIEW)
    repeat = read(REPEAT)
    repeat = repeat[repeat.index('static struct {'):repeat.index('static float B2UI_Value304(')]
    template = read('tools/crosshair-customisation.c.in')
    read('tools/crosshair-customisation-regression.py')
    geometry = '\n\n'.join(function(engine, n) for n in
                           ('b2_reticle_vector', 'b2_reticle_trace', 'b2_reticle_project', 'b2_reticle_project_xy', 'b2_reticle_geometry'))
    sliders = '\n\n'.join(function(menu, n) for n in
                          ('Slider_Push', 'Slider_Pop', 'Slider_Click', 'Slider_MouseMove', 'Slider_Key', 'Slider_DoSlide',
                           'SpinControl_Push', 'SpinControl_Pop', 'SpinControl_DoSlide', 'SpinControl_DoEnter'))
    helpers = '\n\n'.join(function(vr, n) for n in ('B2VR_Styled', 'B2VR_Slider', 'B2VR_Spin', 'B2VR_AddReset320'))
    route_start = ui.index('    if (Cvar_VariableInteger("b2_openxr") && menu && menu->name && !Q_stricmp(menu->name,"crosshair")) {')
    route = ui[route_start:ui.index('\n    }', route_start)+6].replace('Q_stricmp', 'strcmp')
    if variant == 'pre-feature-geometry':
        geometry = geometry.replace(function(engine, 'b2_reticle_geometry'),
                                    LEGACY.replace('legacy_geometry', 'b2_reticle_geometry', 1))
    if variant == 'pre-live-input':
        sliders = sliders.replace('    B2CH_Live(s);', '    /* Pre-feature: no live crosshair write. */')
    if variant == 'pre-circle-shape':
        settings = settings.replace('if (shape == B2_CH_CIRCLE) {', 'if (false) {', 1)
    if variant == 'pre-capsule-preview':
        template = '#define OLD_RECTANGLE_PREVIEW 1\n' + template
    repeat_steps = function(menu,'B2CH_RepeatSteps')
    if variant == 'pre-rgb-speed':
        repeat_steps = 'static int B2CH_RepeatSteps(const menuSlider_t *s,int direction){(void)s;(void)direction;return 1;}'
    if variant == 'pre-rgb-rc7-speed':
        repeat_steps = repeat_steps.replace(
            'return held>=1800?24:held>=1400?16:held>=1000?8:held>=700?4:held>=400?2:1;',
            'return held>=1000?24:held>=400?8:1;')
    capacity_start = engine.index('    b2_client.entity_capacity=base+(base<=MAX_ENTITIES-reticle_needed ?')
    capacity = engine[capacity_start:engine.index(';',capacity_start)+1]
    prepare = function(engine,'b2_reticle_prepare')
    prepare_start = prepare.index('    int first=b2_client.entity_base+b2_client.teleport_count;')
    prepare_capacity = prepare[prepare_start:prepare.index('    const entity_t *gun=NULL;',prepare_start)]
    prepare_capacity = prepare_capacity.replace('return;', 'return false;')
    replacements = {
        'SETTINGS': settings,
        'PREVIEW': preview,
        'GEOMETRY': geometry,
        'LEGACY_GEOMETRY': LEGACY,
        'BEAM_GUARD': function(trans, 'b2_reticle_beam_valid'),
        'MENU_HELPERS': helpers,
        'MENU_SIZE': function(menu, 'Menu_Size'),
        'CROSSHAIR_MENU': controls.replace('#include "b2_crosshair_settings.h"', '').replace('#include "b2_crosshair_preview.h"', ''),
        'LEGACY_PREVIEW': LEGACY_PREVIEW,
        'CAPACITY': capacity,
        'PREPARE_CAPACITY': prepare_capacity,
        'REPEAT': repeat,
        'REPEAT_STEPS': repeat_steps,
        'SLIDERS': sliders,
        'ROUTE': route,
    }
    for key, value in replacements.items():
        marker = '/* ' + key + ' */'
        assert template.count(marker) == 1, marker
        template = template.replace(marker, value)
    # Freshness/owner selection stays ahead of this display-only geometry. Its
    # actual controller gate is exercised by held-fire-continuation-regression.
    for condition in ('!B2_AdvancingWorld()', 'b2_client.ui_interrupted', '!B2_InputFocused556()',
                      '!B2XR_InteractionReady()', 'visual->model!=model', '!b2w_clear_fire_hold('):
        assert condition in function(engine, 'b2_reticle_aim'), condition
    assert 'b2_crosshair_fields[i].initial,CVAR_ARCHIVE)' in engine
    assert 'restart' not in controls.lower() and 'applies immediately' not in controls.lower()
    # Colour is carried through the existing linear-light beam path, never
    # replaced by white. No renderer/shader resource or layout changes are needed.
    assert 'hdr_factor * decode_srgb(color.u8[i])' in function(trans, 'cast_u32_to_f32_color')
    shader_path = 'source/baseline/b2-consolidated215/shaders/baseline/vkpt/shader/path_tracer_hit_shaders.h'
    shader = read(shader_path)
    assert 'vec4 color = texelFetch(beam_color_buffer, beam_index);' in shader
    assert 'color.rgb *= color.a;' in shader
    return template, proof


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--output', type=Path, required=True)
    args = ap.parse_args()
    out = args.output.resolve()
    if out.exists() or out.is_relative_to(ROOT) or ROOT.is_relative_to(out):
        raise ValueError('Use a new output directory outside the source tree')
    run = runpy.run_path(str(ROOT / 'tools/rc7-regression.py'))['run']
    out.mkdir(parents=True)
    results = []
    for variant in ('current', 'pre-feature-geometry', 'pre-live-input', 'pre-circle-shape', 'pre-capsule-preview', 'pre-rgb-speed', 'pre-rgb-rc7-speed'):
        work = out / variant
        work.mkdir()
        source, proof = fixture(variant)
        (work / 'case.c').write_text(source, encoding='utf-8')
        (work / 'EXTRACTIONS.json').write_text(json.dumps(proof, indent=2)+'\n', encoding='utf-8')
        run(['cl.exe', '/nologo', '/W3', '/O1', '/MT', 'case.c', '/Fetest.exe', '/Fotest.obj',
             '/link', '/INCREMENTAL:NO'], work, work / 'compile.txt')
        if variant == 'current':
            run([work / 'test.exe'], work, work / 'run.txt', 30)
            results.append(dict(case=variant, exit=0))
        else:
            p = subprocess.run([str(work / 'test.exe')], cwd=work, capture_output=True, timeout=30)
            (work / 'run.txt').write_bytes(p.stdout+p.stderr)
            expected = {'pre-feature-geometry': b'now[0].frame==9',
                        'pre-live-input': b's->cvar->value==s->minvalue',
                        'pre-circle-shape': b'b2_reticle_geometry(&aim,1,output.beams)==24',
                        'pre-capsule-preview': b'edge>0&&edge<255',
                        'pre-rgb-speed': b'finished>=2000&&finished<=2300',
                        'pre-rgb-rc7-speed': b'finished>=2000&&finished<=2300'}[variant]
            assert p.returncode == 86 and expected in p.stderr, (variant, p.returncode, p.stderr)
            results.append(dict(case=variant, exit=p.returncode, expectedFailure=True))
        print(variant, 'PASS', flush=True)
    (out / 'COMPLETE.json').write_text(json.dumps(dict(status='PASSED', cases=results,
        headsetVerification=False, runtimeRenderingVerification=False), indent=2)+'\n', encoding='utf-8')


if __name__ == '__main__':
    main()
