DOT 1.0
LOCAL a = {10, {20, 30}}
LOCAL b = a
b[1] = 11
b[2, 1] = 21
? a[1], a[2][1], a, a = b
TRY
    ? a[3]
CATCH err
    ? err.Code, err.Message
ENDTRY
TRY
    a[1] = b
CATCH err
    ? err.Code
ENDTRY
TRY
    ? a[1.5]
CATCH err
    ? err.Code
ENDTRY
? a.Count, a[2].Count, {}.Count
TRY
    a.Count = 5
CATCH err
    ? err.Code
ENDTRY
TRY
    ? a.Length
CATCH err
    ? err.Code, err.Message
ENDTRY
