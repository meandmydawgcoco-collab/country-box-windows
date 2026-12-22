#!/usr/bin/env python3
# Country-Box Windows: the launcher's Chinese table (launcher/src/lang_zh.inc) against the texts it translates.
#   python3 launcher/tests/lang_test.py [<build>/country-box ...]
# Checks: every English entry is still in the launcher's sources or the settings' texts (a changed text would silently fall
# back to English), both sides have the same number of {}, no entry twice; with game binaries, that every text of their
# settings (--settings-dump) has a translation.
import json
import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
STR = r'"(?:[^"\\]|\\.)*"'
SAME = re.compile(r'[\d ×%.]+$|\d+ Hz$|AMD FSR 1$|5\.1$')   # numbers and names: the same in every language
OWN_NAME = {'English', 'Français', 'Deutsch', 'Italiano', 'Español', 'Español (Latinoamérica)', '日本語', 'Русский'}


def unquote(s):
    s = re.sub(r'\\u([0-9a-fA-F]{4})', lambda m: chr(int(m[1], 16)), s[1:-1])
    return s.replace('\\n', '\n').replace('\\"', '"').replace('\\\\', '\\')


def main():
    bad = []
    table = {}
    for line in (ROOT / 'launcher/src/lang_zh.inc').read_text(encoding='utf-8').splitlines():
        if not line.startswith('{'):
            continue
        m = re.fullmatch(rf'\{{({STR}), ({STR})\}},', line)
        if not m:
            bad.append(f'not an entry: {line}')
            continue
        en, zh = unquote(m[1]), unquote(m[2])
        if en in table:
            bad.append(f'twice: {en}')
        if en.count('{}') != zh.count('{}'):
            bad.append(f'{{}} differ: {en}')
        table[en] = zh
    # the sources' string literals, adjacent ones joined; line comments between them do not matter
    texts = []
    files = [p for p in (ROOT / 'launcher/src').glob('*.cpp') if p.name != 'lang.cpp'] + [ROOT / 'core/runtime/ui_text.c']
    for p in files:
        src = p.read_text(encoding='utf-8')
        run = []   # tokens in order, so a quote in a comment or a '"' does not start a string
        for t in re.finditer(rf"(?P<c>//[^\n]*|/\*.*?\*/)|(?P<h>'(?:[^'\\\n]|\\.)+')|(?P<s>{STR})|(?P<o>\S)", src, re.S):
            if t['s']:
                run.append(unquote(t['s']))
            elif not t['c'] and run:
                texts.append(''.join(run))
                run = []
    blob = '\0'.join(re.sub(r'%[-+.\d]*[a-z]', '{}', t) for t in texts)
    parts = {t.strip() for t in texts if t.strip()}

    def built(rest):   # put together in the program from several literals
        return not rest or any(rest.startswith(t) and built(rest[len(t):].strip()) for t in parts)

    for en in table:
        for piece in en.split('{}'):
            if len(piece.strip()) > 3 and piece.strip() not in blob and not built(piece.strip()):
                bad.append(f'no longer in the sources: {piece!r} of {en!r}')
    for exe in sys.argv[1:]:
        env = dict(os.environ, CB_SETTINGS_FILE=os.devnull, MP4_UI_LANG='en')
        d = json.loads(subprocess.run([exe, '--settings-dump'], capture_output=True, env=env).stdout.decode('utf-8'))
        want = set()
        for g in d['groups']:
            want.add(g['label'])
            for r in g['rows']:
                want |= {r['label'], r['description'], r.get('unavailable')}
                for o in r.get('options', []):
                    want |= {o['label'], o.get('unavailable')}
        for t in sorted(x for x in want if x):
            if t not in table and t not in OWN_NAME and not SAME.match(t):
                bad.append(f'{Path(exe).parent.name}: not translated: {t}')
    for b in bad:
        print('FAIL ', b)
    print(f'lang_test: {len(table)} texts, {len(bad)} problems')
    return bool(bad)


sys.exit(main())
