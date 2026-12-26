# Our names and SAP's

Written by `scripts/orf_sap_map.py`. Do not edit by hand. Status: review-needed.

Not affiliated with or endorsed by SAP SE. SAP and S/4HANA are trademarks of SAP SE.

Oregon Rain Forest stores its data under plain names. If you know SAP, or will work with it,
this page says where each thing lives there. People and pay, and equipment, started under our names; the other tables had SAP's until
December 26, 2026. SAP's names from PEOPLE down are from general
knowledge and have not been checked against a source.

## PARTS

Everything we buy, make or sell: SAP's material and its text.

| Our column | In SAP |
|---|---|
| PART | MARA.MATNR |
| NAME | MAKT.MAKTX, one row a language |
| KIND | MARA.MTART: PART is ROH, MADEPART HALB, PRODUCT FERT, GOODS HAWA |
| FAMILY | MARA.MATKL, material group |
| UNIT | MARA.MEINS |
| WEIGHT | MARA.NTGEW, typed in; ours comes from the BOM |
| ADDED | MARA.ERSDA |

## STOCK

One part at one plant: how many, where from and what one costs. SAP keeps this in three tables.

| Our column | In SAP |
|---|---|
| PART | MARC.MATNR, MARD.MATNR and MBEW.MATNR |
| PLANT | MARC.WERKS, MARD.WERKS and MBEW.BWKEY |
| PLACE | MARD.LGORT |
| ON_HAND | MARD.LABST |
| KEEP_MIN | MARC.MINBE, reorder point |
| SOURCE | MARC.BESKZ and MARC.SOBSL; ORDER is MARC.SBDKZ, each order on its own |
| MAKE_DAYS | MARC.DZEIT |
| COST | MBEW.STPRS |
| COST_PER | MBEW.PEINH |

## MOVES

A part going on or off the shelf: SAP's material document.

| Our column | In SAP |
|---|---|
| MOVE | MATDOC.MBLNR |
| LINE | MATDOC.ZEILE |
| DAY | MATDOC.BUDAT |
| KIND | MATDOC.BWART: OPENING is 561, BOUGHT and BUILT 101, USED 261, SHIPPED 601, TRUCKED 301 |
| PART | MATDOC.MATNR |
| PLANT | MATDOC.WERKS |
| PLACE | MATDOC.LGORT |
| QTY | MATDOC.MENGE, with the direction in SHKZG |
| VALUE | MATDOC.DMBTR, with the direction in SHKZG |
| PURCHASE | MATDOC.EBELN |
| PURCH_LINE | MATDOC.EBELP |
| RUN | MATDOC.AUFNR |
| SALESORDER | LIPS.VGBEL, through the delivery in MATDOC.VBELN_IM |
| ORDERLINE | LIPS.VGPOS, through MATDOC.VBELP_IM |

## COMPANY

The company itself, in one row: SAP's company code, with a sales organization beside it.

| Our column | In SAP |
|---|---|
| NAME | T001.BUTXT |
| CITY | T001.ORT01 |
| STATE | (ours) |
| MONEY | T001.WAERS and TVKO.WAERS |
| HULLCODE | (ours) |

## PLANTS

Where we build.

| Our column | In SAP |
|---|---|
| PLANT | T001W.WERKS |
| NAME | T001W.NAME1 |
| CITY | T001W.ORT01 |
| STATE | T001W.REGIO |

## PLACES

Where in a plant stock is kept: SAP's storage locations.

| Our column | In SAP |
|---|---|
| PLANT | T001L.WERKS |
| PLACE | T001L.LGORT |
| NAME | T001L.LGOBE |

## SUPPLIERS

Who we buy from: SAP's business partner and vendor, four tables.

| Our column | In SAP |
|---|---|
| SUPPLIER | LFA1.LIFNR and BUT000.PARTNER |
| NAME | LFA1.NAME1 and BUT000.NAME_ORG1 |
| STREET | LFA1.STRAS |
| CITY | LFA1.ORT01 |
| STATE | LFA1.REGIO |
| ZIP | LFA1.PSTLZ |
| PAY_DAYS | LFB1.ZTERM and LFM1.ZTERM: 30 days is NT30 |
| ADDED | LFA1.ERDAT |

## OFFERS

What a supplier sells us, for how much and how soon: SAP's purchasing info record.

