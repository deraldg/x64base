# Our names and SAP's

Written by `scripts/orf_sap_map.py`. Do not edit by hand. Status: review-needed.

Not affiliated with or endorsed by SAP SE. SAP and S/4HANA are trademarks of SAP SE.

Oregon Rain Forest stores its data under plain names, one area at a time. If you know SAP, or will work with it,
this page says where each thing lives there. Production, parts and stock have moved. People and pay, and equipment, started under our names.
The other tables still have SAP's names. SAP's names from PEOPLE down are from general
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
| SOURCE | MARC.BESKZ and MARC.SOBSL |
| BUY_DAYS | MARC.PLIFZ |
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
| DELIVERY | MATDOC.VBELN_IM |
| DELIV_LINE | MATDOC.VBELP_IM |
| SUPPLIER | MATDOC.LIFNR |
| CUSTOMER | MATDOC.KUNNR |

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
| MATDOC.MJAHR, the year | The year of the move's day |
| MBEW.BKLAS, valuation class | The part's kind |
