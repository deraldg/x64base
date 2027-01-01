DOT 1.0
CLASS Node FOR TABLE LOOPS
    TREE KEY NODE_ID PARENT PARENT_ID
ENDCLASS

TRY
    WALK p FROM Node.Find("A")
    ENDWALK
CATCH err
    ? err.Code, err.Message
ENDTRY
WALK p FROM Node.Find("A") NOCYCLE
    ? p.Path, p.LoopSkipped
ENDWALK
