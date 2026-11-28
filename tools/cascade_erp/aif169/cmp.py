import sys,re
t=open(sys.argv[1],encoding='utf-8',errors='replace').read().splitlines()
def block(tag):
    try: a=t.index(tag+'-BEGIN'); b=t.index(tag+'-END',a)
    except ValueError: return None
    return t[a+1:b]
def canon(l): return '\x1f'.join(c.strip() for c in l.split('|'))
def sqlsel(lines):
    for i,l in enumerate(lines):
        m=re.match(r'(\d+) row\(s\) selected\.',l)
        if m: n=int(m.group(1)); return [canon(x) for x in lines[i-n:i]],None
    return None,' / '.join(x for x in lines if not x.startswith('SQLSEL: multi') and 'access path' not in x)[:300]
def sqlite(lines):
    for i,l in enumerate(lines):
        if re.fullmatch(r'[-+| \t]*-[-+| \t]*',l): return [canon(x) for x in lines[i+1:] if x.strip()],None
    return None,' / '.join(lines)[:300]
for n in range(1,17):
    s,se=sqlsel(block(f'CASOR-S{n:02d}') or []); o,oe=sqlite(block(f'CASOR-O{n:02d}') or [])
    if s is None or o is None: print(f'Q{n:02d} ERROR sqlsel={se} sqlite={oe}'); continue
    if sorted(s)==sorted(o): print(f'Q{n:02d} PASS {len(s)} rows'); continue
    print(f'Q{n:02d} MISMATCH sqlsel={len(s)} sqlite={len(o)}')
    for x in sorted(set(s)-set(o))[:4]: print('   S:',x.replace('\x1f',' | '))
    for x in sorted(set(o)-set(s))[:4]: print('   O:',x.replace('\x1f',' | '))
