"""Grade a SQLSEL_CASCADE transcript: each CASOR-Snn block (SQLSEL) against its CASOR-Onn block
(the engine's SQLITE SELECT over the sealed carrier), rows as multisets.

    python3 tools/cascade_erp/aif169/cmp.py <transcript>

Importable since 2026-12-16 (AIF-207): the benchmark recipe book's Cascade adapter calls grade()
on the same transcript; the command-line output is unchanged.
"""
import re
import sys

N_PAIRS = 18


def block(t, tag):
    try:
        a = t.index(tag + '-BEGIN')
        b = t.index(tag + '-END', a)
    except ValueError:
        return None
    return t[a + 1:b]


def canon(l):
    return '\x1f'.join(c.strip() for c in l.split('|'))


def sqlsel(lines):
    for i, l in enumerate(lines):
        m = re.match(r'(\d+) row\(s\) selected\.', l)
        if m:
            n = int(m.group(1))
            return [canon(x) for x in lines[i - n:i]], None
    return None, ' / '.join(x for x in lines if not x.startswith('SQLSEL: multi') and 'access path' not in x)[:300]


def sqlite(lines):
    for i, l in enumerate(lines):
        if re.fullmatch(r'[-+| \t]*-[-+| \t]*', l):
            return [canon(x) for x in lines[i + 1:] if x.strip()], None
    return None, ' / '.join(lines)[:300]


def grade(t, n_pairs=N_PAIRS):
    """t: transcript lines. Yields (qid, verdict, rows, detail lines); verdict PASS, MISMATCH or ERROR."""
    for n in range(1, n_pairs + 1):
        s, se = sqlsel(block(t, f'CASOR-S{n:02d}') or [])
        o, oe = sqlite(block(t, f'CASOR-O{n:02d}') or [])
        qid = f'Q{n:02d}'
        if s is None or o is None:
            yield qid, 'ERROR', 0, [f'sqlsel={se} sqlite={oe}']
            continue
        if sorted(s) == sorted(o):
            yield qid, 'PASS', len(s), []
            continue
        detail = [f'sqlsel={len(s)} sqlite={len(o)}']
        detail += ['   S: ' + x.replace('\x1f', ' | ') for x in sorted(set(s) - set(o))[:4]]
        detail += ['   O: ' + x.replace('\x1f', ' | ') for x in sorted(set(o) - set(s))[:4]]
        yield qid, 'MISMATCH', len(s), detail


def main(argv):
    t = open(argv[1], encoding='utf-8', errors='replace').read().splitlines()
    for qid, verdict, rows, detail in grade(t):
        if verdict == 'ERROR':
            print(f'{qid} ERROR {detail[0]}')
        elif verdict == 'PASS':
            print(f'{qid} PASS {rows} rows')
        else:
            print(f'{qid} MISMATCH {detail[0]}')
            for d in detail[1:]:
                print(d)


if __name__ == '__main__':
    main(sys.argv)
