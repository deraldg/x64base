DOT 1.0
LOCAL total = 0
FOR i = 10 TO 1 STEP -3
    IF i = 7
        CONTINUE
    ENDIF
    total = total ;
        + i
ENDFOR
? total
FOR i = 1 TO 0
    ? "wrong"
ENDFOR
FOR EACH word IN {"a", "b", "c"}
    IF word = "c"
        EXIT
    ENDIF
    ? word
ENDFOR
LOCAL n = 3
WHILE n > 0
    n = n - 1
ENDWHILE
? n
TRY
    FOR i = 1 TO 3 STEP 0
    ENDFOR
CATCH err
    ? err.Code
ENDTRY
TRY
    FOR EACH x IN NULL
    ENDFOR
CATCH err
    ? err.Code
ENDTRY
