DOT 1.0
CLASS Student FOR TABLE STUDENTS
    PROPERTY FullName = TRIM(THIS.FNAME) + " " + TRIM(THIS.LNAME)

    METHOD IsHonors()
        RETURN THIS.GPA >= 3.5
    ENDMETHOD
ENDCLASS

LOCAL s = Student.Find(1)
? s.FullName, s.IsHonors()
LOCAL total = 0
FOR EACH x IN Student.All()
    total = total + x.GPA
ENDFOR
? total
? Student.Find(99) IS NULL
s.GPA = 3.9
? Student.Find(1).GPA
s.Save()
? Student.Find(1).GPA
TRY
    s.FullName = "x"
CATCH err
    ? err.Code
ENDTRY
