DOT 1.0
FUNCTION Down(n)
    IF n = 1
        RETURN "bottom"
    ENDIF
    RETURN Down(n - 1)
ENDFUNC

? Down(1000)
TRY
    ? Down(1001)
CATCH err
    ? err.Code, err.Message
ENDTRY
? Down(1000)
