#!/usr/bin/env python3
"""
Builds zz_turkish.pk3: the Turkish subtitles of Jedi Academy.

  turkishstrings.py <base dir with the game's pk3s> <turkish dir> <output pk3>

<turkish dir>/strings/<file>.txt holds the translations of
strings/english/<file>.str, one per line: reference, a tab, the text
(UTF-8; # starts a note). <turkish dir>/fonts/ holds the patches that add
the Turkish letters to the game's fonts (turkishfont.py).

The pk3 holds nothing of the game: strings/turkish/<file>.str has only the
translated references, with LANG_TURKISH lines. The engine loads the
English files from the game's own pk3s first and the Turkish ones over
them (qcommon/stringed_ingame.cpp), so what is not translated stays
English. The game's files are read only to check that every translated
reference exists. The text is converted to ISO-8859-9 (Latin-5), whose six
Turkish letters the fonts get at 0xD0 0xDD 0xDE 0xF0 0xFD 0xFE.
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
            english[m.group(1).lower()] = z.read(n)      # later pk3s win, as in the game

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
    for name, tr in sorted(translations.items()):
        if name not in english:
            sys.exit('%s: no strings/english/%s.str in the game' % (name, name))
        # the references in the English file's order
        refs = [m.group(1).decode('latin1')
                for m in re.finditer(rb'(?m)^REFERENCE\s+(\S+)', english[name])]
        missing = set(tr) - set(refs)
        if missing:
            sys.exit('%s: references not in the game: %s' % (name, ', '.join(sorted(missing))))
        res = [b'VERSION             "1"', b'']
        used = set()
        for ref in refs:
            if ref in tr and ref not in used:
                res.append(b'REFERENCE           ' + ref.encode('latin1'))
                res.append(b'LANG_TURKISH        "' + tr[ref].encode('iso-8859-9') + b'"')
                res.append(b'')
                used.add(ref)
        res += [b'ENDMARKER', b'']
        done += len(used)
        out.writestr('strings/turkish/%s.str' % name, b'\r\n'.join(res))
    for f in sorted(os.listdir(os.path.join(trdir, 'fonts'))):
        if f.endswith('.trpatch'):
            out.write(os.path.join(trdir, 'fonts', f), 'fonts/' + f)

print('%d files, %d subtitles in Turkish -> %s' % (len(translations), done, outpk3))
