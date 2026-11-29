import sys
N="'.NULL.'"; U="'<UNMATCHED>'"
def nn(c): return f"IFNULL({c},{N})"
def nu(c): return f"IFNULL({c},{U})"
# (tag, unordered, claim, sqlsel, sqlite)
P=[
("01",True,"stored NULLs display .NULL.; the blank NAME of ID 3 stays blank",
 "SELECT ID,NAME,QTY,GRP FROM SN_X",
 f"SELECT ID,{nn('NAME')},{nn('QTY')},{nn('GRP')} FROM SN_X"),
("02",True,"IS NULL is true for the stored NULL only",
 "SELECT ID FROM SN_X WHERE NAME IS NULL",
 "SELECT ID FROM SN_X WHERE NAME IS NULL"),
("03",True,"IS NOT NULL keeps the blank: blank is a value",
 "SELECT ID FROM SN_X WHERE NAME IS NOT NULL",
 "SELECT ID FROM SN_X WHERE NAME IS NOT NULL"),
("04",True,"a comparison with a stored NULL is UNKNOWN, so the row is dropped",
 "SELECT ID FROM SN_X WHERE QTY < 4",
 "SELECT ID FROM SN_X WHERE QTY < 4"),
("05",True,"NOT UNKNOWN is still UNKNOWN (three-valued logic)",
 "SELECT ID FROM SN_X WHERE NOT (QTY < 4)",
 "SELECT ID FROM SN_X WHERE NOT (QTY < 4)"),
("06",True,"COALESCE and CASE see the stored NULL",
 "SELECT ID,COALESCE(NAME,'none') AS NM,CASE WHEN QTY IS NULL THEN 'Q-NULL' WHEN QTY > 4 THEN 'HI' ELSE 'LO' END AS BAND FROM SN_X",
 "SELECT ID,COALESCE(NAME,'none'),CASE WHEN QTY IS NULL THEN 'Q-NULL' WHEN QTY > 4 THEN 'HI' ELSE 'LO' END FROM SN_X"),
("07",True,"COUNT(*) counts rows; COUNT/SUM/MIN/MAX(col) skip stored NULLs",
 "SELECT COUNT(*) AS N_ALL,COUNT(GRP) AS N_GRP,COUNT(QTY) AS N_QTY,SUM(QTY) AS T,MIN(QTY) AS LO,MAX(QTY) AS HI FROM SN_X",
 "SELECT COUNT(*),COUNT(GRP),COUNT(QTY),SUM(QTY),MIN(QTY),MAX(QTY) FROM SN_X"),
("08",False,"GROUP BY makes one NULL group, and it sorts first under ASC",
 "SELECT GRP,COUNT(*) AS N,SUM(QTY) AS T FROM SN_X GROUP BY GRP ORDER BY GRP",
 f"SELECT {nn('GRP')},COUNT(*),SUM(QTY) FROM SN_X GROUP BY GRP ORDER BY GRP"),
("09",False,"the NULL group sorts last under DESC",
 "SELECT GRP,COUNT(*) AS N FROM SN_X GROUP BY GRP ORDER BY GRP DESC",
 f"SELECT {nn('GRP')},COUNT(*) FROM SN_X GROUP BY GRP ORDER BY GRP DESC"),
("10",True,"SUM over only stored NULLs is NULL",
 "SELECT GRP,SUM(QTY) AS T FROM SN_X WHERE ID = 4 GROUP BY GRP",
 f"SELECT {nn('GRP')},{nn('SUM(QTY)')} FROM SN_X WHERE ID = 4 GROUP BY GRP"),
("11",True,"DISTINCT keeps exactly one NULL",
 "SELECT DISTINCT GRP FROM SN_X",
 f"SELECT DISTINCT {nn('GRP')} FROM SN_X"),
("12",False,"ORDER BY: NULL is the lowest value, first under ASC",
 "SELECT ID,QTY FROM SN_X ORDER BY QTY",
 f"SELECT ID,{nn('QTY')} FROM SN_X ORDER BY QTY,ID"),
("13",False,"ORDER BY ... DESC puts NULLs last",
 "SELECT ID,QTY FROM SN_X ORDER BY QTY DESC",
 f"SELECT ID,{nn('QTY')} FROM SN_X ORDER BY QTY DESC,ID"),
("14",False,"explicit NULLS LAST under ASC",
 "SELECT ID,QTY FROM SN_X ORDER BY QTY ASC NULLS LAST",
 f"SELECT ID,{nn('QTY')} FROM SN_X ORDER BY (QTY IS NULL),QTY,ID"),
("15",False,"explicit NULLS FIRST under DESC",
 "SELECT ID,QTY FROM SN_X ORDER BY QTY DESC NULLS FIRST",
 f"SELECT ID,{nn('QTY')} FROM SN_X ORDER BY (QTY IS NULL) DESC,QTY DESC,ID"),
("16",False,"expression projection, two ORDER BY keys, NULLS LAST on the first",
 "SELECT ID,COALESCE(NAME,'none') AS NM,GRP FROM SN_X ORDER BY GRP NULLS LAST,ID DESC",
 f"SELECT ID,COALESCE(NAME,'none'),{nn('GRP')} FROM SN_X ORDER BY (GRP IS NULL),GRP,ID DESC"),
("17",True,"an equi-join never matches NULL to NULL",
 "SELECT X.ID,R.LABEL FROM SN_X X JOIN SN_R R ON X.GRP = R.GRP",
 "SELECT X.ID,R.LABEL FROM SN_X X JOIN SN_R R ON X.GRP = R.GRP"),
("18",True,"LEFT JOIN: a stored NULL key (.NULL.) beside the unmatched cell it causes",
 "SELECT X.ID,X.GRP,R.LABEL FROM SN_X X LEFT JOIN SN_R R ON X.GRP = R.GRP",
 f"SELECT X.ID,{nn('X.GRP')},{nu('R.LABEL')} FROM SN_X X LEFT JOIN SN_R R ON X.GRP = R.GRP"),
("19",False,"an outer-join absence sorts as NULL: lowest",
 "SELECT X.ID,R.LABEL FROM SN_X X LEFT JOIN SN_R R ON X.GRP = R.GRP ORDER BY R.LABEL",
 f"SELECT X.ID,{nu('R.LABEL')} FROM SN_X X LEFT JOIN SN_R R ON X.GRP = R.GRP ORDER BY R.LABEL,X.ID"),
("20",True,"LEFT JOIN from the side whose NULL key matches nothing",
 "SELECT R.LABEL,X.ID FROM SN_R R LEFT JOIN SN_X X ON R.GRP = X.GRP",
 f"SELECT R.LABEL,{nu('X.ID')} FROM SN_R R LEFT JOIN SN_X X ON R.GRP = X.GRP"),
("21",True,"WHERE over a stored NULL inside a join",
 "SELECT X.ID,R.LABEL FROM SN_X X LEFT JOIN SN_R R ON X.GRP = R.GRP WHERE X.QTY IS NULL",
 f"SELECT X.ID,{nu('R.LABEL')} FROM SN_X X LEFT JOIN SN_R R ON X.GRP = R.GRP WHERE X.QTY IS NULL"),
("22",True,"VFP nullable table: stored NULL displays .NULL., blank stays blank",
 "SELECT ID,NOTE FROM SN_V",
 f"SELECT ID,{nn('NOTE')} FROM SN_V"),
("23",True,"VFP nullable table: IS NULL reads the _NullFlags bit (was a refusal)",
 "SELECT ID FROM SN_V WHERE NOTE IS NULL",
 "SELECT ID FROM SN_V WHERE NOTE IS NULL"),
("24",True,"three-table join: x64 and VFP NULLs and an absence in one row source",
 "SELECT X.ID,R.LABEL,V.NOTE FROM SN_X X JOIN SN_R R ON X.GRP = R.GRP LEFT JOIN SN_V V ON X.ID = V.ID",
 f"SELECT X.ID,R.LABEL,IFNULL(V.NOTE,CASE WHEN V.ID IS NULL THEN {U} ELSE {N} END) FROM SN_X X JOIN SN_R R ON X.GRP = R.GRP LEFT JOIN SN_V V ON X.ID = V.ID"),
]
REF=["SELECT ID FROM SN_X ORDER BY QTY NULLS SOMETIMES",
     "SELECT ID FROM SN_X ORDER BY QTY ASC DESC"]
