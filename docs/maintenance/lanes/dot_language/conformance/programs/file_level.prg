DOT 1.0
? Show()
LOCAL mine = 1
Change(5)
? mine, Show(), Hide()
? mine
IF TRUE
    LOCAL mine_too = mine + 1
    ? mine_too
ENDIF

FUNCTION Show()
    RETURN mine
ENDFUNC

FUNCTION Change(n)
    mine = mine + n
ENDFUNC

FUNCTION Hide()
    LOCAL mine = 100
    mine = mine + 1
    RETURN mine
ENDFUNC
