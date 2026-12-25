# Our names and SAP's

Written by `scripts/orf_sap_map.py`. Do not edit by hand. Status: review-needed.

Not affiliated with or endorsed by SAP SE. SAP and S/4HANA are trademarks of SAP SE.

Oregon Rain Forest stores its data under plain names, one area at a time. If you know SAP, or will work with it,
this page says where each thing lives there. Production has moved. The other tables still have SAP's names.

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

`(ours)` means SAP has no single plain field for it that we know of.

## Not stored, because it can be worked out

| In SAP | Here |
|---|---|
| RESB.ENMNG, quantity withdrawn | Sum of the run's stock movements of type 261 |
| AFPO.WEMNG, quantity received | Sum of the run's stock movements of type 101 |
| STPO.MEINS, RESB.MEINS, the unit | The part's own unit |
| AFRU.ARBPL, AFVC.ARBPL, AUFK.WERKS, AFPO.MATNR | Follow the run to its BOM |
