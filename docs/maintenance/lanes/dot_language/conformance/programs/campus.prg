DOT 1.0
CLASS Campus INHERITS Workspace
    TABLES STUDENTS, ENROLL

    METHOD Honors()
        RETURN QUERY
            SELECT SID, LNAME FROM STUDENTS WHERE GPA >= 3.5 ORDER BY SID
        ENDQUERY
    ENDMETHOD
ENDCLASS

LOCAL kept, rows, table
USING WORKSPACE c = Campus()
    rows = c.Honors()
    table = c.Tables("STUDENTS")
    ? table.Name
    kept = c
ENDUSING
? rows.Count, rows.Row(2).LNAME
TRY
    ? table.Name
CATCH err
    ? err.Code
ENDTRY
TRY
    ? kept.Honors()
CATCH err
    ? err.Code
ENDTRY
TRY
    kept = Campus()
CATCH err
    ? err.Code
ENDTRY
