DOT 1.0
CLASS Item FOR TABLE ITEMS
    TREE KEY ITEM_ID LINK BOM PARENT PARENT_ID CHILD CHILD_ID QUANTITY QTY

    METHOD TotalCost()
        LOCAL total = THIS.COST
        FOR EACH p IN THIS.Children()
            total = total + p.Quantity * p.TotalCost()
        ENDFOR
        RETURN total
    ENDMETHOD
ENDCLASS

LOCAL total = 0
WALK p FROM Item.Find("BIKE")
    IF p.ITEM_ID = "BOLT"
        ? p.Path, p.Parent().NAME, p.Quantity
    ENDIF
    total = total + p.PathQuantity * p.COST
ENDWALK
? total, Item.Find("BIKE").TotalCost()