mode=sys.argv[1]
if mode=="pairs":
    for t,u,c,_,_ in P: print(f'        {{"SN-S{t}", "SN-O{t}", {"true" if u else "false"}}},   // {c}')
    sys.exit()
X=[(1,"alpha",5,"A"),(2,None,3,"A"),(3,"",None,"B"),(4,"delta",None,None),(5,"echo",7,None),(6,"alpha",2,"B")]
R=[("A","grpA"),("B","grpB"),(None,"nogrp"),("C","grpC")]
V=[(1,"kept"),(2,None),(3,"")]
def rv(v,num=False):
    if v is None: return "NULL"
    return str(v) if num else '"'+v+'"'
def sq(v): return "NULL" if v is None else (str(v) if isinstance(v,int) else "'"+v+"'")
L=[]
L.append(open(sys.argv[2]).read().rstrip("\n"))
L+=["","SET ECHO OFF","STOP_ON_ERROR OFF","","SET PATH DBF DBF/SANDBOX","SET PATH INDEXES INDEXES/SANDBOX","SET PATH LMDB LMDB/SANDBOX","",
    "CLOSE ALL","ERASE TABLE SN_X CONFIRM","ERASE TABLE SN_R CONFIRM","ERASE TABLE SN_V CONFIRM","",
    "CREATE X64 SN_X (ID N(4,0), NAME C(8) NULL, QTY N(6,0) NULL, GRP C(4) NULL)"]
