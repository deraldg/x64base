"""S/4-style ERP test schema: table definitions (the one source for DDL, schemas and tags).

Table and field names follow the SAP S/4HANA objects taught in MIS 3250 (MARA, KNA1,
VBAK, EKKO, ACDOCA ...). Columns are a teaching/benchmark SUBSET chosen for this
project; nothing here is copied from SAP's data dictionary. Not affiliated with or
endorsed by SAP SE. SAP and S/4HANA are trademarks of SAP SE.

Column spec: (name, type, nullable, description)
  type: "C<n>" text, "N<p>.<s>" fixed decimal, "D" date, "I" integer
Table spec: name -> dict(desc, module, kind, pk=[...], fks=[(cols, parent, parent_cols)], cols=[...])
"""
from __future__ import annotations

def c(name, typ, desc, null=False):
    return (name, typ, null, desc)

T = {}

def table(name, module, kind, desc, pk, cols, fks=()):
    T[name] = dict(name=name, module=module, kind=kind, desc=desc, pk=list(pk),
                   cols=list(cols), fks=[(list(a), p, list(b)) for a, p, b in fks])

# ---------------------------------------------------------------- org units
table("T001", "ORG", "config", "Company codes", ["BUKRS"], [
    c("BUKRS", "C4", "Company code"), c("BUTXT", "C25", "Company name"),
    c("ORT01", "C25", "City"), c("LAND1", "C3", "Country"),
    c("WAERS", "C5", "Local currency"), c("KTOPL", "C4", "Chart of accounts")])
table("T001W", "ORG", "config", "Plants", ["WERKS"], [
    c("WERKS", "C4", "Plant"), c("NAME1", "C30", "Plant name"),
    c("BWKEY", "C4", "Valuation area"), c("BUKRS", "C4", "Company code (T001K folded in)"),
    c("ORT01", "C25", "City"), c("REGIO", "C3", "Region/state"), c("LAND1", "C3", "Country")],
    [(["BUKRS"], "T001", ["BUKRS"])])
table("T001L", "ORG", "config", "Storage locations", ["WERKS", "LGORT"], [
    c("WERKS", "C4", "Plant"), c("LGORT", "C4", "Storage location"), c("LGOBE", "C16", "Description")],
    [(["WERKS"], "T001W", ["WERKS"])])
table("TVKO", "ORG", "config", "Sales organizations", ["VKORG"], [
    c("VKORG", "C4", "Sales organization"), c("VTEXT", "C20", "Description"),
    c("BUKRS", "C4", "Company code"), c("WAERS", "C5", "Currency")],
    [(["BUKRS"], "T001", ["BUKRS"])])

# ---------------------------------------------------------------- business partners
table("BUT000", "BP", "master", "Business partners (S/4 BP; same number as customer/vendor)", ["PARTNER"], [
    c("PARTNER", "C10", "Business partner"), c("BU_TYPE", "C1", "1 person, 2 organization"),
    c("NAME_ORG1", "C40", "Organization name", True), c("NAME_FIRST", "C40", "First name", True),
    c("NAME_LAST", "C40", "Last name", True), c("BU_SORT1", "C20", "Search term"),
    c("BPROLE", "C6", "Main role: FLCU01 customer, FLVN01 vendor (BUT100 folded in)"),
    c("CRDAT", "D", "Created on")])
table("KNA1", "SD", "master", "Customer general data", ["KUNNR"], [
    c("KUNNR", "C10", "Customer"), c("NAME1", "C35", "Name"), c("STRAS", "C35", "Street"),
    c("ORT01", "C35", "City"), c("PSTLZ", "C10", "Postal code"), c("REGIO", "C3", "Region/state"),
    c("LAND1", "C3", "Country"), c("KTOKD", "C4", "Account group"), c("ERDAT", "D", "Created on")],
    [(["KUNNR"], "BUT000", ["PARTNER"])])
table("KNB1", "FI", "master", "Customer company-code data", ["KUNNR", "BUKRS"], [
    c("KUNNR", "C10", "Customer"), c("BUKRS", "C4", "Company code"),
    c("AKONT", "C10", "Reconciliation account"), c("ZTERM", "C4", "Payment terms")],
    [(["KUNNR"], "KNA1", ["KUNNR"]), (["BUKRS"], "T001", ["BUKRS"])])
