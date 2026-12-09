# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Togorian, to the extent of rights held in project additions.
"""Check diagnostic output and stock behaviour with independently timed head/input samples."""
import argparse
import hashlib
import json
from pathlib import Path
import runpy
import subprocess


ROOT = Path(__file__).resolve().parents[1]
TOOLS = ROOT / 'tools'
GROUP = runpy.run_path(str(TOOLS / 'held-fire-continuation-regression.py'))
COMMON = runpy.run_path(str(TOOLS / 'rc7-regression.py'))
SCENARIOS = ('head-100', 'head-101', 'grip-low', 'grip-moderate', 'limit')
CONTROLLER = 'source/current/right-menu409/source/b2_controller_impl409.inc'
BINDINGS = 'source/current/recentre347/final/source/b2_bindings_table287.inc'
COMBAT = 'source/current/rc-cleanup457/source/game_003/g_combat.c'
RC3 = '94b46450b876966b49fe16114a2627e07cf80c59'
RC3_PRE_SERVER = 'tools/held-fire-pre-server-rc3.c.in'
RC3_SHA256 = '936d1bfe790fbb513f192f2cb94ea75b9055646c97d86cec7641982c71ab3805'
INCLUDE = GROUP['ORIGINS'] + '/origin-084/include/refresh'
HEADERS = [INCLUDE + '/' + name for name in ('b2_weapon_presentation.h', 'b2_weapon_bridge.h',
           'b2_weapon_model.h', 'b2_weapon.h', 'b2_controller.h')] + [
    'source/current/right-menu409/source/b2_controller409.h',
    'source/current/input-comfort556/source/b2_input_pose556.h',
    'source/current/recentre347/final/source/b2_bindings287.h',
    'source/baseline/b2-comfort-interruption256/source/b2_snap256.h']
GAP_CASES = ('trace-392', 'trace-394', 'trace-398', 'trace-401', 'trace-403', 'trace-406',
             'partial-ssg', 'partial-chaingun', 'repeat-gap',
             'capture-101', 'fresh-head-stale', 'fresh-capture-stale', 'duplicate-wire',
             'backup-wire', 'changed-wire', 'foreign-wire', 'sample-skip', 'changed-world',
             'changed-binding', 'changed-hand', 'changed-model', 'changed-weapon', 'changed-client',
             'focus-loss', 'headset-loss', 'menu', 'death', 'release', 'selector', 'items',
             'grenade', 'bfg', 'capture-100', 'inferred-aim-expired', 'profile-change',
             'second-gap', 'read-only-first', 'first-successor-expired', 'obstructed-first',
             'mixed-fire-use', 'fresh-profile-change', 'fresh-binding-change', 'fresh-aim-expired',
             'expires-after-enter', 'invalid-owner-after-enter', 'changed-actor', 'pending-first-shot')
RECOVERY_FAILURE = b'fresh held command resumed on the stock READY tick'


def replace_once(source, original, replacement):
    if source.count(original) != 1:
        raise ValueError('Fixture seam changed: ' + original[:100])
    return source.replace(original, replacement)


