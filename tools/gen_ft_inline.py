#!/usr/bin/env python3
"""ft_inline.tsv: the function table's INLINE flags, read by the app at run time (never committed: the table is Mastercam's).

Mastercam's get_event pump (mastercam.dll RunPump 0x180236b30 -> FUN_180236950) decides what a command does while a
function waits in get_event by the command's function-table entry: byte +0x37 (is_FT_item_inline 0x18016cdd0), set from
the .ft file's INLINE keyword (formats/ui_fuzz.md "get_event commands"). The app (viewer/core_ui/cui_ftgate.c) reads
<config dir>/ui/ft_inline.tsv; without it the running function is left as before (logged once).

Source: the .ft files of the user's own installation (mastercam.ft first, then the others in name order, as
tools/ft_index.py reads them). Rows: entry TAB flags (INLINE, INTERRUPT_INLINE, NOTASK, HIDDEN, comma separated, "-" for
none) TAB ft file TAB FCAT TAB FNAME (the galleries' items are found by these). Every FUNCTION of the tables is listed, so a command missing from the table is one no .ft file names.
Usage: gen_ft_inline.py FILESDIR OUT.tsv"""
import os, re, sys

KEYS = ('INLINE', 'INTERRUPT_INLINE', 'NOTASK', 'HIDDEN')


def parse(path):
    rows, cur, app = [], None, ''
    for raw in open(path, encoding='latin-1'):
        line = raw.split('#', 1)[0].strip()
        if not line:
            continue
        tok = line.split(None, 1)
        key, val = tok[0].upper(), (tok[1].strip() if len(tok) > 1 else '')
        if key == 'APPLICATION':
            app = val.strip('"')
        elif key == 'FUNCTION':
            _, _, name = val.partition(' ')
            cur = {'entry': name.strip().strip('"'), 'flags': [], 'fcat': '', 'fname': ''}
        elif key == 'END_FUNCTION' and cur is not None:
            cur['app'] = app; rows.append(cur); cur = None
        elif cur is not None and key in KEYS and key not in cur['flags']:
            cur['flags'].append(key)
        elif cur is not None and key in ('FCAT', 'FNAME'):
            cur[key.lower()] = val.strip('"').replace('\t', ' ')
    return rows


def main():
    if len(sys.argv) != 3:
        print(__doc__); sys.exit(1)
    d, out = sys.argv[1], sys.argv[2]
    fts = {}
    for root, _, names in os.walk(d):
        for f in names:
            if re.search(r'\.ft\d*$', f, re.I):
                fts.setdefault(f.lower(), os.path.join(root, f))
    if 'mastercam.ft' not in fts:
        sys.exit('gen_ft_inline.py: no mastercam.ft in ' + d)
    order = ['mastercam.ft'] + sorted(k for k in fts if k != 'mastercam.ft')
    seen, n = set(), 0
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    with open(out, 'w') as o:
        o.write('# entry\tflags\tft file\tFCAT\tFNAME (tools/gen_ft_inline.py)\n')
        for k in order:
            for r in parse(fts[k]):
                if not r['entry'] or r['entry'] in seen:
                    continue
                seen.add(r['entry'])
                o.write("%s\t%s\t%s\t%s\t%s\n" % (r["entry"], ",".join(sorted(r["flags"])) or "-", k, r["fcat"], r["fname"]))
                n += 1
    print('%d functions from %d .ft files -> %s' % (n, len(order), out))


if __name__ == '__main__':
    main()
