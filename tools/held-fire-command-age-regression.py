# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Togorian, to the extent of rights held in project additions.
"""Run independent render, protocol-36 command and 100 ms stock weapon timelines."""
import argparse
import hashlib
import json
from pathlib import Path
import runpy
import subprocess

ROOT = Path(__file__).resolve().parents[1]
DIAG = runpy.run_path(str(ROOT / 'tools/held-fire-diagnostic-regression.py'))
GROUP = DIAG['GROUP']
INC = GROUP['ORIGINS']
OLD = 'tools/held-fire-command-age-rc4.c.in'
OLD_COMMIT = '4b7a3fa737603f081c56d3b3fdceeef08ead0060'
OLD_SHA = '2540848d4877f34fec5820c887621cd6333ddad0ec69fb005f153f561965f8c1'
CONSUMERS = ('b2w_fire_gap_wait', 'B2W_WeaponCommand', 'B2W_WeaponBegin')
CASES = ('command', 'tick', 'command-immediate', 'tick-immediate', 'partial-ssg', 'partial-chain',
         'two-aged', 'tick-limit-100', 'tick-limit-101', 'changed-wire', 'replayed-ordinal',
         'changed-actor', 'changed-binding', 'weapon-switch', 'release', 'profile-change', 'focus-loss',
         'changed-world', 'changed-hand', 'readback-crosses', 'model-change-at-game-read',
         'post-100', 'post-101', 'post-skipped', 'post-repeated', 'post-missing', 'post-stale-pose',
         'post-stale-input', 'post-actor', 'post-blocked', 'post-switch')
FAILURE = b'fresh held input fired on the first stock READY tick'
STAGES = {'command': 'command', 'readback-crosses': 'command', 'partial-ssg': 'command',
          'partial-chain': 'command', 'two-aged': 'bind', 'tick': 'retained-tick',
          'tick-limit-100': 'retained-tick'}
STAGES.update({name: 'command' for name in CASES if name.startswith('post-')})
REFUSALS = {
    'changed-wire': ('command-packet', 'enter-wire', '70/103', '35/70'),
    'replayed-ordinal': ('aged-hold-cancelled', 'enter-used-ordinal', '70/103', '35/70'),
    'tick-limit-101': ('aged-hold-cancelled', 'suspended-deadline', '101/134', '33/68'),
}


