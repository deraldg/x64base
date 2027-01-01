DOT 1.0
? "must not print"
LOCAL file_level = 1
? LNAME
totl = 2
LOCAL file_level = 3
? Missing(1)
? One(1, 2), RECNO()
QUERY_ME = 1
FUNCTION One(a)
    RETURN a + file_level
ENDFUNC
FUNCTION Upper(a)
ENDFUNC
CLASS One
ENDCLASS