table("KNVV", "SD", "master", "Customer sales-area data", ["KUNNR", "VKORG", "VTWEG", "SPART"], [
    c("KUNNR", "C10", "Customer"), c("VKORG", "C4", "Sales org"), c("VTWEG", "C2", "Distribution channel"),
    c("SPART", "C2", "Division"), c("KDGRP", "C2", "Customer group"), c("WAERS", "C5", "Currency"),
    c("ZTERM", "C4", "Payment terms"), c("KONDA", "C2", "Price group (discount %)")],
    [(["KUNNR"], "KNA1", ["KUNNR"]), (["VKORG"], "TVKO", ["VKORG"])])
table("LFA1", "MM", "master", "Vendor (supplier) general data", ["LIFNR"], [
    c("LIFNR", "C10", "Vendor"), c("NAME1", "C35", "Name"), c("STRAS", "C35", "Street"),
    c("ORT01", "C35", "City"), c("PSTLZ", "C10", "Postal code"), c("REGIO", "C3", "Region/state"),
    c("LAND1", "C3", "Country"), c("KTOKK", "C4", "Account group"), c("ERDAT", "D", "Created on")],
    [(["LIFNR"], "BUT000", ["PARTNER"])])
table("LFB1", "FI", "master", "Vendor company-code data", ["LIFNR", "BUKRS"], [
    c("LIFNR", "C10", "Vendor"), c("BUKRS", "C4", "Company code"),
    c("AKONT", "C10", "Reconciliation account"), c("ZTERM", "C4", "Payment terms")],
    [(["LIFNR"], "LFA1", ["LIFNR"]), (["BUKRS"], "T001", ["BUKRS"])])

table("LFM1", "MM", "master", "Vendor purchasing-organization data", ["LIFNR", "EKORG"], [
    c("LIFNR", "C10", "Vendor"), c("EKORG", "C4", "Purchasing org"), c("WAERS", "C5", "Order currency"),
    c("ZTERM", "C4", "Payment terms"), c("WEBRE", "C1", "X = GR-based invoice verification", True)],
    [(["LIFNR"], "LFA1", ["LIFNR"])])

# ---------------------------------------------------------------- material
table("MARA", "MM", "master", "Material general data", ["MATNR"], [
    c("MATNR", "C40", "Material"), c("MTART", "C4", "Type: FERT, HALB, ROH, HAWA"),
    c("MATKL", "C9", "Material group"), c("MEINS", "C3", "Base unit"),
    c("BRGEW", "N13.3", "Gross weight"), c("NTGEW", "N13.3", "Net weight"),
    c("GEWEI", "C3", "Weight unit"), c("ERSDA", "D", "Created on"),
    c("LVORM", "C1", "Deletion flag", True)])
table("MAKT", "MM", "master", "Material descriptions", ["MATNR", "SPRAS"], [
    c("MATNR", "C40", "Material"), c("SPRAS", "C1", "Language"), c("MAKTX", "C40", "Description")],
    [(["MATNR"], "MARA", ["MATNR"])])
table("MARC", "PP", "master", "Material plant data (MRP)", ["MATNR", "WERKS"], [
    c("MATNR", "C40", "Material"), c("WERKS", "C4", "Plant"),
    c("BESKZ", "C1", "Procurement: E in-house, F external"), c("DISMM", "C2", "MRP type"),
    c("EISBE", "N13.3", "Safety stock"), c("PLIFZ", "I", "Planned delivery days"),
    c("DZEIT", "I", "In-house production days"), c("EKGRP", "C3", "Purchasing group", True)],
    [(["MATNR"], "MARA", ["MATNR"]), (["WERKS"], "T001W", ["WERKS"])])
table("MARD", "MM", "master", "Storage-location stock (end of run)", ["MATNR", "WERKS", "LGORT"], [
    c("MATNR", "C40", "Material"), c("WERKS", "C4", "Plant"), c("LGORT", "C4", "Storage location"),
    c("LABST", "N15.3", "Unrestricted stock")],
    [(["MATNR", "WERKS"], "MARC", ["MATNR", "WERKS"]), (["WERKS", "LGORT"], "T001L", ["WERKS", "LGORT"])])