def fixture(baseline):
    source, inputs = DIAG['make_case']()
    function = DIAG['COMMON']['function']

    def read(path):
        data = (ROOT / path).read_bytes()
        inputs.append({'path': path, 'sha256': hashlib.sha256(data).hexdigest()})
        return data.decode().replace('\r\n', '\n')

    # Retain the shared production functions and fixture environment, then
    # initialise them before the first scheduled controller observation.
    before = source.index('static void start_weapon(')
    setup = source[source.index('    reset(weapon);', before):source.index('    // Configure the selector', before)]
    source = source[:before] + 'static void initialise(unsigned weapon) {\n' + setup + '}\n'
    engine = (ROOT / GROUP['ENGINE']).read_text(encoding='utf-8')
    source = DIAG['replace_once'](source, function(source, 'aged_hold'),
                                  'bool B2W_AgedHold(b2w_gap_t *, bool (*)(const b2w_gap_t *));')
    source = DIAG['replace_once'](source, '.aged_hold=aged_hold', '.aged_hold=B2W_AgedHold')
    source += function(engine, 'B2W_AgedHold') + '\n'
    if baseline:
        historical = read(OLD)
        if hashlib.sha256(historical.encode()).hexdigest() != OLD_SHA:
            raise ValueError('The rc.4 command/tick control changed')
        for name in CONSUMERS:
            original = function(historical, name)
            if name == 'B2W_WeaponBegin':
                # The rc.4 caller always applies the earlier game capture deadline.
                original = ('#define b2w_fire_hold_matches(e,p) b2w_fire_hold_matches(e,p,false)\n' +
                            original + '\n#undef b2w_fire_hold_matches')
            source = DIAG['replace_once'](source, function(source, name), original)

    client = read(INC + '/origin-002/src/client/input.c')
    server = read(INC + '/origin-044/src/server/user.c')
    net = read(INC + '/origin-006/src/common/net/net.c')
    msg = read(INC + '/origin-006/src/common/msg.c')
    key = read(INC + '/origin-002/include/refresh/b2_weapon_engine.h')
    template = read('tools/held-fire-command-age.c.in')
    read('tools/held-fire-command-age-regression.py')

    def functions(text, *names):
        return '\n'.join(function(text, name) for name in names)

    replacements = {
        'MSG_FUNCTIONS': functions(msg, 'MSG_WriteBits', 'MSG_FlushBits', 'MSG_WriteDeltaUsercmd_Enhanced',
                                   'MSG_ReadBits', 'MSG_ReadDeltaUsercmd_Enhanced'),
        'LOOP_FUNCTIONS': functions(net, 'NET_GetLoopPackets', 'NET_SendLoopPacket'),
        'SEND_FUNCTIONS': functions(client, 'ready_to_send', 'CL_SendBatchedCmd'),
        'RECV_FUNCTION': functions(server, 'SV_NewClientExecuteMove'),
        'KEY': GROUP['section'](key, 'static inline b2w_command_t', '#endif'),
    }
    for name, value in replacements.items():
        template = DIAG['replace_once'](template, '/* ' + name + ' */', value)
    return source + template, inputs


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, required=True)
    out = parser.parse_args().output.resolve()
    if out.exists() or out.is_relative_to(ROOT) or ROOT.is_relative_to(out):
        raise ValueError('Choose a new output directory outside the source tree')
    results = []
    for baseline in (True, False):
        variant = 'rc4-game' if baseline else 'current'
        work = out / variant
        work.mkdir(parents=True)
        source, inputs = fixture(baseline)
        (work/'case.c').write_text(source, encoding='utf-8')
        (work/'inputs.json').write_text(json.dumps(inputs, indent=2)+'\n', encoding='utf-8')
        DIAG['COMMON']['run'](['cl.exe', '/nologo', '/W3', '/O1', '/MT', '/I'+str(ROOT/DIAG['INCLUDE']),
                              '/I'+str(ROOT/'source'), 'case.c', '/Fetest.exe', '/Fotest.obj', '/link',
                              '/INCREMENTAL:NO'], work, work/'compile.txt')
        for name in CASES[:4] if baseline else CASES:
            observations = []
            for tracing in (0, 1):
                proc = subprocess.run([work/'test.exe', name, str(tracing)], cwd=work,
                                      capture_output=True, timeout=30)
                (work/f'{name}-{tracing}.txt').write_bytes(proc.stdout + proc.stderr)
                expected_failure = baseline and name in ('command', 'tick')
                if expected_failure:
                    if proc.returncode != 86 or FAILURE not in proc.stderr:
                        raise AssertionError(f'{variant}/{name}: expected the rc.4 held-fire recovery failure')
                elif proc.returncode:
                    raise AssertionError(f'{variant}/{name}: exit {proc.returncode}')
                lines = proc.stdout.splitlines()
                if not tracing and any(line.startswith(b'B2_FIRE_') for line in lines):
                    raise AssertionError('Unexpected diagnostics while disabled')
                if tracing and expected_failure and not any(b'why='+name.encode()+b'-packet ' in line for line in lines):
                    raise AssertionError('Missing the original rc.4 game cancellation')
                if tracing and not baseline:
                    stale_prior = any(b'why=current-successor-old-consumed-capture ' in line for line in lines)
                    if stale_prior != (name == 'post-101'):
                        raise AssertionError(f'{name}: unexpected continuation of a clear successor past the prior capture deadline')
                    resumed = any(b'why=aged-hold-resumed ' in line for line in lines)
                    if resumed != (name in STAGES):
                        raise AssertionError(f'{name}: unexpected game continuation trace')
                    if name in STAGES:
                        marker = b'why=aged-hold-suspended stage='+STAGES[name].encode()+b' '
                        if not any(marker in line for line in lines):
                            raise AssertionError(f'{name}: missing the first timing-only refusal and its stage')
                    if name in REFUSALS:
                        reason, stage, original_age, latest_age = REFUSALS[name]
                        required = {f'why={reason}', f'stage={stage}', 'cmd_known=1', 'seq=11',
                                    'ordinal=0', 'cmd=10', f'original_age={original_age}', f'latest_age={latest_age}'}
                        if not any(required.issubset(line.decode().split()) for line in lines):
                            raise AssertionError(f'{name}: missing the rejected wire identity, age or stage')
                observations.append([line for line in lines if not line.startswith(b'B2_FIRE_')])
                results.append({'variant': variant, 'case': name, 'tracing': bool(tracing),
                                'exit': proc.returncode, 'expectedFailure': expected_failure})
            if not observations[0] or observations[0] != observations[1]:
                raise AssertionError(f'{variant}/{name}: tracing changed observed gameplay')
    (out/'COMPLETE.json').write_text(json.dumps({'status': 'PASSED', 'cases': results, 'controlCommit': OLD_COMMIT,
        'selectedControl': list(CONSUMERS), 'gameplayEquivalence': True,
        'scope': 'CPU loopback batches, controlled head/input timestamps, stock weapon callbacks, 100 ms ticks',
        'gameOrHeadsetExecution': False}, indent=2)+'\n', encoding='utf-8')


if __name__ == '__main__':
    main()
