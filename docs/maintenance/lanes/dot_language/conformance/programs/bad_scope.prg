DOT 1.0
PUBLIC total = 0
LOCAL mine = 1
IF TRUE
    LOCAL inner = 2
ENDIF
? inner
totl = 3
PUBLIC mine
? Peek()

FUNCTION Peek()
    LOCAL caller_cannot_see = 1     && mine is file-level: allowed
    RETURN mine + total + Deep()
ENDFUNC

FUNCTION Deep()
    RETURN caller_cannot_see
ENDFUNC
