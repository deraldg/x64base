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

LOCAL pc = Part.Find("PC")
? pc.TotalCost()
LOCAL total = 0
WALK p FROM pc
    ? SPACE(p.Depth * 2) + p.NAME, p.Path
    total = total + p.COST
ENDWALK
? total
WALK p FROM pc BREADTH FIRST ORDER BY COST DESC
    ? p.NAME
ENDWALK
WALK p FROM Part.Find("FAN")
    ? p.Depth, p.Parent() IS NULL, p.Root().NAME
ENDWALK