| Our column | In SAP |
|---|---|
| SUPPLIER | EINA.LIFNR |
| PART | EINA.MATNR |
| PRICE | EINE.NETPR |
| PRICE_PER | EINE.PEINH |
| DAYS | EINE.APLFZ and MARC.PLIFZ |

## PURCHASES

One purchase, from asking to ordering: SAP's requisition and purchase order.

| Our column | In SAP |
|---|---|
| PURCHASE | EKKO.EBELN; a requisition has its own number, EBAN.BANFN |
| SUPPLIER | EKKO.LIFNR |
| PLANT | EKPO.WERKS and EBAN.WERKS |
| ASKED | EBAN.BADAT |
| ORDERED | EKKO.BEDAT |
| DUE | EKET.EINDT and EBAN.LFDAT |

## PURCH_LINES

The lines of a purchase: SAP's requisition items, order items and schedule lines.

| Our column | In SAP |
|---|---|
| PURCHASE | EKPO.EBELN |
| LINE | EKPO.EBELP and EBAN.BNFPO |
| PART | EKPO.MATNR and EBAN.MATNR |
| QTY | EKPO.MENGE, EBAN.MENGE and EKET.MENGE |
| PRICE | EKPO.NETPR |
| PRICE_PER | EKPO.PEINH |

## BILLS

What suppliers ask us to pay: SAP's supplier invoice.

| Our column | In SAP |
|---|---|
| BILL | RBKP.BELNR |
| SUPPLIER | RBKP.LIFNR |
| DAY | RBKP.BLDAT and RBKP.BUDAT |

## BILL_LINES

The lines of a bill, each for a line of a purchase: SAP's invoice items.

| Our column | In SAP |
|---|---|
| BILL | RSEG.BELNR |
| LINE | RSEG.BUZEI |
| PURCHASE | RSEG.EBELN |
| PURCH_LINE | RSEG.EBELP |
| QTY | RSEG.MENGE |
| AMOUNT | RSEG.WRBTR |

## CHANNELS

The ways we sell: SAP's distribution channels.

| Our column | In SAP |
|---|---|
| CHANNEL | TVTWT.VTWEG: DIRECT is 10, ONLINE 20, WHOLESALE 30 |
| NAME | TVTWT.VTEXT |
| SHIPPING | KONP.KBETR, condition HD00 |

## OUTLETS

Where we sell: SAP's sales offices.

| Our column | In SAP |
|---|---|
| OUTLET | TVKBT.VKBUR |
| NAME | TVKBT.BEZEI |
| CHANNEL | VBAK.VTWEG, chosen again on each order |

## SALESTAX

Sales tax by state: SAP's condition records for tax.

| Our column | In SAP |
|---|---|
| STATE | KONH.VAKEY, after the country |
| PERCENT | KONP.KBETR, condition MWST |
| FROM_DAY | KONH.DATAB |

## PRICES

What one piece costs in a channel: SAP's condition records for price.

| Our column | In SAP |
|---|---|
| CHANNEL | KONH.VAKEY, after the sales organization |
| PART | KONH.VAKEY, at its end |
| PRICE | KONP.KBETR, condition PR00 |
| FROM_DAY | KONH.DATAB |

## CUSTOMERS

Who buys from us: SAP's business partner and customer, five tables.

| Our column | In SAP |
|---|---|
| CUSTOMER | KNA1.KUNNR and BUT000.PARTNER |
| NAME | KNA1.NAME1; BUT000 splits a person's into NAME_FIRST and NAME_LAST |
| KIND | KNVV.KDGRP, customer group, and BUT000.BU_TYPE, person or company |
| STREET | KNA1.STRAS |
| CITY | KNA1.ORT01 |
| STATE | KNA1.REGIO |
| ZIP | KNA1.PSTLZ |
| PAY_DAYS | KNVV.ZTERM and KNB1.ZTERM: 30 days is NT30, at once NT00 |
| CREDITLIMIT | UKMBP_CMS_SGM.CREDIT_LIMIT |
| ADDED | KNA1.ERDAT and BUT000.CRDAT |

## ORDERS

Who ordered, where, and the day they want it: SAP's sales order header.

