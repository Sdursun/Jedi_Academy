#!/usr/bin/env python3
"""
Builds zz_turkish.pk3: the Turkish subtitles of Jedi Academy.

  turkishstrings.py <base dir with the game's pk3s> <turkish dir> <output pk3>

<turkish dir>/strings/<file>.txt holds the translations of
strings/english/<file>.str, one per line: reference, a tab, the text
(UTF-8; # starts a note). <turkish dir>/fonts/ holds the font with the
Turkish letters (turkishfont.py).

The game loads only the chosen language's folder (se_language "turkish":
strings/turkish/), so every English file goes into it; a reference with a
translation gets a LANG_TURKISH line after its LANG_ENGLISH one, the others
stay English. The text is converted to ISO-8859-9 (Latin-5), whose six
Turkish letters the font has at 0xD0 0xDD 0xDE 0xF0 0xFD 0xFE.
"""

import os
import re
import sys
import zipfile

base, trdir, outpk3 = sys.argv[1:4]

english = {}
for pk in sorted(f for f in os.listdir(base) if f.lower().startswith('assets') and f.lower().endswith('.pk3')):
    z = zipfile.ZipFile(os.path.join(base, pk))
    for n in z.namelist():
        m = re.match(r'(?i)strings/english/([^/]+)\.str$', n)
        if m:
            english[m.group(1)] = z.read(n)      # later pk3s win, as in the game

translations = {}
sdir = os.path.join(trdir, 'strings')
for f in sorted(os.listdir(sdir)):
    if not f.endswith('.txt'):
        continue
    tr = {}
    for num, line in enumerate(open(os.path.join(sdir, f), encoding='utf-8'), 1):
        line = line.rstrip('\r\n')
        if not line.strip() or line.lstrip().startswith('#'):
            continue
        ref, _, text = line.partition('\t')
        if not text:
            sys.exit('%s:%d: no tab' % (f, num))
        text = text.replace('"', "'").replace('’', "'").replace('‘', "'")
        text = text.replace('“', "'").replace('”', "'").replace('–', '-').replace('—', '-')
        try:
            text.encode('iso-8859-9')
        except UnicodeEncodeError as e:
            sys.exit('%s:%d: not in ISO-8859-9: %r' % (f, num, text[e.start:e.end]))
        tr[ref.strip()] = text
    translations[f[:-4].lower()] = tr

done = 0
with zipfile.ZipFile(outpk3, 'w', zipfile.ZIP_DEFLATED) as out:
    for name, data in sorted(english.items()):
        tr = translations.get(name.lower(), {})
        # bytes, split at '\n' only: the files are Windows-1252, and str's
        # splitlines would also split at 0x85 (an ellipsis there), inside a
        # string (siege.str); the English stays byte for byte as it was
        res = []
        ref = None
        used = set()
        for line in data.split(b'\n'):
            res.append(line)
            m = re.match(rb'REFERENCE\s+(\S+)', line)
            if m:
                ref = m.group(1).decode('latin1')
            if re.match(rb'LANG_ENGLISH\s', line) and ref in tr:
                eol = b'\r' if line.endswith(b'\r') else b''
                res.append(b'LANG_TURKISH        "' + tr[ref].encode('iso-8859-9') + b'"' + eol)
                used.add(ref)
        missing = set(tr) - used
        if missing:
            sys.exit('%s: references not in the game: %s' % (name, ', '.join(sorted(missing))))
        done += len(used)
        out.writestr('strings/turkish/%s.str' % name, b'\n'.join(res))
    for f in os.listdir(os.path.join(trdir, 'fonts')):
        out.write(os.path.join(trdir, 'fonts', f), 'fonts/' + f)

print('%d files, %d subtitles in Turkish -> %s' % (len(english), done, outpk3))