def make_case(baseline=False):
    source, evidence = GROUP['fixture']('current')
    source = source[:source.index('static void sustained(')]
    section = GROUP['section']
    function = COMMON['function']

    def read(name):
        path = ROOT / name
        data = path.read_bytes()
        if not any(row['path'] == name for row in evidence):
            evidence.append({'path': name, 'sha256': hashlib.sha256(data).hexdigest()})
        return data.decode('utf-8').replace('\r\n', '\n')

    engine = read(GROUP['ENGINE'])
    math = read(GROUP['MATH'])
    controller = read(CONTROLLER)
    read('source/current/right-menu409/source/b2_controller409.h')
    source = '#include "current/right-menu409/source/b2_controller409.h"\n' + source
    bindings = read(BINDINGS)
    for name in HEADERS:
        read(name)
    combat = read(COMBAT)
    game = read(GROUP['GAME'])
    source = replace_once(source, 'int hand, inventory[32];', 'int hand, inventory[32]; bool connected,spectator;')
    source = replace_once(source, 'int pm_flags;', 'int pm_flags,pm_type;')
    source = replace_once(source, 'int health, deadflag, inuse,', 'int health, deadflag, inuse, movetype,')
    source = replace_once(source, 'uint32_t epoch; } combat;', 'uint32_t epoch; bool enabled,anchored,input_hold; } combat;')
    source = replace_once(source, 'static bool G_CombatObserver(edict_t *ent) { return false; }', '''
enum { PM_NORMAL, PM_FREEZE, MOVETYPE_WALK };
static edict_t *b2_observer=entities+1;
static struct { gclient_t *clients; } game={&player};
static struct { bool walk_faulted; } obs_trace;
static bool protected_observer_mode(void) { return true; }
''' + function(combat, 'G_CombatObserver'))
    source = replace_once(source, 'static edict_t *b2w_live_player(void) { return entities[1].health>0 ? entities+1 : NULL; }',
                          section(game, 'static edict_t *b2w_live_player(', 'static const gitem_t *b2w_item('))
    source = replace_once(source, 'entities[1].client=&player;', '''entities[1].client=&player;
    entities[1].movetype=MOVETYPE_WALK; player.pers.connected=true;
    combat.enabled=combat.anchored=true;''')
    source = replace_once(source, 'enum { B2B_FIRE, B2B_SELECT, B2B_ITEMS };',
                          '#include "current/recentre347/final/source/b2_bindings287.h"')
    stubs = section(source, 'static int B2B_Source(', 'static struct {\n    uint64_t id, last_blocked;')
    source = replace_once(source, stubs, '')
    extra = read('tools/held-fire-diagnostic.c.in')
    read('tools/held-fire-diagnostic-regression.py')
    read('tools/held-fire-continuation-regression.py')
    read('tools/rc7-regression.py')
    # Replace the old harness's narrow controller struct with the actual input
    # struct. Its isolated client globals need the fields PreServerFrame reads.
    old = section(source, 'static struct { bool fire_ready556', '; } b2_controller;') + '; } b2_controller;'
    source = replace_once(source, old, 'static b2c_state_t b2_controller;')
    source = replace_once(source, 'bool firing,headset_waiting,',
                          'bool origin_latched; unsigned world_epoch,recenter_epoch;\n'
                          '    struct { bool frame_open; } history;\n    bool firing,headset_waiting,')
    source = replace_once(source, 'enum { KEY_GAME=1 };', 'enum { KEY_GAME=1, ca_active=2 };')
    source = replace_once(source, 'struct { int key_dest; } cls={KEY_GAME};',
                          'struct { int key_dest,state; } cls={KEY_GAME,ca_active};')
    source = replace_once(source, '.motion=b2wn_motion,.grenade=b2w_grenade',
                          '.capabilities=B2W_CAP_FIRE,.suspend_hold=b2w_fire_suspend_hold,'
                          '.motion=b2wn_motion,.grenade=b2w_grenade')
    source = replace_once(source, 'static bool publication(enum geometry shape,bool physical)',
                          'static uint32_t fixture_head_ms,fixture_capture_age,fixture_step=8;\n'
                          'static unsigned fixture_destination=B2C_GAME;\n'
                          'static bool diagnostic_select(bool physical);\n'
                          'static bool publication(enum geometry shape,bool physical)')
    source = replace_once(source, 'b2_controller.intent.attack=physical && !b2w_actions_suppressed;',
                          '''b2_controller.intent.attack=diagnostic_select(physical);
    if (!b2_controller.valid || b2_controller.wait_neutral || !B2XR_InteractionReady() ||
        B2_UISimulationHeld() || !B2_InputFocused556() || cls.key_dest!=KEY_GAME || b2_client.combat_state.dead) {
        serial=b2_controller_sample.serial;
        B2W_CancelSelector(&b2w_selector);b2w_actions_suppressed=true;
        goto refuse;
    }''')
    source = replace_once(source, 'b2_controller_sample.hands[fire_source/6].trigger=physical ? .91f : 0;',
                          'assert(b2_controller_sample.hands[fire_source/6].trigger==(physical ? 1.f : 0));')
    source = replace_once(source, '.head_ms=now,.hand=hand,', '.head_ms=fixture_head_ms,.hand=hand,')
    source = replace_once(source, 'b2_controller_sample.serial=b2w_selector.serial=serial;',
                          'assert(b2_controller_sample.serial==serial && b2w_selector.serial==serial);')
    source = replace_once(source, 'b2_controller_sample.capture_ms=b2_controller_sample.head_ms=now;',
                          'assert(b2_controller_sample.capture_ms==now && '
                          'b2_controller_sample.head_ms==fixture_head_ms);')
    source = replace_once(source, 'now+=8; number++;', 'now+=fixture_step; number++;')
    source = replace_once(source, 'b2w_blocked_preview.active=false;\n        return packet.attack;',
                          'b2w_blocked_preview.active=false; b2w_published_serial=serial;\n'
                          '        return packet.attack;')
    # The stock fixture already selects the qualified hold and transport calls.
    # Include the transition notices immediately surrounding those calls too.
    before_blocked = section(engine, '        bool first=!b2w_blocked_preview.active;', '        if (blocked) b2w_track_fire_hold')
    source = replace_once(source, 'bool first=!b2w_blocked_preview.active;\n',
                          before_blocked.lstrip())
    # Place the real logger before the extracted hold code. The two original
    # modules keep separate counters even though this CPU case is one C unit.
    logger = section(engine, 'static unsigned b2w_trace_count;', '// A clear held input')
    backing = '''static uint64_t b2w_published_serial;
static unsigned b2w_owner_epoch;
static b2b_config_t b2b_live;
static bool b2b_initialised=true;
static struct {int integer;} fixture_trace_switch, fixture_dominant;
#define b2_controller_dominant (&fixture_dominant)
#define b2_fire_recovery_trace (&fixture_trace_switch)
#define Com_Printf printf
#undef B2W_TRACE_ENGINE
#undef B2W_CAUSE
'''
    backing += '\n'.join(function(bindings, n) for n in ('b2b_resolve', 'b2b_source', 'b2b_value')) + '\n'
    backing += '''
int B2B_Source(unsigned a,unsigned d) {return b2b_source(&b2b_live,a,d);}
float B2B_Value(const b2c_snapshot_t *s,unsigned a,unsigned d,unsigned axis)
{return b2b_value(s,B2B_Source(a,d),axis);}
unsigned B2B_Revision(void) {return binding;}
bool B2B_Quest316(void) {return false;}
'''
    source = replace_once(source, 'static void b2w_track_fire_hold(',
                          backing + logger + '\nstatic void b2w_track_fire_hold(')
    source = replace_once(source, '#define b2_controller_dominant (&dominant)',
                          '/* Use the same dominant hand as the engine logger. */')
    selector = section(math, 'void B2W_CancelSelector(', 'bool B2_BuildView(')
    reducer = '\n\n'.join(function(controller, n) for n in ('b2c_axis', 'b2cm_release409', 'b2c_clear',
                            'b2c_sample_valid', 'b2c_neutral', 'b2c_menu_stick316', 'b2c_step_turn'))
    selected = function(engine, 'B2W_PreServerFrame')
    if baseline:
        original = read(RC3_PRE_SERVER)
        if hashlib.sha256(original.encode()).hexdigest() != RC3_SHA256:
            raise ValueError('Selected rc.3 pre-server control changed')
        selected = function(original, 'B2W_PreServerFrame')
        extra = '#define FIXTURE_RC3 1\n' + extra
        selected = '#define b2w_suppress_actions() b2w_suppress_actions(false)\n' + selected + '\n#undef b2w_suppress_actions'
    pre_server = '\n\n'.join(('#include "baseline/b2-comfort-interruption256/source/b2_snap256.h"',
                              'enum { B2C_INVENTORY342=8 };', reducer,
                              function(engine, 'b2w_suppress_actions'), function(engine, 'b2w_suspend_cached_head'), selected))
    extra = replace_once(extra, '/* SELECTOR_AND_PRE_SERVER */', selector + '\n' + pre_server)
    extra = replace_once(extra, '/* SET_TRACE */', '''
    cvar_t game_trace_switch={.value=(float)trace_enabled};
    fixture_trace_switch.integer=trace_enabled;
    b2_game_fire_trace=&game_trace_switch;''')
    extra = replace_once(extra, '/* REPEAT_TRACE */', '''
        for (unsigned i=0;i<300;i++) {
            const char *reason=i%2 ? "fixture-a" : "fixture-b";
            for (unsigned duplicate=0;duplicate<3;duplicate++) {
                B2W_TRACE_ENGINE(reason,now,700);
                B2W_TRACE_GAME(reason,entities+1,NULL);
            }
        }''')
    extra = replace_once(extra, '/* CACHE_GAP_SCHEDULES */', read('tools/held-fire-cache-gap.c.in'))
    return source + '\n' + extra, evidence


