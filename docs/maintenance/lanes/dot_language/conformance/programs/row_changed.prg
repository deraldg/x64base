DOT 1.0
CLASS Student FOR TABLE STUDENTS
ENDCLASS

LOCAL mine = Student.Find(1)
LOCAL theirs = Student.Find(1)
theirs.GPA = 2
theirs.Save()
mine.GPA = 4
TRY
    mine.Save()
CATCH err
    ? err.Code
ENDTRY
? Student.Find(1).GPA
