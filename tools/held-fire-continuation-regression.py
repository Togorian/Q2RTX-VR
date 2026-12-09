# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Togorian, to the extent of rights held in project additions.
"""Exercise controller fire through command transport, game collision and stock callbacks.

Run from the x64 MSVC developer shell with --output <absent directory>.
The generated CPU fixture uses controlled map traces and no installed game data.
"""
import argparse
import hashlib
import json
from pathlib import Path
import runpy
import subprocess


ROOT = Path(__file__).resolve().parents[1]
ORIGINS = 'source/baseline/b2-consolidated215/inputs'
FIRE = ORIGINS + '/origin-044/include/refresh/b2_weapon_fire.inc'
TRANSPORT = ORIGINS + '/origin-042/include/refresh/b2_weapon_transport.inc'
WEAPON = ORIGINS + '/origin-005/src/game/p_weapon.c'
MATH = 'source/baseline/b2-vr-resolution273/source/engine_038/reference_b_b2_math.c'
GAME = 'source/baseline/b2-bloom-comfort312/source/b2_weapon_game264.inc'
CLIENT = 'source/current/controller-labels412/source/game_043/p_client.c'
ENGINE = 'source/current/palace-fresh514/source/engine_037/reference_b_b2_polish93-r2.c'
BEFORE = 'tools/held-fire-command-before.c.in'
BEFORE_SHA256 = 'd5f7af8e3cf8bcdf312478e9f7109d22371c0977a793481e14380786f4e0655a'
PUBLICATION_BEFORE = 'tools/held-fire-publication-before.c.in'
PUBLICATION_BEFORE_SHA256 = '10180f6442f18678011a9dbcf8be3400f74b40bdac4471a7032a58ed7d8ddb33'
SCHEDULES = ('tick-before-command', 'queued-clear', 'unconsumed-flicker', 'queued-flicker',
             'queued-batch', 'malformed-queued', 'duplicate-queued', 'expired-queued', 'foreign-queued',
             'tick-deadline', 'queued-deadline', 'same-pose-after-emission')
RESUME_ASSERTION = b'held super shotgun resumed after independent publication and server updates'
RC1_FAILURES = {name: RESUME_ASSERTION for name in
                ('tick-before-command', 'queued-clear', 'queued-flicker', 'queued-batch')}
RC1_FAILURES['same-pose-after-emission'] = b'new command sharing a pose kept its held firing owner'


def section(source, start, end):
    first = source.index(start)
    return source[first:source.index(end, first + len(start))]


