DOT 1.0
? total
PUBLIC total = 1, rate
Add(4)
? total, rate
? Hide(50), total
LOCAL q = QUERY
    SELECT LNAME FROM STUDENTS WHERE SID = :total
ENDQUERY
? q.Count
PUBLIC total
? total
FOR i = 1 TO 2
    LOCAL total = 9
    total = total + i
ENDFOR
? total

FUNCTION Add(n)
    total = total + n
    PUBLIC rate = 0.5
ENDFUNC

FUNCTION Hide(total)
    total = total + 1
    RETURN total
ENDFUNC
