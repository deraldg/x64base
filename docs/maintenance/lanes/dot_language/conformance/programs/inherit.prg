DOT 1.0
CLASS Report
    DATA Lines = 0

    METHOD Title()
        RETURN "Report"
    ENDMETHOD

    METHOD Run(rows)
        FOR EACH r IN rows
            THIS.Lines = THIS.Lines + 1
        ENDFOR
        ? THIS.Title(), THIS.Lines
    ENDMETHOD
ENDCLASS

CLASS Roster INHERITS Report
    DATA Term

    METHOD Init(term)
        THIS.Term = term
    ENDMETHOD

    METHOD Title()
        RETURN SUPER.Title() + " for " + THIS.Term
    ENDMETHOD
ENDCLASS

LOCAL plain = Report()
LOCAL fall = Roster("fall")
fall.Run({1, 2})
plain.Run({})
? fall.Lines, plain.Lines
TRY
    fall.Lines = 9
CATCH err
    ? err.Code
ENDTRY
TRY
    plain = Report(1)
CATCH err
    ? err.Code
ENDTRY