table("MBEW", "FI", "master", "Material valuation", ["MATNR", "BWKEY"], [
    c("MATNR", "C40", "Material"), c("BWKEY", "C4", "Valuation area"),
    c("BKLAS", "C4", "Valuation class"), c("VPRSV", "C1", "Price control (S standard)"),
    c("STPRS", "N11.2", "Standard price"), c("PEINH", "I", "Price unit"),
    c("VERPR", "N11.2", "List sales price (simplified; SAP keeps this in conditions)")],
    [(["MATNR"], "MARA", ["MATNR"])])

# ---------------------------------------------------------------- finance / controlling master
table("SKA1", "FI", "master", "G/L accounts (chart of accounts)", ["KTOPL", "SAKNR"], [
    c("KTOPL", "C4", "Chart of accounts"), c("SAKNR", "C10", "G/L account"),
    c("KTOKS", "C4", "Account group"), c("XBILK", "C1", "X = balance sheet account", True),
    c("GLACCOUNT_TYPE", "C1", "X balance, N nonoperating, P primary cost, S secondary")])
table("SKAT", "FI", "master", "G/L account texts", ["SPRAS", "KTOPL", "SAKNR"], [
    c("SPRAS", "C1", "Language"), c("KTOPL", "C4", "Chart of accounts"),
    c("SAKNR", "C10", "G/L account"), c("TXT50", "C50", "Long text")],
    [(["KTOPL", "SAKNR"], "SKA1", ["KTOPL", "SAKNR"])])
table("SKB1", "FI", "master", "G/L accounts (company-code data)", ["BUKRS", "SAKNR"], [
    c("BUKRS", "C4", "Company code"), c("SAKNR", "C10", "G/L account"), c("WAERS", "C5", "Account currency"),
    c("MITKZ", "C1", "Reconciliation for: D customers, K vendors", True),
    c("XOPVW", "C1", "X = open-item management", True), c("XKRES", "C1", "X = line items displayed", True)],
    [(["BUKRS"], "T001", ["BUKRS"])])
table("CSKS", "CO", "master", "Cost centers", ["KOKRS", "KOSTL"], [
    c("KOKRS", "C4", "Controlling area"), c("KOSTL", "C10", "Cost center"),
    c("DATBI", "D", "Valid to"), c("BUKRS", "C4", "Company code"),
    c("KOSAR", "C1", "Category"), c("KTEXT", "C20", "Name"), c("VERAK", "C20", "Person responsible")],
    [(["BUKRS"], "T001", ["BUKRS"])])

# ---------------------------------------------------------------- production master
table("CRHD", "PP", "master", "Work centers (CRTX text folded in)", ["ARBPL", "WERKS"], [
    c("ARBPL", "C8", "Work center"), c("WERKS", "C4", "Plant"), c("VERWE", "C4", "Category"),
    c("KTEXT", "C40", "Description"), c("KOSTL", "C10", "Cost center")],
    [(["WERKS"], "T001W", ["WERKS"])])
table("STKO", "PP", "master", "BOM headers", ["STLNR"], [
    c("STLTY", "C1", "BOM category (M material)"), c("STLNR", "C8", "BOM"), c("STLAL", "C2", "Alternative"),
    c("BMENG", "N13.3", "Base quantity"), c("STLST", "C2", "Status"), c("DATUV", "D", "Valid from")])
table("MAST", "PP", "master", "Material to BOM link", ["MATNR", "WERKS", "STLAN", "STLNR", "STLAL"], [
    c("MATNR", "C40", "Material"), c("WERKS", "C4", "Plant"), c("STLAN", "C1", "BOM usage (1 production)"),
    c("STLNR", "C8", "BOM"), c("STLAL", "C2", "Alternative")],
    [(["MATNR", "WERKS"], "MARC", ["MATNR", "WERKS"]), (["STLNR"], "STKO", ["STLNR"])])
table("STPO", "PP", "master", "BOM items", ["STLNR", "POSNR"], [
    c("STLNR", "C8", "BOM"), c("POSNR", "C4", "Item"), c("IDNRK", "C40", "Component"),
    c("MENGE", "N13.3", "Quantity per base"), c("MEINS", "C3", "Unit")],
    [(["STLNR"], "STKO", ["STLNR"]), (["IDNRK"], "MARA", ["MATNR"])])
table("PLKO", "PP", "master", "Routing headers", ["PLNNR"], [
    c("PLNTY", "C1", "Task list type (N routing)"), c("PLNNR", "C8", "Routing group"),
    c("PLNAL", "C2", "Group counter"), c("WERKS", "C4", "Plant"), c("KTEXT", "C40", "Description")],
    [(["WERKS"], "T001W", ["WERKS"])])