def check_output(name, disabled, enabled):
    def records(lines, prefix):
        return [line for line in lines if line.startswith(prefix)]

    observations = records(disabled, 'OBS ')
    if not observations or observations != records(enabled, 'OBS '):
        raise AssertionError(name + ': gameplay observations changed with tracing')
    if records(disabled, 'B2_FIRE_'):
        raise AssertionError(name + ': trace switch off produced diagnostics')
    engine = records(enabled, 'B2_FIRE_ENGINE ')
    if name == 'head-101':
        if not any('why=cached-head-suspended ' in row and 'age=8/101 ' in row for row in engine):
            raise AssertionError('missing stale cached head at pre-server boundary')
    elif name == 'head-100':
        if any('why=pre-server-' in row for row in engine):
            raise AssertionError('100 ms boundary was classified as a reset')
    elif name.startswith('grip-'):
        expected = 'preview-clear-held' if name == 'grip-low' else 'preview-clear-without-hold'
        if not any('why=' + expected + ' ' in row for row in engine):
            raise AssertionError('missing obstruction outcome ' + expected)
        if name == 'grip-moderate' and not any('why=selector-grip ' in row for row in engine):
            raise AssertionError('moderate selector grip classification absent')
        if name == 'grip-low':
            game = records(enabled, 'B2_FIRE_GAME why=')
            for why in ('clip-obstructed-start', 'obstruction-held', 'clear-command-resumed', 'first-resumed-emission'):
                if not any('why=' + why + ' ' in row for row in game):
                    raise AssertionError('missing game observation ' + why)
    elif name == 'limit':
        for module in ('B2_FIRE_ENGINE', 'B2_FIRE_GAME'):
            lines = records(enabled, module + ' ')
            events = records(lines, module + ' why=')
            if len(lines) != 256 or len(events) != 255 or lines[-1] != module + ' trace_limit=256':
                raise AssertionError(module + ' trace cap or marker')
            reasons = [row.split('why=', 1)[1].split(' ', 1)[0] for row in events if 'why=fixture-' in row]
            if len(reasons) < 250 or any(a == b for a, b in zip(reasons, reasons[1:])):
                raise AssertionError(module + ' did not coalesce repeated transitions')


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--output', type=Path, required=True)
    out = cli.parse_args().output.resolve()
    if out.exists() or out.is_relative_to(ROOT) or ROOT.is_relative_to(out):
        raise ValueError('Choose a new output directory separate from the source tree')
    out.mkdir(parents=True)
    run = COMMON['run']

    def compile_case(work, baseline):
        source, evidence = make_case(baseline)
        (work / 'case.c').write_text(source, encoding='utf-8')
        run(['cl.exe', '/nologo', '/W3', '/O1', '/MT', '/I' + str(ROOT/INCLUDE), '/I' + str(ROOT/'source'),
             'case.c', '/Fetest.exe', '/Fotest.obj', '/link', '/INCREMENTAL:NO'], work, work/'compile.txt')
        return evidence

    control = out / 'rc3-pre-server'
    control.mkdir()
    baseline_inputs = compile_case(control, True)
    baseline_cases = []
    for name in ('head-101', *GAP_CASES[:6]):
        proc = subprocess.run([control/'test.exe', name, '1'], cwd=control, capture_output=True, timeout=30)
        (control/(name+'.txt')).write_bytes(proc.stdout + proc.stderr)
        if name == 'head-101':
            if proc.returncode or b'why=pre-server-head-expired ' not in proc.stdout:
                raise RuntimeError('rc.3 did not reproduce the original 101 ms release gate')
        elif proc.returncode != 86 or RECOVERY_FAILURE not in proc.stderr:
            raise RuntimeError('rc.3 must fail specifically on stock recovery: ' + name)
        baseline_cases.append({'case': name, 'exit': proc.returncode})
    evidence = compile_case(out, False)
    cases = []
    for name in (*SCENARIOS,*GAP_CASES):
        outputs = []
        for value in (0, 1):
            log = out / f'{name}-{value}.txt'
            run([out/'test.exe', name, str(value)], out, log, 30)
            outputs.append(log.read_text(encoding='utf-8').splitlines())
            cases.append({'case': name, 'diagnosticsEnabled': bool(value), 'exit': 0})
        check_output(name, *outputs)
    result = {'status': 'PASSED', 'cases': cases, 'inputs': evidence, 'gameplayEquivalence': True,
              'control': {'commit': RC3, 'selection': 'B2W_PreServerFrame', 'cases': baseline_cases,
                          'inputs': baseline_inputs},
              'scope': 'independently timed cached controller and fresh head, selector and real stock weapon',
              'gameOrHeadsetExecution': False}
    (out/'COMPLETE.json').write_text(json.dumps(result, indent=2)+'\n', encoding='utf-8')


if __name__ == '__main__':
    main()