| Our column | In SAP |
|---|---|
| SALESORDER | VBAK.VBELN |
| CUSTOMER | VBAK.KUNNR |
| OUTLET | VBAK.VKBUR |
| PLANT | VBAP.WERKS, on each line |
| DAY | VBAK.ERDAT |
| WANTED | VBAK.VDATU and VBEP.EDATU |
| THEIR_NO | VBAK.BSTNK |
| SHIPPING | in VBAP.NETWR of the first line; here on its own |
| CREDIT | VBAK.CMGST: PASSED is A, BLOCKED B, RELEASED D |

## ORDER_LINES

The lines of an order: SAP's items and their schedule lines.

| Our column | In SAP |
|---|---|
| SALESORDER | VBAP.VBELN |
| LINE | VBAP.POSNR |
| PART | VBAP.MATNR |
| QTY | VBAP.KWMENG and VBEP.WMENG |
| PRICE | VBAP.NETPR |
| FOR_LINE | VBAP.UEPOS, higher-level item |

## INVOICES

What we ask a customer to pay, one for a whole order: SAP's billing document.

| Our column | In SAP |
|---|---|
| INVOICE | VBRK.VBELN and VBRK.BELNR |
| SALESORDER | VBRP.AUBEL, on each line |
| DAY | VBRK.FKDAT |
| TAX | VBRK.MWSBK |

## HULLS

The hull number of each boat we finish: SAP's serial numbers.

| Our column | In SAP |
|---|---|
| HULL | OBJK.SERNR |
| RUN | SER05.PPAUFNR, through OBJK.OBKNR |

## ERGS

An Erg: a place where a crew turns inputs into an output.

| Our column | In SAP |
|---|---|
| ERG | CRHD.ARBPL |
| NAME | CRTX.KTEXT |
| PLANT | CRHD.WERKS |
| KIND | CRHD.VERWE, work center category |
| SPOTS | KAKO, capacity |
| HOURS | KAKO, capacity |
| SKILL | (ours) |
| TOOLS | (ours) |
| COSTCENTER | CRCO.KOSTL |

## BOMS

A BOM: how one thing is made in one plant. SAP's bill of material and routing headers in one.

| Our column | In SAP |
|---|---|
| BOM | STKO.STLNR and PLKO.PLNNR |
| PART | MAST.MATNR and MAPL.MATNR |
| PLANT | MAST.WERKS and MAPL.WERKS |
| VERSION | STKO.STLAL, alternative |
| FROM_DAY | STKO.DATUV, valid from |

## BOM_STEPS

The steps of a BOM, from Erg to Erg: SAP's routing operations.

| Our column | In SAP |
|---|---|
| BOM | PLPO.PLNNR |
| STEP | PLPO.VORNR |
| ERG | PLPO, work center |
| WORK | PLPO.LTXA1 |
| MINUTES | PLPO.VGW02 |
| MAKES | (ours) |

## BOM_LINES

What a BOM is made of, each line with the step that takes it in: SAP's bill of material items.

| Our column | In SAP |
|---|---|
| BOM | STPO.STLNR |
| LINE | STPO.POSNR |
| PART | STPO.IDNRK |
| QTY | STPO.MENGE |
| OFFCUT | STPO.AUSCH |
| STEP | PLMZ, component allocation |

## FORECASTS

Each guess the planner made for the months ahead: SAP's planned independent requirements, the header.

| Our column | In SAP |
|---|---|
| FORECAST | PBIM.VERSB, version |
| MADE_ON | (ours) |
| FIRST_DAY | (ours) |
| BASIS | (ours) |

## FORECAST_LINES

Its lines, one for a hull and a month: SAP's planned independent requirements, the schedule.

| Our column | In SAP |
|---|---|
| FORECAST | PBIM.VERSB |
| PART | PBIM.MATNR |
| PLANT | PBIM.WERKS |
| FOR_MONTH | PBED.PDATU |
| WANTED | PBED.PLNMG |
| TO_MAKE | PLAF.GSMNG, planned orders, added up by month |

## RUNS

One job in the shop: SAP's production order, three tables in one.

| Our column | In SAP |
|---|---|
| RUN | AUFK.AUFNR |
| BOM | AFKO.PLNNR and AFKO.STLNR |
| QTY | AFKO.GAMNG and AFPO.PSMNG |
| OPENED | AUFK.ERDAT |
| START_DAY | AFKO.GSTRP |
| DUE_DAY | AFKO.GLTRP |
| SALESORDER | AFPO.KDAUF |
| ORDERLINE | AFPO.KDPOS |