table("MAPL", "PP", "master", "Material to routing link", ["MATNR", "WERKS", "PLNTY", "PLNNR", "PLNAL"], [
    c("MATNR", "C40", "Material"), c("WERKS", "C4", "Plant"), c("PLNTY", "C1", "Task list type"),
    c("PLNNR", "C8", "Routing group"), c("PLNAL", "C2", "Group counter")],
    [(["MATNR", "WERKS"], "MARC", ["MATNR", "WERKS"]), (["PLNNR"], "PLKO", ["PLNNR"])])
table("PLPO", "PP", "master", "Routing operations", ["PLNNR", "VORNR"], [
    c("PLNNR", "C8", "Routing group"), c("VORNR", "C4", "Operation"), c("ARBPL", "C8", "Work center"),
    c("WERKS", "C4", "Plant"), c("LTXA1", "C40", "Operation text"),
    c("VGW01", "N9.3", "Setup minutes"), c("VGW02", "N9.3", "Machine minutes per base"),
    c("BMSCH", "N13.3", "Base quantity")],
    [(["PLNNR"], "PLKO", ["PLNNR"]), (["ARBPL", "WERKS"], "CRHD", ["ARBPL", "WERKS"])])

# ---------------------------------------------------------------- purchasing master
table("EINA", "MM", "master", "Purchasing info records (general)", ["INFNR"], [
    c("INFNR", "C10", "Info record"), c("MATNR", "C40", "Material"), c("LIFNR", "C10", "Vendor")],
    [(["MATNR"], "MARA", ["MATNR"]), (["LIFNR"], "LFA1", ["LIFNR"])])
table("EINE", "MM", "master", "Purchasing info records (org data)", ["INFNR", "EKORG", "WERKS"], [
    c("INFNR", "C10", "Info record"), c("EKORG", "C4", "Purchasing org"), c("WERKS", "C4", "Plant"),
    c("NETPR", "N11.2", "Net price"), c("PEINH", "I", "Price unit"), c("APLFZ", "I", "Lead time days")],
    [(["INFNR"], "EINA", ["INFNR"])])

# ---------------------------------------------------------------- pricing
table("KONH", "SD", "master", "Pricing condition headers", ["KNUMH"], [
    c("KNUMH", "C10", "Condition record"), c("KSCHL", "C4", "Condition type: PR00 price, K007 customer discount"),
    c("KOTABNR", "C3", "Condition table"), c("VAKEY", "C50", "Variable key (material or customer)"),
    c("DATAB", "D", "Valid from"), c("DATBI", "D", "Valid to")])
table("KONP", "SD", "master", "Pricing condition items", ["KNUMH", "KOPOS"], [
    c("KNUMH", "C10", "Condition record"), c("KOPOS", "C2", "Item"), c("KSCHL", "C4", "Condition type"),
    c("KBETR", "N11.2", "Rate (amount, or percent for K007)"), c("KONWA", "C5", "Unit: currency or %"),
    c("KPEIN", "I", "Pricing unit")],
    [(["KNUMH"], "KONH", ["KNUMH"])])

# ---------------------------------------------------------------- order to cash
table("VBAK", "SD", "transaction", "Sales order headers", ["VBELN"], [
    c("VBELN", "C10", "Sales order"), c("AUART", "C4", "Order type"), c("ERDAT", "D", "Created on"),
    c("VKORG", "C4", "Sales org"), c("VTWEG", "C2", "Channel"), c("SPART", "C2", "Division"),
    c("KUNNR", "C10", "Sold-to"), c("BSTNK", "C20", "Customer PO"), c("VDATU", "D", "Requested delivery"),
    c("NETWR", "N15.2", "Net value"), c("WAERK", "C5", "Currency")],
    [(["KUNNR"], "KNA1", ["KUNNR"]), (["VKORG"], "TVKO", ["VKORG"])])
table("VBAP", "SD", "transaction", "Sales order items", ["VBELN", "POSNR"], [
    c("VBELN", "C10", "Sales order"), c("POSNR", "C6", "Item"), c("MATNR", "C40", "Material"),
    c("WERKS", "C4", "Plant"), c("KWMENG", "N15.3", "Order quantity"), c("VRKME", "C3", "Unit"),
    c("NETPR", "N11.2", "Net price"), c("NETWR", "N15.2", "Net value"),
    c("ABGRU", "C2", "Rejection reason", True)],
    [(["VBELN"], "VBAK", ["VBELN"]), (["MATNR"], "MARA", ["MATNR"]), (["WERKS"], "T001W", ["WERKS"])])
