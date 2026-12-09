# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Togorian, to the extent of rights held in project additions.
"""Check VR relocation event lifetime with selected landing/effect functions.

Run in an x64 MSVC developer environment with --output ABSENT_DIRECTORY outside
source. No game, headset, renderer or live network is started.
"""
from pathlib import Path
import argparse
import hashlib
import json
import re
import runpy
import subprocess

ROOT = Path(__file__).resolve().parents[1]
TELEPORT = 'source/baseline/b2-bloom-comfort312/source/b2_teleport_game264.inc'
VIEW = 'source/baseline/b2-consolidated215/inputs/origin-005/src/game/p_view.c'
EVENTS = 'source/baseline/b2-teleport-controls301/source/engine_007/entities.c'
SERVER = 'source/current/palace-fresh514/source/engine_078/main.c'
HEADERS = 'source/baseline/b2-consolidated215/inputs/origin-002/include/refresh'
COMMON = 'source/baseline/b2-consolidated215/inputs/origin-046/upstream/inc'


def fixture(before=False):
    proof = []

    def read(path):
        raw = (ROOT / path).read_bytes()
        proof.append(dict(path=path, sha256=hashlib.sha256(raw).hexdigest()))
        return raw.decode('utf-8')

    def take(text, name):
        match = re.search(r'^(?:static )?(?:inline\s+)?(?:bool|void|int)\s+' + name + r'\([^;]*?\)\s*\{', text, re.M)
        assert match, name
        end, depth = match.end(), 1
        while depth:
            depth += (text[end] == '{') - (text[end] == '}')
            end += 1
        return text[match.start():end]

    teleport, view, events, server = (read(p) for p in (TELEPORT, VIEW, EVENTS, SERVER))
    template = read('tools/teleport-effects.c.in')
    move = take(teleport, 'B2W_TeleportMove')
    correction = '        VectorClear(ent->client->oldvelocity);'
    assert move.count(correction) == 1
    if before:
        move = move.replace(correction, '        /* Before correction: stale landing history retained. */')
    for marker, code in {
        'TELEPORT_USE': take(teleport, 'b2tp_use_allowed'),
        'TELEPORT_OWNER': take(teleport, 'b2tp_game_owner'),
        'TELEPORT_MOVE': move,
        'FALLING': take(view, 'P_FallingDamage'),
        'CLIENT_EVENT': take(view, 'G_SetClientEvent'),
        'PREP_WORLD': take(server, 'SV_PrepWorldFrame'),
        'UPDATE_OLD': take(events, 'entity_update_old'),
        'PARSE_EVENT': take(events, 'parse_entity_event'),
    }.items():
        slot = '/* ' + marker + ' */'
        assert template.count(slot) == 1
        template = template.replace(slot, code)
    # Confirm ordering in the actual calling code. The fixture copies the pmove
    # position/velocity as that caller does, but does not claim all ClientThink.
    client = read('source/current/controller-labels412/source/game_043/p_client.c')
    think = take(client, 'ClientThink')
    assert think.index('B2W_TeleportMove(ent, &pm)') < think.index('ent->velocity[i] = SHORT2COORD(pm.s.velocity[i])')
    endframe = take(view, 'ClientEndServerFrame')
    assert endframe.index('P_FallingDamage(ent)') < endframe.index('G_SetClientEvent(ent)') < endframe.index('VectorCopy(ent->velocity, ent->client->oldvelocity)')
    for name in ('b2_teleport_bridge.h', 'b2_teleport.h', 'b2_weapon_bridge.h', 'b2_weapon.h', 'b2_weapon_model.h', 'b2_controller.h'):
        read(HEADERS + '/' + name)
    read(COMMON + '/shared/shared.h')
    read(COMMON + '/shared/platform.h')
    read('source/current/input-comfort556/source/b2_input_pose556.h')
    return template, proof


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--output', type=Path, required=True)
    args = ap.parse_args()
    out = args.output.resolve()
    assert not out.exists() and not out.is_relative_to(ROOT) and not ROOT.is_relative_to(out)
    out.mkdir(parents=True)
    run = runpy.run_path(str(ROOT / 'tools/rc7-regression.py'))['run']
    results = []
    for name, before in (('current', False), ('pre-fix', True)):
        work = out / name
        work.mkdir()
        code, proof = fixture(before)
        (work / 'case.c').write_text(code, encoding='utf-8')
        (work / 'EXTRACTIONS.json').write_text(json.dumps(proof, indent=2) + '\n', encoding='utf-8')
        run(['cl.exe', '/nologo', '/W3', '/O1', '/MT', '/std:c11', '/D_CRT_SECURE_NO_WARNINGS',
             '/I' + str(ROOT / COMMON), '/I' + str(ROOT / HEADERS), '/I' + str(ROOT / 'source'), 'case.c', '/Fetest.exe',
             '/Fotest.obj', '/link', '/INCREMENTAL:NO'], work, work / 'compile.txt')
        if not before:
            run([work / 'test.exe'], work, work / 'run.txt', 30)
            results.append(dict(case=name, exit=0))
        else:
            p = subprocess.run([str(work / 'test.exe')], cwd=work, capture_output=True, timeout=30)
            (work / 'run.txt').write_bytes(p.stdout + p.stderr)
            assert p.returncode == 86 and b'player->s.event==EV_PLAYER_TELEPORT' in p.stderr, (p.returncode, p.stderr)
            results.append(dict(case=name, exit=p.returncode, expectedFailure=True))
        print(name, 'PASS', flush=True)
    (out / 'COMPLETE.json').write_text(json.dumps(dict(status='PASSED', cases=results,
        scope='Selected VR teleport writer and landing implementation, falling/event functions, server event expiry and client duplicate suppression/effect consumer. Dry-floor, host ownership and event wire copy are controlled seams.',
        headsetVerification=False, liveNetworkVerification=False), indent=2) + '\n', encoding='utf-8')


if __name__ == '__main__':
    main()
