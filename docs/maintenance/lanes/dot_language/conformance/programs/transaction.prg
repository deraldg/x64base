DOT 1.0
CLASS Student FOR TABLE STUDENTS
ENDCLASS

FUNCTION Major(id)
    RETURN Student.Find(id).MAJOR
ENDFUNC

FUNCTION LeaveEarly(id)
    TRANSACTION
        UPDATE STUDENTS SET MAJOR = 'GONE' WHERE SID = :id
        RETURN "left"
    ENDTRANSACTION
ENDFUNC

LOCAL id = 2
LOCAL major = "ART"
TRANSACTION
    UPDATE ENROLL SET STATUS = 'I' WHERE SID = :id
    UPDATE STUDENTS SET MAJOR = :major WHERE SID = :id
ENDTRANSACTION
? Major(id)

TRY
    TRANSACTION
        UPDATE STUDENTS SET MAJOR = 'BAD' WHERE SID = :id
        LOCAL s = Student.Find(1)
        s.MAJOR = "BAD"
        s.Save()
        THROW "changed my mind"
    ENDTRANSACTION
CATCH err
    ? err.Message
ENDTRY
? Major(id), Major(1)
? LeaveEarly(id), Major(id)
UPDATE STUDENTS SET MAJOR = 'LAW' WHERE SID = :id
? Major(id)
