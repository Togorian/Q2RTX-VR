# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Togorian, to the extent of rights held in project additions.
"""Exercise keyboard console commands during a controller-only interruption.

Run in an x64 MSVC developer shell, with --output an absent directory outside
source. Selected production admission, interruption and hold-validation code
is extracted. Command dispatch, XR and server state are controlled seams.
The pre-fix variant restores the original !ui_interrupted admission predicate.
No game, runtime, player settings or save files are opened.
"""
from pathlib import Path
import argparse
import hashlib
import json
import re
import runpy


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', required=True, type=Path)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    out = args.output.resolve()
    if out.exists() or out.is_relative_to(root) or root.is_relative_to(out):
        raise ValueError('Use a new, disjoint output directory')
    helpers = runpy.run_path(str(root / 'tools/rc7-regression.py'))
    function, run = helpers['function'], helpers['run']
    relative = 'source/current/palace-fresh514/source/engine_037/reference_b_b2_polish93-r2.c'
    source = (root / relative).read_text(encoding='utf-8')
    names = ('b2_ui_validate_hold', 'b2_ui_console_interruption_allowed',
             'b2_ui_give_all_available', 'B2_UIBeginGiveAll', 'B2_UIEndGiveAll',
             'b2_interrupt_kind582', 'b2_controller_interrupt',
             'b2_ui_gamemap', 'B2_UIConsole')
    selected = {name: function(source, name) for name in names}
    owner = re.search(r'static struct \{\s*bool active, interrupted, controller_only;.*?\} b2_ui_give_owner;', source, re.S)
    assert owner, 'Missing give-all owner record'
    proof = [dict(source=relative, selection=name,
                  sha256=hashlib.sha256(text.encode()).hexdigest())
             for name, text in selected.items()]
    proof.append(dict(source=relative, selection='give-all owner record',
                      sha256=hashlib.sha256(owner.group().encode()).hexdigest()))
    template = (root / 'tools/console-controller-hold.c.in').read_text(encoding='utf-8')
    assert template.count('/* SELECTED_PRODUCTION */') == 1
    out.mkdir(parents=True)
    results = []
    for label, before in [('current', False), ('pre-fix', True)]:
        spans = dict(selected)
        if before:
            spans['b2_ui_console_interruption_allowed'] = (
                'static bool b2_ui_console_interruption_allowed(bool fresh_head)\n'
                '{ (void)fresh_head; return !b2_client.ui_interrupted; }\n')
        production = owner.group() + '\n' + '\n\n'.join(spans.values())
        work = out / label
        work.mkdir()
        code = ('#define PRE_FIX 1\n' if before else '#define PRE_FIX 0\n') + template.replace('/* SELECTED_PRODUCTION */', production)
        (work / 'case.c').write_text(code, encoding='utf-8')
        run(['cl.exe', '/nologo', '/W3', '/O1', '/MT', '/std:c11',
             '/D_CRT_SECURE_NO_WARNINGS', 'case.c', '/Fecase.exe', '/Focase.obj',
             '/link', '/INCREMENTAL:NO'], work, work / 'compile.txt')
        run([work / 'case.exe'], work, work / 'run.txt')
        results.append(dict(variant=label, compile=label+'/compile.txt', test=label+'/run.txt'))
    (out / 'EXTRACTIONS.json').write_text(json.dumps(proof, indent=2)+'\n', encoding='utf-8')
    (out / 'COMPLETE.json').write_text(json.dumps(dict(
        status='CONSOLE_CONTROLLER_HOLD_REGRESSION_PASSED', results=results,
        scope='Selected console dispatch, gamemap grammar/admission, give-all queue/begin/end, frozen-state validator and interruption causes; external server/XR/command effects are seams. Pre-fix predicate refuses both commands. No native runtime or real map/save execution claim.',
        gameOrHeadsetExecution=False), indent=2)+'\n', encoding='utf-8')


if __name__ == '__main__':
    main()
