DOT 1.0
LOCAL n
? n, n + 1, n = NULL, n IS NULL, "" IS NOT NULL
? FALSE AND n, n AND FALSE, TRUE OR n, n OR TRUE
? TRUE AND n, FALSE OR n, NOT n
IF n
    ? "wrong"
ELSEIF n = 1
    ? "wrong"
ELSE
    ? "NULL is not true"
ENDIF