for i,n,q,g in X:
    L+=["APPEND",f"REPLACE ID WITH {i}",f"REPLACE NAME WITH {rv(n)}",f"REPLACE QTY WITH {rv(q,True)}",f"REPLACE GRP WITH {rv(g)}"]
L+=["CLOSE","","CREATE X64 SN_R (GRP C(4) NULL, LABEL C(8))"]
for g,l in R: L+=["APPEND",f"REPLACE GRP WITH {rv(g)}",f"REPLACE LABEL WITH {rv(l)}"]
L+=["CLOSE","","CREATE VFP SN_V (ID N(4,0), NOTE C(8) NULL)"]
for i,n in V: L+=["APPEND",f"REPLACE ID WITH {i}",f"REPLACE NOTE WITH {rv(n)}"]
L+=["CLOSE","","SELECT 1","USE SN_X","SELECT 2","USE SN_R","SELECT 3","USE SN_V NOINDEX",""]
for t,u,c,s,_ in P: L+=[f"* SN-S{t}: {c}",f'FORMULA "SN-S{t}-BEGIN"',f"SQLSEL {s}",f'FORMULA "SN-S{t}-END"',""]
L+=['FORMULA "SN-REFUSALS-BEGIN"']+[f"SQLSEL {r}" for r in REF]+['FORMULA "SN-REFUSALS-END"',""]
L+=['FORMULA "SN-ORACLE-BEGIN"',"SQLITE OPEN :memory:",
    "SQLITE EXEC CREATE TABLE SN_X (ID INTEGER, NAME TEXT, QTY INTEGER, GRP TEXT);",
    "SQLITE EXEC CREATE TABLE SN_R (GRP TEXT, LABEL TEXT);",
    "SQLITE EXEC CREATE TABLE SN_V (ID INTEGER, NOTE TEXT);",
    "SQLITE EXEC INSERT INTO SN_X VALUES "+",".join("("+",".join(sq(v) for v in r)+")" for r in X)+";",
    "SQLITE EXEC INSERT INTO SN_R VALUES "+",".join("("+",".join(sq(v) for v in r)+")" for r in R)+";",
    "SQLITE EXEC INSERT INTO SN_V VALUES "+",".join("("+",".join(sq(v) for v in r)+")" for r in V)+";",""]
for t,u,c,_,o in P: L+=[f'FORMULA "SN-O{t}-BEGIN"',f"SQLITE SELECT {o};",f'FORMULA "SN-O{t}-END"',""]
L+=["SQLITE CLOSE",'FORMULA "SN-ORACLE-END"',"","CLOSE ALL","ERASE TABLE SN_X CONFIRM","ERASE TABLE SN_R CONFIRM","ERASE TABLE SN_V CONFIRM","",'FORMULA "SN-END"']
open(sys.argv[3],"w").write("\n".join(L)+"\n")
