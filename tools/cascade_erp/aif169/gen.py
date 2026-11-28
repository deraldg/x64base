import sys,re,os
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from battery import B
head=open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'header.txt')).read()
tables=sorted({t for q in B for t in re.findall(r'CASCADE_[A-Z_]+',q[3])})
L=[head.rstrip('\n')]
for i,t in enumerate(tables,1): L+= [f"SELECT {i}",f"USE {t}"]
L.append("")
for q in B:
    n=q[0][1:]; L+=[f"* {q[0]} [{q[1]}] {q[2]}",f'FORMULA "CASOR-S{n}-BEGIN"',q[3],f'FORMULA "CASOR-S{n}-END"',""]
L+=['FORMULA "CASOR-ORACLE-BEGIN"',"SQLITE OPEN systems/cascade_erp/sqlite/cascade_precision_mfg_erp.sqlite"]
for q in B:
    n=q[0][1:]; L+=[f'FORMULA "CASOR-O{n}-BEGIN"',"SQLITE SELECT "+q[4],f'FORMULA "CASOR-O{n}-END"']
L+=["SQLITE CLOSE",'FORMULA "CASOR-ORACLE-END"',"","CLOSE ALL","DO x64",'FORMULA "CASOR-END"']
open(sys.argv[1],'w').write("\n".join(L)+"\n")
