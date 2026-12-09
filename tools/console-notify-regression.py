# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 1997-2001 Id Software, Inc.
# Copyright (C) 2026 Togorian, to the extent of rights held in project additions.
"""Check targeted notify suppression through selected console and logging code.

Run from an x64 MSVC developer environment with an absent --output directory
outside the source tree. No game, headset, settings or player logs are opened.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import runpy
import subprocess

ROOT = Path(__file__).resolve().parents[1]
CONSOLE = 'source/current/rc-polish462/source/engine_001/console.c'
COMMON = 'source/current/view-startup360/source/engine_042/common.c'
# Frozen console functions from76a08b5, retaining id Software's notice above.
# The fixture renames their functions and console state for comparison only.
LEGACY = r'''
static void Con_CheckTop(void)
{
    int top = con.current - CON_TOTALLINES + 1;

    if (top < 0) {
        top = 0;
    }
    if (con.display < top) {
        con.display = top;
    }
}

static void Con_CarriageRet(void)
{
    consoleLine_t *line = &con.text[con.current & CON_TOTALLINES_MASK];

    // add color from last line
    line->color = con.color;

    // add timestamp
    con.x = 0;
    if (con_timestamps->integer)
        con.x = Com_FormatLocalTime(line->text, con.linewidth, con_timestampsformat->string);
    line->ts_len = con.x;

    // init text (must be after timestamp format which may overflow)
    memset(line->text + con.x, 0, CON_LINEWIDTH - con.x);

    // update time for transparent overlay
    if (!con.skipNotify)
        con.times[con.current & CON_TIMES_MASK] = cls.realtime;
}

static void Con_Linefeed(void)
{
    if (con.display == con.current)
        con.display++;
    con.current++;

    Con_CarriageRet();

    if (con_scroll->integer & 2) {
        con.display = con.current;
    } else {
        Con_CheckTop();
    }
}

void Con_Print(const char *txt)
{
    char *p;
    int l;

    if (!con.initialized)
        return;

    while (*txt) {
        if (con.newline) {
            if (con.newline == '\n') {
                Con_Linefeed();
            } else {
                Con_CarriageRet();
            }
            con.newline = 0;
        }

        // count word length
        for (p = (char *)txt; *p > 32; p++)
            ;
        l = p - txt;

        // word wrap
        if (l < con.linewidth && con.x + l > con.linewidth) {
            Con_Linefeed();
        }

        switch (*txt) {
        case '\r':
        case '\n':
            con.newline = *txt;
            break;
        default:    // display character and advance
            if (con.x == con.linewidth) {
                Con_Linefeed();
            }
            p = con.text[con.current & CON_TOTALLINES_MASK].text;
            p[con.x++] = *txt;
            break;
        }

        txt++;
    }
}
'''


def take(text, name):
    match = re.search(r'^(?:static )?(?:inline\s+)?(?:void|bool|int|size_t)\s+' + name + r'\([^;]*?\)\s*\{', text, re.M)
    assert match, name
    end, depth = match.end(), 1
    while depth:
        depth += (text[end] == '{') - (text[end] == '}')
        end += 1
    return text[match.start():end]


def fixture(variant):
    proof = []
    def read(path):
        raw = (ROOT/path).read_bytes()
        proof.append(dict(path=path, sha256=hashlib.sha256(raw).hexdigest()))
        return raw.decode('utf-8')
    console, common, template = read(CONSOLE), read(COMMON), read('tools/console-notify.c.in')
    start = console.index('#define CON_TIMES ')
    end = console.index('static console_t    con;')
    types = console[start:end]
    names = ('Con_SkipNotify', 'Con_Clear_f', 'Con_ClearNotify_f', 'Con_CheckTop', 'Con_CarriageRet',
             'Con_Linefeed', 'Con_SetColor', 'Con_QuietDiagnostic', 'Con_Print', 'Con_DrawNotify')
    selected = {name:take(console,name) for name in names}
    if variant == 'pre-classification':
        selected['Con_QuietDiagnostic'] = 'static bool Con_QuietDiagnostic(const char *txt){(void)txt;return false;}'
    if variant == 'pre-slot-reset':
        original = 'con.times[con.current & CON_TIMES_MASK] = skipNotify ? 0 : cls.realtime;'
        assert selected['Con_CarriageRet'].count(original) == 1
        selected['Con_CarriageRet'] = selected['Con_CarriageRet'].replace(original,
            'if (!skipNotify) con.times[con.current & CON_TIMES_MASK] = cls.realtime;')
    selected['Con_Print'] = selected['Con_Print'].replace('void Con_Print(', 'void production_Con_Print(', 1)
    legacy = re.sub(r'\bcon\b', 'legacy', LEGACY)
    for name in ('Con_CheckTop','Con_CarriageRet','Con_Linefeed','Con_Print'):
        legacy = re.sub(r'\b'+name+r'\b', 'legacy_'+name, legacy)
    logging = '\n\n'.join(take(common,n) for n in ('prefix_lines','format_prefix','b2_wall_log_allow',
        'logfile_write','console_write','Com_SetColor','Com_LPrintf'))
    for marker, code in {'CONSOLE_TYPES':types, 'CONSOLE': '\n\n'.join(selected.values()),
                         'LEGACY':legacy, 'LOGGING':logging}.items():
        slot='/* '+marker+' */'
        assert template.count(slot)==1
        template=template.replace(slot,code)
    return template, proof


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--output',type=Path,required=True)
    out=ap.parse_args().output.resolve()
    assert not out.exists() and not out.is_relative_to(ROOT) and not ROOT.is_relative_to(out)
    out.mkdir(parents=True)
    run=runpy.run_path(str(ROOT/'tools/rc7-regression.py'))['run']
    results=[]
    for variant in ('current','pre-classification','pre-slot-reset'):
        work=out/variant;work.mkdir()
        code,proof=fixture(variant)
        (work/'case.c').write_text(code,encoding='utf-8')
        (work/'EXTRACTIONS.json').write_text(json.dumps(proof,indent=2)+'\n',encoding='utf-8')
        run(['cl.exe','/nologo','/W3','/O1','/MT','/std:c11','/D_CRT_SECURE_NO_WARNINGS',
             'case.c','/Fetest.exe','/Fotest.obj','/link','/INCREMENTAL:NO'],work,work/'compile.txt')
        if variant=='current':
            run([work/'test.exe'],work,work/'run.txt',30)
            results.append(dict(case=variant,exit=0))
        else:
            p=subprocess.run([str(work/'test.exe')],cwd=work,capture_output=True,timeout=30)
            (work/'run.txt').write_bytes(p.stdout+p.stderr)
            expected={'pre-classification':b'notify_count==0','pre-slot-reset':b'quiet_slot==0'}[variant]
            assert p.returncode==86 and expected in p.stderr,(variant,p.returncode,p.stderr)
            results.append(dict(case=variant,exit=p.returncode,expectedFailure=True))
        print(variant,'PASS',flush=True)
    (out/'COMPLETE.json').write_text(json.dumps(dict(status='PASSED',cases=results,
        scope='Selected Con_Print/Con_DrawNotify and Com_LPrintf/logging functions; fixed clock, memory-backed file/system sinks and draw capture. Scrollback compared with frozen pre-change console implementation.',
        headsetVerification=False,gameExecution=False),indent=2)+'\n',encoding='utf-8')


if __name__=='__main__':
    main()
