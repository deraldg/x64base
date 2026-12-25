# @dottalk.file v1
# subsystem: gui
# layer: data
# owns: the pseudo-SAP app's reports: each one a SELECT over the S/4-style tables and its columns
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
"""The pseudo-SAP app's live reports (read by s4style_app.py and gui/uidef/author_sap.py).

Each report runs its SELECT when it is shown, so it follows the tables. The same
SELECT runs in SQLite, which is how s4style_app_test.py checks the numbers.
Columns: (name, type, caption, help), types as in s4style_schema.py.

Money is in the company currency. ACDOCA.HSL is signed: a debit is positive.
"""

REPORTS = [
    dict(id="ORDER_CASH", name="V_ORDER_TO_CASH", caption="Order to cash",
         desc="Each sales order item with the delivery, billing document and journal entry that followed it",
         sql="SELECT o.VBELN AS SALES_ORDER, o.POSNR AS ITEM, h.KUNNR AS CUSTOMER, o.MATNR AS MATERIAL, "
             "o.KWMENG AS ORDER_QTY, d.VBELN AS DELIVERY, d.LFIMG AS DELIV_QTY, b.VBELN AS BILLING, "
             "b.NETWR AS BILLED, r.BELNR AS JOURNAL "
             "FROM VBAP o JOIN VBAK h ON h.VBELN = o.VBELN "
             "LEFT JOIN LIPS d ON d.VGBEL = o.VBELN AND d.VGPOS = o.POSNR "
             "LEFT JOIN VBRP b ON b.VGBEL = d.VBELN AND b.VGPOS = d.POSNR "
             "LEFT JOIN VBRK r ON r.VBELN = b.VBELN ORDER BY o.VBELN, o.POSNR",
         cols=[("SALES_ORDER", "C10", "Sales order", "VBAP-VBELN"), ("ITEM", "C6", "Item", "VBAP-POSNR"),
               ("CUSTOMER", "C10", "Customer", "VBAK-KUNNR"), ("MATERIAL", "C40", "Material", "VBAP-MATNR"),
               ("ORDER_QTY", "N15.3", "Ordered", "VBAP-KWMENG"), ("DELIVERY", "C10", "Delivery", "LIPS-VBELN; empty = not delivered yet"),
               ("DELIV_QTY", "N15.3", "Delivered", "LIPS-LFIMG"), ("BILLING", "C10", "Billing document", "VBRP-VBELN; empty = not billed yet"),
               ("BILLED", "N15.2", "Billed", "VBRP-NETWR, before tax"), ("JOURNAL", "C10", "Journal entry", "VBRK-BELNR, the document in BKPF and ACDOCA")]),
    dict(id="OPEN_ORDERS", name="V_OPEN_ORDERS", caption="Open order items",
         desc="Sales order items with no delivery yet",
         sql="SELECT o.VBELN AS SALES_ORDER, o.POSNR AS ITEM, h.KUNNR AS CUSTOMER, k.NAME1 AS CUST_NAME, "
             "o.MATNR AS MATERIAL, o.KWMENG AS ORDER_QTY, o.NETWR AS NET_VALUE, h.VDATU AS WANTED "
             "FROM VBAP o JOIN VBAK h ON h.VBELN = o.VBELN JOIN KNA1 k ON k.KUNNR = h.KUNNR "
             "LEFT JOIN LIPS d ON d.VGBEL = o.VBELN AND d.VGPOS = o.POSNR "
             "WHERE d.VBELN IS NULL ORDER BY o.VBELN, o.POSNR",
         cols=[("SALES_ORDER", "C10", "Sales order", "VBAP-VBELN"), ("ITEM", "C6", "Item", "VBAP-POSNR"),
               ("CUSTOMER", "C10", "Customer", "VBAK-KUNNR"), ("CUST_NAME", "C35", "Customer name", "KNA1-NAME1"),
               ("MATERIAL", "C40", "Material", "VBAP-MATNR"), ("ORDER_QTY", "N15.3", "Ordered", "VBAP-KWMENG"),
               ("NET_VALUE", "N15.2", "Net value", "VBAP-NETWR"), ("WANTED", "D", "Requested delivery", "VBAK-VDATU")]),
    dict(id="THREE_WAY", name="V_THREE_WAY", caption="Three-way match",
         desc="Each purchase order item: ordered, received and invoiced quantity",
         sql="SELECT p.EBELN AS PO, p.EBELP AS ITEM, h.LIFNR AS VENDOR, p.MATNR AS MATERIAL, p.MENGE AS ORDERED, "
             "SUM(CASE WHEN e.VGABE = '1' THEN e.MENGE ELSE 0 END) AS RECEIVED, "
             "SUM(CASE WHEN e.VGABE = '2' THEN e.MENGE ELSE 0 END) AS INVOICED "
             "FROM EKPO p JOIN EKKO h ON h.EBELN = p.EBELN "
             "LEFT JOIN EKBE e ON e.EBELN = p.EBELN AND e.EBELP = p.EBELP "
             "GROUP BY p.EBELN, p.EBELP, h.LIFNR, p.MATNR, p.MENGE ORDER BY p.EBELN, p.EBELP",
         cols=[("PO", "C10", "Purchase order", "EKPO-EBELN"), ("ITEM", "C5", "Item", "EKPO-EBELP"),
               ("VENDOR", "C10", "Vendor", "EKKO-LIFNR"), ("MATERIAL", "C40", "Material", "EKPO-MATNR"),
               ("ORDERED", "N15.3", "Ordered", "EKPO-MENGE"), ("RECEIVED", "N15.3", "Received", "Goods receipts in EKBE (VGABE 1)"),
               ("INVOICED", "N15.3", "Invoiced", "Invoice receipts in EKBE (VGABE 2)")]),
    dict(id="STOCK_VALUE", name="V_STOCK_VALUE", caption="Stock and value",
         desc="Stock in each storage location at standard price",
         sql="SELECT s.MATNR AS MATERIAL, t.MAKTX AS DESCRIPT, s.WERKS AS PLANT, s.LGORT AS LOCATION, "
             "s.LABST AS STOCK, m.EISBE AS SAFETY, v.STPRS AS STD_PRICE, s.LABST * v.STPRS / v.PEINH AS STOCK_VAL "
             "FROM MARD s JOIN MAKT t ON t.MATNR = s.MATNR "
             "JOIN MARC m ON m.MATNR = s.MATNR AND m.WERKS = s.WERKS "
             "JOIN MBEW v ON v.MATNR = s.MATNR AND v.BWKEY = s.WERKS ORDER BY s.MATNR, s.WERKS, s.LGORT",
         cols=[("MATERIAL", "C40", "Material", "MARD-MATNR"), ("DESCRIPT", "C40", "Description", "MAKT-MAKTX"),
               ("PLANT", "C4", "Plant", "MARD-WERKS"), ("LOCATION", "C4", "Storage location", "MARD-LGORT"),
               ("STOCK", "N15.3", "Stock", "MARD-LABST"), ("SAFETY", "N13.3", "Safety stock", "MARC-EISBE"),
               ("STD_PRICE", "N11.2", "Standard price", "MBEW-STPRS"), ("STOCK_VAL", "N15.2", "Value", "Stock x standard price")]),
    dict(id="PROD_STATUS", name="V_PROD_STATUS", caption="Production status",
         desc="Each production order: ordered and received quantity",
         sql="SELECT f.AUFNR AS PROD_ORDER, i.MATNR AS MATERIAL, t.MAKTX AS DESCRIPT, a.WERKS AS PLANT, "
             "f.GSTRP AS START_ON, f.GLTRP AS FINISH_ON, i.PSMNG AS ORDERED, i.WEMNG AS RECEIVED "
             "FROM AFKO f JOIN AUFK a ON a.AUFNR = f.AUFNR JOIN AFPO i ON i.AUFNR = f.AUFNR "
             "JOIN MAKT t ON t.MATNR = i.MATNR ORDER BY f.AUFNR",
         cols=[("PROD_ORDER", "C12", "Order", "AFKO-AUFNR"), ("MATERIAL", "C40", "Material", "AFPO-MATNR"),
               ("DESCRIPT", "C40", "Description", "MAKT-MAKTX"), ("PLANT", "C4", "Plant", "AUFK-WERKS"),
               ("START_ON", "D", "Start", "AFKO-GSTRP"), ("FINISH_ON", "D", "Finish", "AFKO-GLTRP"),
               ("ORDERED", "N15.3", "Ordered", "AFPO-PSMNG"), ("RECEIVED", "N15.3", "Received", "AFPO-WEMNG")]),
    dict(id="OPEN_AR", name="V_OPEN_AR", caption="Open receivables",
         desc="Customer invoices not paid yet",
         sql="SELECT j.KUNNR AS CUSTOMER, k.NAME1 AS CUST_NAME, j.BELNR AS JOURNAL, j.BUDAT AS POSTED, j.HSL AS AMOUNT "
             "FROM ACDOCA j JOIN KNA1 k ON k.KUNNR = j.KUNNR "
             "WHERE j.RACCT = '0000121000' AND j.AUGBL IS NULL ORDER BY j.KUNNR, j.BELNR",
         cols=[("CUSTOMER", "C10", "Customer", "ACDOCA-KUNNR"), ("CUST_NAME", "C35", "Customer name", "KNA1-NAME1"),
               ("JOURNAL", "C10", "Journal entry", "ACDOCA-BELNR"), ("POSTED", "D", "Posted on", "ACDOCA-BUDAT"),
               ("AMOUNT", "N15.2", "Amount", "ACDOCA-HSL on account 121000, not cleared")]),
    dict(id="OPEN_AP", name="V_OPEN_AP", caption="Open payables",
         desc="Supplier invoices not paid yet",
         sql="SELECT j.LIFNR AS VENDOR, k.NAME1 AS VEND_NAME, j.BELNR AS JOURNAL, j.BUDAT AS POSTED, 0 - j.HSL AS AMOUNT "
             "FROM ACDOCA j JOIN LFA1 k ON k.LIFNR = j.LIFNR "
             "WHERE j.RACCT = '0000211000' AND j.AUGBL IS NULL ORDER BY j.LIFNR, j.BELNR",
         cols=[("VENDOR", "C10", "Vendor", "ACDOCA-LIFNR"), ("VEND_NAME", "C35", "Vendor name", "LFA1-NAME1"),
               ("JOURNAL", "C10", "Journal entry", "ACDOCA-BELNR"), ("POSTED", "D", "Posted on", "ACDOCA-BUDAT"),
               ("AMOUNT", "N15.2", "Amount", "What we owe: ACDOCA-HSL on account 211000, not cleared, sign turned")]),
    dict(id="TRIAL_BAL", name="V_TRIAL_BAL", caption="Trial balance",
         desc="Each G/L account: debits, credits and balance. The balances add up to zero",
         sql="SELECT j.RACCT AS ACCOUNT, t.TXT50 AS ACCT_NAME, "
             "SUM(CASE WHEN j.HSL > 0 THEN j.HSL ELSE 0 END) AS DEBIT, "
             "SUM(CASE WHEN j.HSL < 0 THEN 0 - j.HSL ELSE 0 END) AS CREDIT, SUM(j.HSL) AS BALANCE "
             "FROM ACDOCA j JOIN SKAT t ON t.SAKNR = j.RACCT GROUP BY j.RACCT, t.TXT50 ORDER BY j.RACCT",
         cols=[("ACCOUNT", "C10", "G/L account", "ACDOCA-RACCT"), ("ACCT_NAME", "C50", "Name", "SKAT-TXT50"),
               ("DEBIT", "N17.2", "Debit", "Sum of the positive lines"), ("CREDIT", "N17.2", "Credit", "Sum of the negative lines, sign turned"),
               ("BALANCE", "N17.2", "Balance", "Debit less credit")]),
]
