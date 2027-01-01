DOT 1.0
TRY
    ? 1 / 0
CATCH err
    ? err.Code, err.Line, err.Message
ENDTRY
TRY
    ? "a" + 1
CATCH err
    ? err.Code, err.Message
ENDTRY
TRY
    ? 1 = "1"
CATCH err
    ? err.Code
ENDTRY
TRY
    ? 99999999999999999999999999999999999999 + 1
CATCH err
    ? err.Code
ENDTRY
TRY
    TRY
        THROW "no such term", "TERM_MISSING"
    CATCH inner
        ? "first", inner.Line
        THROW inner
    ENDTRY
CATCH err
    ? err.Code, err.Line, err.Message
ENDTRY