table("VBEP", "SD", "transaction", "Sales order schedule lines", ["VBELN", "POSNR", "ETENR"], [
    c("VBELN", "C10", "Sales order"), c("POSNR", "C6", "Item"), c("ETENR", "C4", "Schedule line"),
    c("EDATU", "D", "Delivery date"), c("WMENG", "N15.3", "Ordered quantity"), c("BMENG", "N15.3", "Confirmed quantity")],
    [(["VBELN", "POSNR"], "VBAP", ["VBELN", "POSNR"])])
table("LIKP", "LE", "transaction", "Outbound delivery headers", ["VBELN"], [
    c("VBELN", "C10", "Delivery"), c("LFART", "C4", "Delivery type"), c("ERDAT", "D", "Created on"),
    c("VSTEL", "C4", "Shipping point"), c("KUNNR", "C10", "Ship-to"), c("WADAT_IST", "D", "Actual goods issue")],
    [(["KUNNR"], "KNA1", ["KUNNR"])])
table("LIPS", "LE", "transaction", "Outbound delivery items", ["VBELN", "POSNR"], [
    c("VBELN", "C10", "Delivery"), c("POSNR", "C6", "Item"), c("MATNR", "C40", "Material"),
    c("WERKS", "C4", "Plant"), c("LGORT", "C4", "Storage location"), c("LFIMG", "N15.3", "Delivered quantity"),
    c("VGBEL", "C10", "Reference sales order"), c("VGPOS", "C6", "Reference item")],
    [(["VBELN"], "LIKP", ["VBELN"]), (["VGBEL", "VGPOS"], "VBAP", ["VBELN", "POSNR"])])
table("VBRK", "SD", "transaction", "Billing document headers", ["VBELN"], [
    c("VBELN", "C10", "Billing document"), c("FKART", "C4", "Billing type"), c("FKDAT", "D", "Billing date"),
    c("KUNRG", "C10", "Payer"), c("NETWR", "N15.2", "Net value"), c("MWSBK", "N15.2", "Tax amount"),
    c("WAERK", "C5", "Currency"), c("BUKRS", "C4", "Company code"), c("BELNR", "C10", "Accounting document")],
    [(["KUNRG"], "KNA1", ["KUNNR"])])
table("VBRP", "SD", "transaction", "Billing document items", ["VBELN", "POSNR"], [
    c("VBELN", "C10", "Billing document"), c("POSNR", "C6", "Item"), c("MATNR", "C40", "Material"),
    c("FKIMG", "N15.3", "Billed quantity"), c("NETWR", "N15.2", "Net value"),
    c("VGBEL", "C10", "Reference delivery"), c("VGPOS", "C6", "Reference delivery item"),
    c("AUBEL", "C10", "Sales order"), c("AUPOS", "C6", "Sales order item")],
    [(["VBELN"], "VBRK", ["VBELN"]), (["VGBEL", "VGPOS"], "LIPS", ["VBELN", "POSNR"]),
     (["AUBEL", "AUPOS"], "VBAP", ["VBELN", "POSNR"])])
table("VBFA", "SD", "transaction", "Sales document flow", ["VBELV", "POSNV", "VBELN", "POSNN"], [
    c("VBELV", "C10", "Preceding document"), c("POSNV", "C6", "Preceding item"),
    c("VBELN", "C10", "Subsequent document"), c("POSNN", "C6", "Subsequent item"),
    c("VBTYP_V", "C1", "Preceding category (C order, J delivery)"),
    c("VBTYP_N", "C1", "Subsequent category (J delivery, M invoice, R goods movement)"),
    c("RFMNG", "N15.3", "Referenced quantity"), c("ERDAT", "D", "Created on")])

# ---------------------------------------------------------------- procure to pay
table("EBAN", "MM", "transaction", "Purchase requisitions", ["BANFN", "BNFPO"], [
    c("BANFN", "C10", "Requisition"), c("BNFPO", "C5", "Item"), c("MATNR", "C40", "Material"),
    c("WERKS", "C4", "Plant"), c("MENGE", "N15.3", "Quantity"), c("BADAT", "D", "Requested on"),
    c("LFDAT", "D", "Needed by"), c("EBELN", "C10", "Purchase order", True), c("EBELP", "C5", "PO item", True)],
    [(["MATNR"], "MARA", ["MATNR"])])
