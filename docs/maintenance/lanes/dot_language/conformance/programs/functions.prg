DOT 1.0
? Fact(20), fact(5)
? Sum({1, {2, 3}, {4, {5}}})
? Nothing()

FUNCTION Fact(n)
    LOCAL mine = n
    IF n > 1
        LOCAL below = Fact(n - 1)
        RETURN mine * below
    ENDIF
    RETURN 1
ENDFUNC

FUNCTION Sum(list)
    LOCAL total = 0
    FOR EACH item IN list
        total = total + Part(item)
    ENDFOR
    RETURN total
ENDFUNC

FUNCTION Part(item)
    TRY
        RETURN item + 0
    CATCH err
        RETURN Sum(item)
    ENDTRY
ENDFUNC

FUNCTION Nothing()
ENDFUNC