## RUN_STEPS

The steps of a run, and what was reported when each was done: SAP's order operations and confirmations.

| Our column | In SAP |
|---|---|
| RUN | AFVC, AFRU.AUFNR |
| STEP | AFVC.VORNR and AFRU.VORNR |
| DONE_DAY | AFRU.BUDAT |
| MINUTES | AFRU.ISM02 |
| GOOD | AFRU.LMNGA |
| SCRAP | AFRU.XMNGA |
| REPORT | AFRU.RUECK |

## RUN_PARTS

The parts set aside for a run: SAP's reservations.

| Our column | In SAP |
|---|---|
| RUN | RESB.AUFNR |
| LINE | RESB.RSPOS |
| PART | RESB.MATNR |
| QTY | RESB.BDMNG |
| STEP | RESB.VORNR |

## ACCOUNTS

What the books count: SAP's general ledger accounts, three tables.

| Our column | In SAP |
|---|---|
| ACCOUNT | SKA1.SAKNR and SKB1.SAKNR, filled up to 10 digits |
| NAME | SKAT.TXT50, one row a language |
| KIND | SKA1.KTOKS, XBILK and GLACCOUNT_TYPE: OWN is ASST, OWE LIAB, OWNERS EQTY, INCOME and COST are PL, INSIDE SECC |

## COSTCENTERS

Each part of the company that costs money: SAP's cost centers.

| Our column | In SAP |
|---|---|
| COSTCENTER | CSKS.KOSTL |
| NAME | CSKS.KTEXT |
| LEAD | CSKS.VERAK, who is responsible |

## ENTRIES

One event in the books: SAP's accounting document header.

| Our column | In SAP |
|---|---|
| ENTRY | BKPF.BELNR |
| DAY | BKPF.BUDAT and BLDAT, and again in ACDOCA.BUDAT |
| KIND | BKPF.BLART with BKPF.AWTYP: INVOICE is RV and VBRK, BILL RE and RMRP, PAID KZ, RECEIVED DZ, HOURS CO and AFRU |
| SOURCE | BKPF.AWKEY, with the year behind it |
| MADE_BY | BKPF.USNAM |

## ENTRY_LINES

The lines of an entry: SAP's universal journal.

| Our column | In SAP |
|---|---|
| ENTRY | ACDOCA.BELNR |
| LINE | ACDOCA.DOCLN |
| ACCOUNT | ACDOCA.RACCT |
| AMOUNT | ACDOCA.HSL, with the side again in DRCRK |
| QTY | ACDOCA.MSL |
| PART | ACDOCA.MATNR |
| PLANT | ACDOCA.WERKS |
| COSTCENTER | ACDOCA.RCNTR |
| RUN | ACDOCA.AUFNR |
| SALESORDER | ACDOCA.KDAUF |
| PURCHASE | ACDOCA.EBELN |
| PURCH_LINE | ACDOCA.EBELP |
| BILL | through the supplier and the clearing, not a field |
| SETTLED_BY | ACDOCA.AUGBL, clearing document |

## PEOPLE

Everyone who works here: SAP keeps a person in infotypes, one table for each kind of fact.

| Our column | In SAP |
|---|---|
| PERSON | PERNR, in every infotype |
| NAME | PA0002, personal data |
| JOB | PA0001.STELL |
| TEAM | PA0001.PERSK, employee subgroup |
| PLANT | PA0001.WERKS, personnel area |
| COSTCENTER | PA0001.KOSTL |
| BOSS | HRP1001, reports to |
| FIRST_DAY | PA0000, hiring |
| LAST_DAY | PA0000, leaving |

## SKILLS

The kinds of Erg a person is trained for: SAP's qualifications.

| Our column | In SAP |
|---|---|
| PERSON | HRP1001.OBJID |
| KIND | HRP1001, qualification |
| SIGNED_OFF | HRP1001.BEGDA |

## RUN_CREW

Who did each step of a run.

| Our column | In SAP |
|---|---|
| RUN | AFRU.AUFNR |
| STEP | AFRU.VORNR |
| PERSON | AFRU.PERNR |

## TIMECARDS

Hours by person, day and kind of time: SAP splits absences and hours worked.

| Our column | In SAP |
|---|---|
| PERSON | PA2001.PERNR and PA2002.PERNR |
| DAY | PA2001.BEGDA and PA2002.BEGDA |
| KIND | PA2001.AWART and PA2002.AWART |
| HOURS | PA2001.STDAZ and PA2002.STDAZ |