table("EKKO", "MM", "transaction", "Purchase order headers", ["EBELN"], [
    c("EBELN", "C10", "Purchase order"), c("BUKRS", "C4", "Company code"), c("BSART", "C4", "Order type"),
    c("LIFNR", "C10", "Vendor"), c("EKORG", "C4", "Purchasing org"), c("EKGRP", "C3", "Purchasing group"),
    c("BEDAT", "D", "Order date"), c("WAERS", "C5", "Currency"), c("ZTERM", "C4", "Payment terms")],
    [(["LIFNR"], "LFA1", ["LIFNR"]), (["BUKRS"], "T001", ["BUKRS"])])
table("EKPO", "MM", "transaction", "Purchase order items", ["EBELN", "EBELP"], [
    c("EBELN", "C10", "Purchase order"), c("EBELP", "C5", "Item"), c("MATNR", "C40", "Material"),
    c("WERKS", "C4", "Plant"), c("LGORT", "C4", "Storage location"), c("MENGE", "N15.3", "Quantity"),
    c("MEINS", "C3", "Unit"), c("NETPR", "N11.2", "Net price"), c("NETWR", "N15.2", "Net value"),
    c("BANFN", "C10", "Requisition", True), c("BNFPO", "C5", "Requisition item", True)],
    [(["EBELN"], "EKKO", ["EBELN"]), (["MATNR"], "MARA", ["MATNR"])])
table("EKET", "MM", "transaction", "PO schedule lines", ["EBELN", "EBELP", "ETENR"], [
    c("EBELN", "C10", "Purchase order"), c("EBELP", "C5", "Item"), c("ETENR", "C4", "Schedule line"),
    c("EINDT", "D", "Delivery date"), c("MENGE", "N15.3", "Scheduled quantity"), c("WEMNG", "N15.3", "Received quantity")],
    [(["EBELN", "EBELP"], "EKPO", ["EBELN", "EBELP"])])
table("RBKP", "MM", "transaction", "Supplier invoice headers", ["BELNR", "GJAHR"], [
    c("BELNR", "C10", "Invoice document"), c("GJAHR", "C4", "Fiscal year"), c("BUKRS", "C4", "Company code"),
    c("BLDAT", "D", "Invoice date"), c("BUDAT", "D", "Posting date"), c("LIFNR", "C10", "Invoicing party"),
    c("RMWWR", "N15.2", "Gross amount"), c("WMWST1", "N15.2", "Tax amount"), c("WAERS", "C5", "Currency")],
    [(["LIFNR"], "LFA1", ["LIFNR"])])
table("RSEG", "MM", "transaction", "Supplier invoice items", ["BELNR", "GJAHR", "BUZEI"], [
    c("BELNR", "C10", "Invoice document"), c("GJAHR", "C4", "Fiscal year"), c("BUZEI", "C6", "Item"),
    c("EBELN", "C10", "Purchase order"), c("EBELP", "C5", "PO item"), c("MATNR", "C40", "Material"),
    c("MENGE", "N15.3", "Quantity"), c("WRBTR", "N15.2", "Amount")],
    [(["BELNR", "GJAHR"], "RBKP", ["BELNR", "GJAHR"]), (["EBELN", "EBELP"], "EKPO", ["EBELN", "EBELP"])])

table("EKBE", "MM", "transaction", "PO history (goods receipts and invoices)",
      ["EBELN", "EBELP", "VGABE", "GJAHR", "BELNR", "BUZEI"], [
    c("EBELN", "C10", "Purchase order"), c("EBELP", "C5", "Item"),
    c("VGABE", "C1", "Transaction: 1 goods receipt, 2 invoice"), c("GJAHR", "C4", "Year"),
    c("BELNR", "C10", "Material or invoice document"), c("BUZEI", "C6", "Line"),
    c("BEWTP", "C1", "History category: E goods receipt, Q invoice"), c("BWART", "C3", "Movement type", True),
    c("BUDAT", "D", "Posting date"), c("MENGE", "N15.3", "Quantity"), c("DMBTR", "N15.2", "Amount"),
    c("SHKZG", "C1", "S debit, H credit")],
    [(["EBELN", "EBELP"], "EKPO", ["EBELN", "EBELP"])])

