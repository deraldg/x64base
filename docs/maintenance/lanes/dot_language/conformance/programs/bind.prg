DOT 1.0
FUNCTION ByName(wanted)
    RETURN QUERY
        SELECT SID FROM STUDENTS WHERE LNAME = :wanted
    ENDQUERY
ENDFUNC

? ByName("O'Hara").Count, ByName("x' OR 'a' = 'a").Count
LOCAL q = QUERY
    SELECT ':wanted' AS PLAIN FROM STUDENTS WHERE SID = 1
ENDQUERY
? q.First().PLAIN