## PAYRATES

Private: what a person is paid, and their tax choices, from a day on.

| Our column | In SAP |
|---|---|
| PERSON | PA0008.PERNR |
| FROM_DAY | PA0008.BEGDA |
| PER | PA0008, pay scale |
| RATE | PA0008, basic pay |
| FILING | PA0210, tax form W-4 |
| ALLOWANCES | PA0210, state form |

## PAYRULES

Taxes and insurance on pay: SAP's wage types and tax tables.

| Our column | In SAP |
|---|---|
| RULE | T512W, wage type |
| NAME | T512T.LGTXT |
| PAID_BY | T512W, processing class |
| PER | (ours) |
| RATE | tax tables |
| CEILING | tax tables |
| APPLIES_TO | (ours) |
| ACCOUNT | T030, symbolic account |
| SOURCE | (ours) |

## PAYRUNS

Pay runs, everyone at once: SAP's payroll periods.

| Our column | In SAP |
|---|---|
| PAYRUN | T549Q, period |
| FIRST_DAY | T549Q.BEGDA |
| LAST_DAY | T549Q.ENDDA |
| PAY_DAY | T549S, pay day |

## PAYLINES

Private: the lines of each pay slip. SAP packs payroll results into one cluster, not a plain table.

| Our column | In SAP |
|---|---|
| PAYRUN | PCL2, results |
| PERSON | PCL2, results |
| LINE | (ours) |
| KIND | PCL2, table RT, wage type |
| HOURS | PCL2, table RT |
| AMOUNT | PCL2, table RT |

## EQUIPMENT

The machines and vehicles the shop owns: SAP's fixed assets.

| Our column | In SAP |
|---|---|
| ITEM | ANLA.ANLN1 |
| NAME | ANLA.TXT50 |
| COSTCENTER | ANLZ.KOSTL |
| FROM_DAY | ANLA.AKTIV, capitalized on |
| WORTH | ANLC, acquisition value |
| YEARS | ANLB.NDJAR, useful life |

`(ours)` means SAP has no single plain field for it that we know of.

## Not stored, because it can be worked out

| In SAP | Here |
|---|---|
| RESB.ENMNG, quantity withdrawn | The run's moves of kind USED, added up |
| AFPO.WEMNG, quantity received | The run's moves of kind BUILT, added up |
| MATDOC.MEINS, STPO.MEINS, RESB.MEINS, the unit | The part's own unit |
| AFRU.ARBPL, AFVC.ARBPL, AUFK.WERKS, AFPO.MATNR | Follow the run to its BOM |
| EKBE, purchase history | The moves and the bill lines of that purchase line |
| EKET.WEMNG, quantity received | The purchase line's moves of kind BOUGHT, added up |
| EKPO.NETWR, RBKP.RMWWR, amounts | Quantity x price; the bill's lines added up |
| MATDOC.LIFNR, the supplier | Follow the move to its purchase |
| LIKP and LIPS, the delivery | The order's moves of kind SHIPPED |
| VBFA, document flow | Moves and invoices name their order |
| VBRP, the lines of an invoice | The lines of its order |
| VBAP.NETWR, VBAK.NETWR, VBRK.NETWR, amounts | Quantity x price, added up, and the order's shipping |
| VBAP.WERKS, LIPS.WERKS, the plant on each line | The order's plant |
| VBAK.VTWEG, the channel | Follow the order to its outlet |
| SER01, the delivery and customer of a hull number | Follow the hull to its run, and the run to its order |
| ACDOCA.KUNNR, the customer on a line | Follow the line to its order |
| ACDOCA.LIFNR, the supplier on a line | Follow the line to its purchase or its bill |
| ACDOCA.GJAHR, POPER, BUDAT and BLART, repeated on every line | The entry's day and kind |
| ACDOCA.DRCRK, debit or credit | The sign of the amount |
| ACDOCA.AUGDT, the day a line was cleared | The day of the entry that settled it |
| BUKRS, VKORG and EKORG, the company's codes on other tables | There is one company |
| CSKS.KOSAR, making or office | Whether an Erg belongs to it |
| MATDOC.MJAHR, the year | The year of the move's day |
| MBEW.BKLAS, valuation class | The part's kind |