# ---------------------------------------------------------------- inventory
table("MATDOC", "MM", "transaction", "Material documents (S/4 replaces MKPF/MSEG)", ["MBLNR", "MJAHR", "ZEILE"], [
    c("MBLNR", "C10", "Material document"), c("MJAHR", "C4", "Year"), c("ZEILE", "C4", "Line"),
    c("BWART", "C3", "Movement type: 561 initial, 101 GR, 261 GI order, 601 GI delivery"),
    c("MATNR", "C40", "Material"), c("WERKS", "C4", "Plant"), c("LGORT", "C4", "Storage location"),
    c("SHKZG", "C1", "S receipt, H issue"), c("MENGE", "N15.3", "Quantity (unsigned)"),
    c("MEINS", "C3", "Unit"), c("DMBTR", "N15.2", "Value at standard price"), c("BUDAT", "D", "Posting date"),
    c("EBELN", "C10", "Purchase order", True), c("EBELP", "C5", "PO item", True),
    c("AUFNR", "C12", "Production order", True), c("VBELN_IM", "C10", "Delivery", True),
    c("VBELP_IM", "C6", "Delivery item", True), c("LIFNR", "C10", "Vendor", True), c("KUNNR", "C10", "Customer", True)],
    [(["MATNR", "WERKS", "LGORT"], "MARD", ["MATNR", "WERKS", "LGORT"])])

# ---------------------------------------------------------------- production orders
table("AUFK", "PP", "transaction", "Order master", ["AUFNR"], [
    c("AUFNR", "C12", "Order"), c("AUART", "C4", "Order type"), c("AUTYP", "C2", "Category (10 production)"),
    c("BUKRS", "C4", "Company code"), c("WERKS", "C4", "Plant"), c("ERDAT", "D", "Created on"),
    c("KTEXT", "C40", "Description")],
    [(["WERKS"], "T001W", ["WERKS"])])
table("AFKO", "PP", "transaction", "Production order headers", ["AUFNR"], [
    c("AUFNR", "C12", "Order"), c("GSTRP", "D", "Basic start"), c("GLTRP", "D", "Basic finish"),
    c("GAMNG", "N15.3", "Total quantity"), c("PLNNR", "C8", "Routing"), c("STLNR", "C8", "BOM"),
    c("RSNUM", "C10", "Reservation (components)"), c("AUFPL", "C10", "Operation plan number")],
    [(["AUFNR"], "AUFK", ["AUFNR"]), (["PLNNR"], "PLKO", ["PLNNR"]), (["STLNR"], "STKO", ["STLNR"])])
table("AFPO", "PP", "transaction", "Production order items", ["AUFNR", "POSNR"], [
    c("AUFNR", "C12", "Order"), c("POSNR", "C4", "Item"), c("MATNR", "C40", "Material"),
    c("PSMNG", "N15.3", "Order quantity"), c("WEMNG", "N15.3", "Goods received"), c("LGORT", "C4", "Storage location")],
    [(["AUFNR"], "AFKO", ["AUFNR"]), (["MATNR"], "MARA", ["MATNR"])])

table("RESB", "PP", "transaction", "Reservations (production order components)", ["RSNUM", "RSPOS", "RSART"], [
    c("RSNUM", "C10", "Reservation"), c("RSPOS", "C4", "Item"), c("RSART", "C1", "Record type"),
    c("MATNR", "C40", "Component"), c("WERKS", "C4", "Plant"), c("LGORT", "C4", "Storage location"),
    c("BDTER", "D", "Requirement date"), c("BDMNG", "N15.3", "Required quantity"),
    c("ENMNG", "N15.3", "Withdrawn quantity"), c("AUFNR", "C12", "Order")],
    [(["AUFNR"], "AFKO", ["AUFNR"]), (["MATNR"], "MARA", ["MATNR"])])
table("AFVC", "PP", "transaction", "Production order operations", ["AUFPL", "APLZL"], [
    c("AUFPL", "C10", "Operation plan number"), c("APLZL", "C8", "Counter"), c("VORNR", "C4", "Operation"),
    c("ARBPL", "C8", "Work center"), c("WERKS", "C4", "Plant"), c("LTXA1", "C40", "Operation text"),
    c("AUFNR", "C12", "Order (via AFKO.AUFPL; carried for joins)")],
    [(["AUFNR"], "AFKO", ["AUFNR"]), (["ARBPL", "WERKS"], "CRHD", ["ARBPL", "WERKS"])])