def fixture(variant):
    evidence = []
    def read(path):
        raw = (ROOT / path).read_bytes()
        evidence.append({'path': path, 'sha256': hashlib.sha256(raw).hexdigest()})
        return raw.decode('utf-8').replace('\r\n', '\n')

    transport = read(TRANSPORT)
    fire = read(FIRE)
    weapon = read(WEAPON)
    game = read(GAME)
    math = read(MATH)
    client = read(CLIENT)
    engine = read(ENGINE)
    template = read('tools/held-fire-continuation.c.in')
    function = runpy.run_path(str(ROOT / 'tools/rc7-regression.py'))['function']
    if variant == 'pre-fix-command':
        old = read(BEFORE)
        assert evidence[-1]['sha256'] == BEFORE_SHA256
        fire = fire.replace(section(fire, 'void B2W_WeaponCommand(', 'bool B2W_WeaponBegin('),
                            old[old.index('void B2W_WeaponCommand('):] + '\n')
    code = {
        'TRANSPORT': section(transport, 'enum { B2W_COMMANDS=', '// Engine presentation state'),
        'PRESENTATION': section(transport, 'bool B2WP_TryPreview(', 'void B2WP_BeginView('),
        'POSE': section(math, 'static bool finite_values(', '// Rebase one proposed'),
        'GAME_TRACE': section(game, 'static cvar_t *b2_game_fire_trace;', 'static uint64_t b2w_selection_seen;'),
        'GAME_CHECKS': section(game, 'static bool b2w_game_packet(', 'static bool b2w_select('),
        'GAME_FIRE': section(fire, 'static struct {', 'void B2W_WeaponBasis(') +
                     section(fire, 'void B2W_WeaponChanged(', '#pragma pop_macro'),
        'ENGINE_OWNER': '\n\n'.join(function(engine, name) for name in
                                  ('B2WE_Owner', 'B2WE_Record', 'B2W_Presentation')),
        'CLIENT_EDGE': section(client, 'client->oldbuttons = client->buttons;', '// save light level'),
        'THINK_EDGE': section(client, 'if (!client->weapon_thunk) {', '\n    }\n'),
        'SERVER_TICK': section(client, 'if (!client->weapon_thunk && !client->resp.spectator)',
                               'client->weapon_thunk = false;') + 'client->weapon_thunk = false;',
        'HOLD_STATE': section(engine, 'static struct {\n    uint64_t id, last_blocked;', 'static int b2w_last_refusal;'),
        'ENGINE_HOLD': section(engine, 'static void b2w_track_fire_hold(', 'static bool b2w_publish_controller('),
        'CLEAR_HOLD': section(engine, 'static bool b2w_clear_fire_hold(', 'static bool b2w_move_only_ready('),
        'ENGINE_BUTTONS': section(engine, 'if (b2_client.firing && (!(b2_tracked_weapon &&', '\n            }'),
        'OBSTRUCTED_PUBLICATION': section(engine, 'if (blocked) b2w_track_fire_hold(&packet,&presentation,&checked,true,now);',
                                          'B2W_CancelSelector(&b2w_selector);'),
        'CLEAR_PUBLICATION': section(engine, 'if (calibrated) b2w_track_fire_hold(',
                                     'if (b2w_blocked_preview.active)'),
    }
    if variant == 'rc1-publication':
        old = read(PUBLICATION_BEFORE)
        assert evidence[-1]['sha256'] == PUBLICATION_BEFORE_SHA256
        for name in ('B2W_Publish', 'B2W_Enter', 'b2w_consumed_at'):
            code['TRANSPORT'] = code['TRANSPORT'].replace(function(transport, name), function(old, name))
        for name in ('b2w_fire_blocked', 'B2W_WeaponCommand'):
            code['GAME_FIRE'] = code['GAME_FIRE'].replace(function(fire, name), function(old, name))
        code['GAME_FIRE'] = code['GAME_FIRE'].replace('b2w_fire_blocked(ent)) { b2w_fire.in_think=false;',
            'b2w_fire_blocked(ent,false)) { b2w_fire.in_think=false;')
        code['OBSTRUCTED_PUBLICATION'] = old.split('/* obstructed publication */\n', 1)[1]
    names = ('Weapon_Generic', 'Chaingun_Fire', 'Weapon_Chaingun',
             'weapon_supershotgun_fire', 'Weapon_SuperShotgun')
    code['STOCK_WEAPONS'] = '\n\n'.join(function(weapon, name) for name in names)
    for key, value in code.items():
        marker = f'/* {key} */'
        if template.count(marker) != 1:
            raise ValueError(marker)
        template = template.replace(marker, value)
    return template, evidence


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, required=True)
    out = parser.parse_args().output.resolve()
    if out.exists() or out.is_relative_to(ROOT) or ROOT.is_relative_to(out):
        raise ValueError('Choose a new output directory outside the source tree')
    out.mkdir(parents=True)
    run = runpy.run_path(str(ROOT / 'tools/rc7-regression.py'))['run']
    inc = ROOT / ORIGINS / 'origin-084/include/refresh'
    cases = []
    failed = []
    for name in ['current', 'rc1-publication', 'pre-fix-command']:
        work = out / name
        work.mkdir()
        source, evidence = fixture(name)
        (work / 'case.c').write_text(source, encoding='utf-8')
        (work / 'inputs.json').write_text(json.dumps(evidence, indent=2) + '\n')
        run(['cl.exe', '/nologo', '/W3', '/O1', '/MT', '/I' + str(inc), '/I' + str(ROOT/'source'),
             'case.c', '/Fetest.exe', '/Fotest.obj', '/link', '/INCREMENTAL:NO'],
            work, work / 'compile.txt')
        if name != 'pre-fix-command':
            run([work / 'test.exe'], work, work / 'run.txt', 30)
            cases.append({'case': name, 'exit': 0})
            for schedule in SCHEDULES:
                result = subprocess.run([work / 'test.exe', schedule], cwd=work, capture_output=True, timeout=30)
                (work / (schedule + '.txt')).write_bytes(result.stdout + result.stderr)
                expected_failure = name == 'rc1-publication' and schedule in RC1_FAILURES
                case = f'{name}/{schedule}'
                cases.append({'case': case, 'exit': result.returncode, 'expectedFailure': expected_failure})
                if expected_failure:
                    if result.returncode != 86 or RC1_FAILURES[schedule] not in result.stderr:
                        failed.append(case)
                elif result.returncode:
                    failed.append(case)
        else:
            result = subprocess.run([work / 'test.exe'], cwd=work, capture_output=True, timeout=30)
            (work / 'run.txt').write_bytes(result.stdout + result.stderr)
            if result.returncode != 86 or b'held fire resumed on its stock tick' not in result.stderr:
                raise RuntimeError('Pre-fix command must fail specifically at held-fire recovery')
            cases.append({'case': name, 'exit': result.returncode, 'expectedFailure': True})
    (out / 'COMPLETE.json').write_text(json.dumps({'status': 'FAILED' if failed else 'PASSED', 'cases': cases,
        'scope': 'CPU command transport, game muzzle/recovery and stock weapons with controlled traces',
        'gameOrHeadsetExecution': False}, indent=2) + '\n')
    if failed:
        raise RuntimeError('Held-fire schedules failed: ' + ', '.join(failed))


if __name__ == '__main__':
    main()
