import subprocess,time,re,sys,shutil,os
EXE='/tmp/x64/build/wb/src/dottalkpp'; RT='/tmp/x64/dottalkpp/data'
def run(lines,n=3):
    p='/tmp/rbh/q.dts'; open(p,'w').write('\n'.join(['SET TALK OFF']+lines+['USE'])+'\n')
    best=None
    for i in range(n):
        t=time.time(); o=subprocess.run([EXE,'--script',p],cwd=RT,capture_output=True,text=True,timeout=900).stdout; d=time.time()-t
        best=d if best is None else min(best,d)
    return best,o
def ans(o):
    L=[x.strip(' .') for x in o.splitlines() if x.strip(' .')]
    keep=[x for x in L if re.search(r'\d',x) and not x.startswith(('SHUTDOWN','Closed','Area','IMPORT','Mapsize','SET ORDER'))]
    return ' / '.join(keep[-2:])[:90]
NOIX=['SET PATH INDEXES /tmp/rb/noix','SET PATH LMDB /tmp/rb/noix','SET COLUMNAR OFF','USE /tmp/rb/R1M']
IX=['SET PATH INDEXES /tmp/rb/ix','SET PATH LMDB /tmp/rb/ix','SET COLUMNAR OFF','USE /tmp/rb/R1M','SET ORDER TO 0']
IXA=IX[:-1]+['SET ORDER TO TAG A']
t0,_=run(NOIX); print('start-up + open, no tags: %.3f s'%t0)
t1,_=run(IX); print('start-up + open, tags attached: %.3f s'%t1)
Q=[('narrow, in table order (100 rows)',"A >= 500000 .AND. A < 500100","A >= 500000 AND A < 500100"),
   ('narrow, scattered (100 rows)',"C = 9","C = 9"),
   ('narrow, text (1000 rows)',"G = 'G0042'","G = 'G0042'"),
   ('broad (about half)',"C > 50","C > 50"),
   ('date month, ISO text',"D >= '1992-02-01' .AND. D < '1992-03-01'","D >= DATE '1992-02-01' AND D < DATE '1992-03-01'")]
for name,fx,sx in Q:
    print('==',name,'  FOR',fx)
    for lab,pre in (('no tags',NOIX),('tags, natural',IX),('tags, ORDER A',IXA)):
        for verb in ('COUNT FOR','SUM C FOR','AVG C FOR','MAX C FOR','LOCATE FOR'):
            t,o=run(pre+[verb.replace('FOR','FOR '+fx) if verb!='LOCATE FOR' else 'LOCATE FOR '+fx, '? RECNO()' if verb=='LOCATE FOR' else ''])
            print('  %-14s %-11s %6.3f s  %s'%(lab,verb,t,ans(o)))
        t,o=run(pre+['SQLSEL SELECT COUNT(*), SUM(C) FROM R1M WHERE '+sx])
        acc=[x.strip() for x in o.splitlines() if 'access path' in x][:1]
        print('  %-14s %-11s %6.3f s  %s %s'%(lab,'SQLSEL',t,ans(o)[-40:],acc))
