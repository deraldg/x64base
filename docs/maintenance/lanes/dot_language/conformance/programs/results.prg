DOT 1.0
LOCAL q = QUERY
    SELECT S.SID, E.SID, S.LNAME, E.STATUS AS "CLASS"
    FROM STUDENTS S JOIN ENROLL E ON E.SID = S.SID
    ORDER BY E.ENR_ID
ENDQUERY
LOCAL r = q.Row(3)
? r.LNAME, r.CLASS, q.Columns[3]
TRY
    ? r.SID
CATCH err
    ? err.Code
ENDTRY
TRY
    r.LNAME = "x"
CATCH err
    ? err.Code
ENDTRY
TRY
    ? r.NOPE
CATCH err
    ? err.Code, err.Message
ENDTRY
LOCAL none
TRY
    ? none.LNAME
CATCH err
    ? err.Code
ENDTRY
