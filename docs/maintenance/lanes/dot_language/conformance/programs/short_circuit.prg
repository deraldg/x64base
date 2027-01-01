DOT 1.0
FUNCTION SideEffect()
    ? "ran"
    RETURN TRUE
ENDFUNC

? FALSE AND SideEffect()
? TRUE OR SideEffect()
? TRUE AND SideEffect()
