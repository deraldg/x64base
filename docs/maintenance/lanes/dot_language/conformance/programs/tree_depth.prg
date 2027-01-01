DOT 1.0
CLASS Part FOR TABLE PARTS
    TREE KEY PART_ID PARENT PARENT_ID

    METHOD TotalCost()
        LOCAL total = THIS.COST
        FOR EACH p IN THIS.Children()
            total = total + p.TotalCost()
        ENDFOR
        RETURN total
    ENDMETHOD
ENDCLASS

LOCAL seen = 0
TRY
    WALK p FROM Part.Find("BIKE")
        seen = seen + 1
    ENDWALK
CATCH err
    ? err.Code, err.Message
ENDTRY
? seen
