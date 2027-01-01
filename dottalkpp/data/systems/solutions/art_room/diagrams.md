# Art room paint: diagrams

Drawn from `solution.yaml` by `solution.py`. Change that file, not this one.
Say which diagram you mean by its anchor, the word that starts with `DIAG-`. It stays the same when the diagram is drawn again.

<a id="DIAG-ARTROOM-DATA"></a>
## What is kept

`DIAG-ARTROOM-DATA` Is everything we must remember here?

```mermaid
flowchart LR
  TEAMS[("<b>Teams</b><br/>Team<br/>Name<br/>May spend")]:::kept
  SHELVES[("<b>Shelves</b><br/>Shelf<br/>Cupboard<br/>Color<br/>Use by<br/>Jars<br/>Price")]:::kept
  SALES[("<b>Sales</b><br/>Sale<br/>Team<br/>Shelf<br/>Jars<br/>Amount<br/>Pay by<br/>State")]:::kept
  SALES ---|"Team"| TEAMS
  SALES ---|"Shelf"| SHELVES
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

<details><summary>For developers</summary>

```mermaid
erDiagram
  TEAMS {
    text4 TEAM PK "Team"
    text30 NAME  "Name"
    money LIMIT  "May spend"
  }
  SHELVES {
    whole SHELF PK "Shelf"
    text10 ROOM  "Cupboard"
    text12 COLOR  "Color"
    date USE_BY  "Use by"
    whole JARS  "Jars"
    money PRICE  "Price"
  }
  SALES {
    whole SALE PK "Sale"
    text4 TEAM FK "Team"
    whole SHELF FK "Shelf"
    whole QTY  "Jars"
    money AMOUNT  "Amount"
    date PAY_BY  "Pay by"
    text6 STATE  "State"
  }
  TEAMS ||--o{ SALES : TEAM
  SHELVES ||--o{ SALES : SHELF
```

</details>

<a id="DIAG-ARTROOM-FLOW"></a>
## How the work goes

`DIAG-ARTROOM-FLOW` Is this how the work goes?

```mermaid
flowchart LR
  subgraph IN["<b>What goes in</b>"]
    F_TAKE(["<b>Take paint</b>"]):::form
    F_CARRY(["<b>Carry jars</b>"]):::form
    F_AGREE(["<b>Teacher agrees</b>"]):::form
    F_LEAVE(["<b>Team leaves</b>"]):::form
    F_NEW_TEAM(["<b>A new team</b>"]):::form
    F_NEW_JARS(["<b>New jars</b>"]):::form
  end
  subgraph KEPT["<b>What is kept</b>"]
    T_TEAMS[("<b>Teams</b>")]:::kept
    T_SHELVES[("<b>Shelves</b>")]:::kept
    T_SALES[("<b>Sales</b>")]:::kept
  end
  subgraph OUT["<b>What comes out</b>"]
    O_STOCK["<b>Paint now</b>"]:::out
    O_TAKEN["<b>Taken</b>"]:::out
  end
  F_TAKE ==>|adds| T_SALES
  F_TAKE ==>|changes| T_SHELVES
  F_CARRY ==>|changes| T_SHELVES
  F_AGREE ==>|changes| T_SALES
  F_LEAVE ==>|removes| T_TEAMS
  F_NEW_TEAM ==>|adds| T_TEAMS
  F_NEW_JARS ==>|adds| T_SHELVES
  T_SHELVES --> O_STOCK
  T_SALES --> O_TAKEN
  T_TEAMS --> O_TAKEN
  T_SHELVES --> O_TAKEN
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

<details><summary>For developers</summary>

```mermaid
flowchart LR
  subgraph IN["<b>What goes in</b>"]
    F_TAKE(["<b>TAKE</b><br/>reads TEAMS"]):::form
    F_CARRY(["<b>CARRY</b>"]):::form
    F_AGREE(["<b>AGREE</b>"]):::form
    F_LEAVE(["<b>LEAVE</b><br/>reads SALES"]):::form
    F_NEW_TEAM(["<b>NEW_TEAM</b>"]):::form
    F_NEW_JARS(["<b>NEW_JARS</b>"]):::form
  end
  subgraph KEPT["<b>What is kept</b>"]
    T_TEAMS[("<b>TEAMS</b>")]:::kept
    T_SHELVES[("<b>SHELVES</b>")]:::kept
    T_SALES[("<b>SALES</b>")]:::kept
  end
  subgraph OUT["<b>What comes out</b>"]
    O_STOCK["<b>STOCK</b>"]:::out
    O_TAKEN["<b>TAKEN</b>"]:::out
  end
  F_TAKE ==>|adds| T_SALES
  F_TAKE ==>|changes| T_SHELVES
  F_CARRY ==>|changes| T_SHELVES
  F_AGREE ==>|changes| T_SALES
  F_LEAVE ==>|removes| T_TEAMS
  F_NEW_TEAM ==>|adds| T_TEAMS
  F_NEW_JARS ==>|adds| T_SHELVES
  T_SHELVES --> O_STOCK
  T_SALES --> O_TAKEN
  T_TEAMS --> O_TAKEN
  T_SHELVES --> O_TAKEN
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-ARTROOM-SCREENS"></a>
## What you see

`DIAG-ARTROOM-SCREENS` Can you find what you need?

```mermaid
flowchart LR
  START(["<b>Art room paint</b>"]):::step
  O_STOCK["<b>Paint now</b><br/>Shelf | Cupboard | Color | Use by |<br/>Jars"]:::out
  O_TAKEN["<b>Taken</b><br/>Sale | Team | Color | Jars | Amount |<br/>Pay by | State"]:::out
  F_TAKE(["<b>Take paint</b><br/>Team, picked from a list<br/>Color, picked from a list<br/>Jars"]):::form
  F_CARRY(["<b>Carry jars</b><br/>From shelf<br/>To shelf<br/>Jars"]):::form
  F_AGREE(["<b>Teacher agrees</b><br/>Sale, picked from a list"]):::form
  F_LEAVE(["<b>Team leaves</b><br/>Team, picked from a list"]):::form
  F_NEW_TEAM(["<b>A new team</b><br/>Team, such as T4<br/>Name<br/>May spend"]):::form
  F_NEW_JARS(["<b>New jars</b><br/>Cupboard<br/>Color<br/>Use by<br/>Jars<br/>Price"]):::form
  START -->|opens on| O_STOCK
  START -->|menu Reports| O_TAKEN
  O_STOCK -->|"button Take it"| F_TAKE
  O_STOCK -->|"button Carried"| F_CARRY
  O_STOCK -->|"button Put them on a shelf"| F_NEW_JARS
  O_STOCK -->|"button Add it"| F_NEW_TEAM
  O_TAKEN -->|"button Agreed"| F_AGREE
  START -->|menu Do| F_LEAVE
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

<details><summary>For developers</summary>

```mermaid
flowchart LR
  START(["<b>Art room paint</b>"]):::step
  O_STOCK["<b>STOCK</b><br/>SHELF | ROOM | COLOR | USE_BY | JARS"]:::out
  O_TAKEN["<b>TAKEN</b><br/>SALE | NAME | COLOR | QTY | AMOUNT |<br/>PAY_BY | STATE"]:::out
  F_TAKE(["<b>TAKE</b><br/>TEAM: choice TEAMS_NOW<br/>COLOR: choice COLORS<br/>QTY: number"]):::form
  F_CARRY(["<b>CARRY</b><br/>FROM_SHELF: number<br/>TO_SHELF: number<br/>QTY: number"]):::form
  F_AGREE(["<b>AGREE</b><br/>SALE: choice WAITING"]):::form
  F_LEAVE(["<b>LEAVE</b><br/>TEAM: choice TEAMS_NOW"]):::form
  F_NEW_TEAM(["<b>NEW_TEAM</b><br/>TEAM: text<br/>NAME: text<br/>LIMIT: number"]):::form
  F_NEW_JARS(["<b>NEW_JARS</b><br/>ROOM: text<br/>COLOR: text<br/>USE_BY: date<br/>JARS: number<br/>PRICE: number"]):::form
  START -->|opens on| O_STOCK
  START -->|menu Reports| O_TAKEN
  O_STOCK -->|"button TAKE"| F_TAKE
  O_STOCK -->|"button CARRY"| F_CARRY
  O_STOCK -->|"button NEW_JARS"| F_NEW_JARS
  O_STOCK -->|"button NEW_TEAM"| F_NEW_TEAM
  O_TAKEN -->|"button AGREE"| F_AGREE
  START -->|menu Do| F_LEAVE
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-ARTROOM-TAKE"></a>
## Take paint

`DIAG-ARTROOM-TAKE` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>Take paint</b><br/>Team<br/>Color<br/>Jars"]):::form
  n2{{"[Jars] more than 0?"}}:::ask
  n3["<b>Refused</b><br/>Take at least one jar"]:::no
  n4["<b>Look up</b><br/>name: Name in Teams<br/>limit: May spend in Teams"]:::step
  n5["<b>Choose</b><br/>shelf: Shelf in Shelves<br/>price: Price in Shelves<br/>room: Cupboard in Shelves<br/>where this Color, Jars at least<br/>[Jars], Use by at least today<br/>the first by Use by"]:::step
  n6["<b>Add up</b><br/>spent: Amount in Sales<br/>where this Team"]:::step
  n7["<b>Work out</b><br/>amount = [Jars] * [price]<br/>after = [spent] + [amount]<br/>pay by = [today] + 14"]:::step
  n8["<b>Decide</b><br/>state: WAITS when [after] more than<br/>[limit], else OK"]:::step
  n9["<b>Keep a new row in Sales</b><br/>Sale = the next number<br/>Team<br/>Shelf = [shelf]<br/>Jars<br/>Amount = [amount]<br/>Pay by = [pay by]<br/>State = [state]"]:::kept
  n10["<b>Change Shelves</b><br/>Jars = Jars - [Jars]<br/>where Shelf = [shelf]"]:::kept
  n11(["<b>Done</b><br/>[name]: [Jars] [Color] from [room],<br/>[amount]. [state]"]):::out
  n1 --> n2
  n2 -->|no| n3
  n2 -->|yes| n4
  n4 --> n5
  n5 --> n6
  n6 --> n7
  n7 --> n8
  n8 --> n9
  n9 --> n10
  n10 --> n11
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

<details><summary>For developers</summary>

```mermaid
flowchart TB
  n1(["<b>TAKE</b><br/>TEAM: text<br/>COLOR: text<br/>QTY: whole"]):::form
  n2{{"{QTY} more than 0?"}}:::ask
  n3["<b>Refused</b><br/>Take at least one jar"]:::no
  n4["<b>Look up</b><br/>name: NAME in TEAMS<br/>limit: LIMIT in TEAMS"]:::step
  n5["<b>Choose</b><br/>shelf: SHELF in SHELVES<br/>price: PRICE in SHELVES<br/>room: ROOM in SHELVES<br/>where COLOR = {COLOR}, JARS at least<br/>{QTY}, USE_BY at least today<br/>the first by USE_BY"]:::step
  n6["<b>Add up</b><br/>spent: AMOUNT in SALES<br/>where TEAM = {TEAM}"]:::step
  n7["<b>Work out</b><br/>amount = {QTY} * {price}<br/>after = {spent} + {amount}<br/>pay by = {today} + 14"]:::step
  n8["<b>Decide</b><br/>state: WAITS when {after} more than<br/>{limit}, else OK"]:::step
  n9["<b>Keep a new row in SALES</b><br/>SALE = the next number<br/>TEAM = {TEAM}<br/>SHELF = {shelf}<br/>QTY = {QTY}<br/>AMOUNT = {amount}<br/>PAY_BY = {pay_by}<br/>STATE = {state}"]:::kept
  n10["<b>Change SHELVES</b><br/>JARS = JARS - {QTY}<br/>where SHELF = {shelf}"]:::kept
  n11(["<b>Done</b><br/>{name}: {QTY} {COLOR} from {room},<br/>{amount}. {state}"]):::out
  n1 --> n2
  n2 -->|no| n3
  n2 -->|yes| n4
  n4 --> n5
  n5 --> n6
  n6 --> n7
  n7 --> n8
  n8 --> n9
  n9 --> n10
  n10 --> n11
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-ARTROOM-CARRY"></a>
## Carry jars

`DIAG-ARTROOM-CARRY` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>Carry jars</b><br/>From shelf<br/>To shelf<br/>Jars"]):::form
  n2["<b>Look up</b><br/>color: Color in Shelves<br/>where Shelf = [From shelf]"]:::step
  n3["<b>Look up</b><br/>other: Color in Shelves<br/>where Shelf = [To shelf]"]:::step
  n4{{"[color] is [other]?"}}:::ask
  n5["<b>Refused</b><br/>That shelf holds [other], not [color]"]:::no
  n6{{"Is there enough to take, in Shelves?"}}:::ask
  n7["<b>Refused</b><br/>There are not that many jars"]:::no
  n8["<b>Move in Shelves</b><br/>Jars: [Jars] from Shelf = [From shelf]<br/>to Shelf = [To shelf]"]:::kept
  n9(["<b>Done</b><br/>[Jars] [color] carried"]):::out
  n1 --> n2
  n2 --> n3
  n3 --> n4
  n4 -->|no| n5
  n4 -->|yes| n6
  n6 -->|no| n7
  n6 -->|yes| n8
  n8 --> n9
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

<details><summary>For developers</summary>

```mermaid
flowchart TB
  n1(["<b>CARRY</b><br/>FROM_SHELF: whole<br/>TO_SHELF: whole<br/>QTY: whole"]):::form
  n2["<b>Look up</b><br/>color: COLOR in SHELVES<br/>where SHELF = {FROM_SHELF}"]:::step
  n3["<b>Look up</b><br/>other: COLOR in SHELVES<br/>where SHELF = {TO_SHELF}"]:::step
  n4{{"{color} is {other}?"}}:::ask
  n5["<b>Refused</b><br/>That shelf holds {other}, not {color}"]:::no
  n6{{"Is there enough to take, in SHELVES?"}}:::ask
  n7["<b>Refused</b><br/>There are not that many jars"]:::no
  n8["<b>Move in SHELVES</b><br/>JARS: {QTY} from SHELF = {FROM_SHELF}<br/>to SHELF = {TO_SHELF}"]:::kept
  n9(["<b>Done</b><br/>{QTY} {color} carried"]):::out
  n1 --> n2
  n2 --> n3
  n3 --> n4
  n4 -->|no| n5
  n4 -->|yes| n6
  n6 -->|no| n7
  n6 -->|yes| n8
  n8 --> n9
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-ARTROOM-AGREE"></a>
## Teacher agrees

`DIAG-ARTROOM-AGREE` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>Teacher agrees</b><br/>Sale"]):::form
  n2{{"Some in Sales with this Sale, State =<br/>WAITS?"}}:::ask
  n3["<b>Refused</b><br/>That sale does not wait"]:::no
  n4["<b>Change Sales</b><br/>State = OK"]:::kept
  n5(["<b>Done</b><br/>Sale [Sale] is agreed"]):::out
  n1 --> n2
  n2 -->|no| n3
  n2 -->|yes| n4
  n4 --> n5
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

<details><summary>For developers</summary>

```mermaid
flowchart TB
  n1(["<b>AGREE</b><br/>SALE: whole"]):::form
  n2{{"Some in SALES with SALE = {SALE},<br/>STATE = WAITS?"}}:::ask
  n3["<b>Refused</b><br/>That sale does not wait"]:::no
  n4["<b>Change SALES</b><br/>STATE = OK"]:::kept
  n5(["<b>Done</b><br/>Sale {SALE} is agreed"]):::out
  n1 --> n2
  n2 -->|no| n3
  n2 -->|yes| n4
  n4 --> n5
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-ARTROOM-LEAVE"></a>
## Team leaves

`DIAG-ARTROOM-LEAVE` Is this what must happen?

```mermaid
flowchart TB
  n1(["<b>Team leaves</b><br/>Team"]):::form
  n2["<b>Look up</b><br/>name: Name in Teams"]:::step
  n3["<b>Take a row away from Teams</b>"]:::kept
  n4(["<b>Done</b><br/>[name] is off the list"]):::out
  n1 --> n2
  n2 --> n3
  n3 --> n4
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

<details><summary>For developers</summary>

```mermaid
flowchart TB
  n1(["<b>LEAVE</b><br/>TEAM: text"]):::form
  n2["<b>Look up</b><br/>name: NAME in TEAMS"]:::step
  n3["<b>Take a row away from TEAMS</b>"]:::kept
  n4(["<b>Done</b><br/>{name} is off the list"]):::out
  n1 --> n2
  n2 --> n3
  n3 --> n4
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-ARTROOM-NEW_TEAM"></a>
## A new team

`DIAG-ARTROOM-NEW_TEAM` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>A new team</b><br/>Team, such as T4<br/>Name<br/>May spend"]):::form
  n2{{"[May spend] at least 0?"}}:::ask
  n3["<b>Refused</b><br/>A limit cannot be below 0"]:::no
  n4["<b>Keep a new row in Teams</b><br/>Team = [Team, such as T4]<br/>Name<br/>May spend"]:::kept
  n5(["<b>Done</b><br/>[Name] may spend [May spend]"]):::out
  n1 --> n2
  n2 -->|no| n3
  n2 -->|yes| n4
  n4 --> n5
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

<details><summary>For developers</summary>

```mermaid
flowchart TB
  n1(["<b>NEW_TEAM</b><br/>TEAM: text<br/>NAME: text<br/>LIMIT: money"]):::form
  n2{{"{LIMIT} at least 0?"}}:::ask
  n3["<b>Refused</b><br/>A limit cannot be below 0"]:::no
  n4["<b>Keep a new row in TEAMS</b><br/>TEAM = {TEAM}<br/>NAME = {NAME}<br/>LIMIT = {LIMIT}"]:::kept
  n5(["<b>Done</b><br/>{NAME} may spend {LIMIT}"]):::out
  n1 --> n2
  n2 -->|no| n3
  n2 -->|yes| n4
  n4 --> n5
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-ARTROOM-NEW_JARS"></a>
## New jars

`DIAG-ARTROOM-NEW_JARS` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>New jars</b><br/>Cupboard<br/>Color<br/>Use by<br/>Jars<br/>Price"]):::form
  n2{{"[Jars] more than 0?"}}:::ask
  n3["<b>Refused</b><br/>Put in at least one jar"]:::no
  n4{{"[Price] at least 0?"}}:::ask
  n5["<b>Refused</b><br/>A price cannot be below 0"]:::no
  n6["<b>Keep a new row in Shelves</b><br/>Shelf = the next number<br/>Cupboard<br/>Color<br/>Use by<br/>Jars<br/>Price"]:::kept
  n7(["<b>Done</b><br/>[Jars] [Color] on shelf [the new<br/>number]"]):::out
  n1 --> n2
  n2 -->|no| n3
  n2 -->|yes| n4
  n4 -->|no| n5
  n4 -->|yes| n6
  n6 --> n7
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

<details><summary>For developers</summary>

```mermaid
flowchart TB
  n1(["<b>NEW_JARS</b><br/>ROOM: text<br/>COLOR: text<br/>USE_BY: date<br/>JARS: whole<br/>PRICE: money"]):::form
  n2{{"{JARS} more than 0?"}}:::ask
  n3["<b>Refused</b><br/>Put in at least one jar"]:::no
  n4{{"{PRICE} at least 0?"}}:::ask
  n5["<b>Refused</b><br/>A price cannot be below 0"]:::no
  n6["<b>Keep a new row in SHELVES</b><br/>SHELF = the next number<br/>ROOM = {ROOM}<br/>COLOR = {COLOR}<br/>USE_BY = {USE_BY}<br/>JARS = {JARS}<br/>PRICE = {PRICE}"]:::kept
  n7(["<b>Done</b><br/>{JARS} {COLOR} on shelf {new<br/>SHELVES.SHELF}"]):::out
  n1 --> n2
  n2 -->|no| n3
  n2 -->|yes| n4
  n4 -->|no| n5
  n4 -->|yes| n6
  n6 --> n7
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>