table("AFRU", "PP", "transaction", "Order confirmations", ["RUECK", "RMZHL"], [
    c("RUECK", "C10", "Confirmation"), c("RMZHL", "C8", "Counter"), c("AUFNR", "C12", "Order"),
    c("VORNR", "C4", "Operation"), c("ARBPL", "C8", "Work center"), c("WERKS", "C4", "Plant"),
    c("BUDAT", "D", "Posting date"), c("LMNGA", "N15.3", "Yield"), c("XMNGA", "N15.3", "Scrap"),
    c("ISM01", "N13.3", "Actual setup minutes"), c("ISM02", "N13.3", "Actual machine minutes")],
    [(["AUFNR"], "AFKO", ["AUFNR"])])

# ---------------------------------------------------------------- finance
table("BKPF", "FI", "transaction", "Journal entry headers", ["BUKRS", "BELNR", "GJAHR"], [
    c("BUKRS", "C4", "Company code"), c("BELNR", "C10", "Document"), c("GJAHR", "C4", "Fiscal year"),
    c("BLART", "C2", "Type: SA, WA, WE, RV, RE, DZ, KZ"), c("BLDAT", "D", "Document date"),
    c("BUDAT", "D", "Posting date"), c("MONAT", "C2", "Period"), c("WAERS", "C5", "Currency"),
    c("AWTYP", "C5", "Reference procedure"), c("AWKEY", "C20", "Reference key"), c("USNAM", "C12", "User")],
    [(["BUKRS"], "T001", ["BUKRS"])])
table("ACDOCA", "FI", "transaction", "Universal journal entry line items", ["RLDNR", "RBUKRS", "GJAHR", "BELNR", "DOCLN"], [
    c("RLDNR", "C2", "Ledger (0L)"), c("RBUKRS", "C4", "Company code"), c("GJAHR", "C4", "Fiscal year"),
    c("BELNR", "C10", "Document"), c("DOCLN", "C6", "Line"), c("RACCT", "C10", "G/L account"),
    c("DRCRK", "C1", "S debit, H credit"), c("HSL", "N17.2", "Amount, local currency (signed)"),
    c("RHCUR", "C5", "Local currency"), c("MSL", "N17.3", "Quantity (signed)", True),
    c("BUDAT", "D", "Posting date"), c("POPER", "C3", "Period"), c("BLART", "C2", "Document type"),
    c("RCNTR", "C10", "Cost center", True), c("AUFNR", "C12", "Order", True),
    c("MATNR", "C40", "Material", True), c("WERKS", "C4", "Plant", True),
    c("KUNNR", "C10", "Customer", True), c("LIFNR", "C10", "Vendor", True),
    c("EBELN", "C10", "Purchase order", True), c("EBELP", "C5", "PO item", True),
    c("KDAUF", "C10", "Sales order", True), c("AUGBL", "C10", "Clearing document", True),
    c("AUGDT", "D", "Clearing date", True)],
    [(["RBUKRS", "BELNR", "GJAHR"], "BKPF", ["BUKRS", "BELNR", "GJAHR"]),
     (["RACCT"], "SKA1", ["SAKNR"])])

ORDER = list(T)  # parents before children


def sqlite_type(t: str) -> str:
    if t == "D":
        return "DATE"
    if t == "I":
        return "INTEGER"
    if t[0] == "C":
        return f"VARCHAR({t[1:]})"
    p, s = t[1:].split(".")
    return f"NUMERIC({p},{s})"


def ddl(name: str) -> str:
    t = T[name]
    lines = [f'  "{n}" {sqlite_type(ty)}{"" if nul else " NOT NULL"}' for n, ty, nul, _ in t["cols"]]
    lines.append("  PRIMARY KEY (" + ", ".join(f'"{k}"' for k in t["pk"]) + ")")
    for a, p, b in t["fks"]:
        # composite FKs to non-key parent columns are documentation-only; only full parent keys are declared
        if b == T[p]["pk"]:
            lines.append("  FOREIGN KEY (" + ", ".join(a) + f") REFERENCES {p} (" + ", ".join(b) + ")")
    return f'CREATE TABLE "{name}" (\n' + ",\n".join(lines) + "\n);"
