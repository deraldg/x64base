# Seed club: diagrams

Drawn from `solution.yaml` by `solution.py`. Change that file, not this one.
Say which diagram you mean by its anchor, the word that starts with `DIAG-`. It stays the same when the diagram is drawn again.

<a id="DIAG-SEEDCLUB-DATA"></a>
## What is kept

`DIAG-SEEDCLUB-DATA` Is everything we must remember here?

```mermaid
flowchart LR
  SEEDS[("<b>Seeds</b><br/>Seed<br/>Name<br/>Price")]:::kept
  BAGS[("<b>Bags</b><br/>Bag<br/>Seed<br/>Use by<br/>Packets")]:::kept
  ORDERS[("<b>Orders</b><br/>Order<br/>Member<br/>Sent, may be empty<br/>Amount, may be empty")]:::kept
  LINES[("<b>Lines</b><br/>Line<br/>Order<br/>Seed<br/>Packets")]:::kept
  PARCELS[("<b>Parcels</b><br/>Number<br/>Line<br/>Bag<br/>Packets")]:::kept
  BAGS ---|"Seed"| SEEDS
  LINES ---|"Order"| ORDERS
  LINES ---|"Seed"| SEEDS
  PARCELS ---|"Line"| LINES
  PARCELS ---|"Bag"| BAGS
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
  SEEDS {
    text4 SEED PK "Seed"
    text30 NAME  "Name"
    money PRICE  "Price"
  }
  BAGS {
    whole BAG PK "Bag"
    text4 SEED FK "Seed"
    date USE_BY  "Use by"
    whole PACKETS  "Packets"
  }
  SEEDS ||--o{ BAGS : SEED
  ORDERS {
    whole ORDER_NO PK "Order"
    text30 MEMBER  "Member"
    date SENT  "Sent, may be empty"
    money AMOUNT  "Amount, may be empty"
  }
  LINES {
    whole LINE PK "Line"
    whole ORDER_NO FK "Order"
    text4 SEED FK "Seed"
    whole QTY  "Packets"
  }
  ORDERS ||--o{ LINES : ORDER_NO
  SEEDS ||--o{ LINES : SEED
  PARCELS {
    whole PARCEL PK "Number"
    whole LINE FK "Line"
    whole BAG FK "Bag"
    whole QTY  "Packets"
  }
  LINES ||--o{ PARCELS : LINE
  BAGS ||--o{ PARCELS : BAG
```

</details>

<a id="DIAG-SEEDCLUB-FLOW"></a>
## How the work goes

`DIAG-SEEDCLUB-FLOW` Is this how the work goes?

```mermaid
flowchart LR
  subgraph IN["<b>What goes in</b>"]
    F_ASK(["<b>New order</b>"]):::form
    F_ADD(["<b>Add a line</b>"]):::form
    F_SEND(["<b>Send an order</b>"]):::form
    F_NEW_SEED(["<b>A new kind of seed</b>"]):::form
    F_NEW_BAG(["<b>A new bag</b>"]):::form
  end
  subgraph KEPT["<b>What is kept</b>"]
    T_SEEDS[("<b>Seeds</b>")]:::kept
    T_BAGS[("<b>Bags</b>")]:::kept
    T_ORDERS[("<b>Orders</b>")]:::kept
    T_LINES[("<b>Lines</b>")]:::kept
    T_PARCELS[("<b>Parcels</b>")]:::kept
  end
  subgraph OUT["<b>What comes out</b>"]
    O_OPEN["<b>Orders</b>"]:::out
    O_LEFT_OVER["<b>Packets left</b><br/>with Seeds"]:::out
    O_FROM_BAG["<b>Which bag it came from</b>"]:::out
  end
  F_ASK ==>|adds| T_ORDERS
  F_ASK ==>|adds| T_LINES
  F_ADD ==>|adds| T_LINES
  F_SEND ==>|changes| T_ORDERS
  F_SEND ==>|changes| T_BAGS
  F_SEND ==>|adds| T_PARCELS
  F_NEW_SEED ==>|adds| T_SEEDS
  F_NEW_BAG ==>|adds| T_BAGS
  T_ORDERS --> O_OPEN
  T_LINES --> O_OPEN
  T_BAGS --> O_LEFT_OVER
  T_PARCELS --> O_FROM_BAG
  T_LINES --> O_FROM_BAG
  T_ORDERS --> O_FROM_BAG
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
    F_ASK(["<b>ASK</b><br/>reads SEEDS"]):::form
    F_ADD(["<b>ADD</b><br/>reads ORDERS, SEEDS"]):::form
    F_SEND(["<b>SEND</b><br/>reads LINES, SEEDS"]):::form
    F_NEW_SEED(["<b>NEW_SEED</b>"]):::form
    F_NEW_BAG(["<b>NEW_BAG</b><br/>reads SEEDS"]):::form
  end
  subgraph KEPT["<b>What is kept</b>"]
    T_SEEDS[("<b>SEEDS</b>")]:::kept
    T_BAGS[("<b>BAGS</b>")]:::kept
    T_ORDERS[("<b>ORDERS</b>")]:::kept
    T_LINES[("<b>LINES</b>")]:::kept
    T_PARCELS[("<b>PARCELS</b>")]:::kept
  end
  subgraph OUT["<b>What comes out</b>"]
    O_OPEN["<b>OPEN</b>"]:::out
    O_LEFT_OVER["<b>LEFT_OVER</b><br/>with SEEDS"]:::out
    O_FROM_BAG["<b>FROM_BAG</b>"]:::out
  end
  F_ASK ==>|adds| T_ORDERS
  F_ASK ==>|adds| T_LINES
  F_ADD ==>|adds| T_LINES
  F_SEND ==>|changes| T_ORDERS
  F_SEND ==>|changes| T_BAGS
  F_SEND ==>|adds| T_PARCELS
  F_NEW_SEED ==>|adds| T_SEEDS
  F_NEW_BAG ==>|adds| T_BAGS
  T_ORDERS --> O_OPEN
  T_LINES --> O_OPEN
  T_BAGS --> O_LEFT_OVER
  T_PARCELS --> O_FROM_BAG
  T_LINES --> O_FROM_BAG
  T_ORDERS --> O_FROM_BAG
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-SEEDCLUB-SCREENS"></a>
## What you see

`DIAG-SEEDCLUB-SCREENS` Can you find what you need?

```mermaid
flowchart LR
  START(["<b>Seed club</b>"]):::step
  O_OPEN["<b>Orders</b><br/>Order | Member | Lines | Sent | Amount"]:::out
  O_LEFT_OVER["<b>Packets left</b><br/>Bag | Seed | Use by | Packets"]:::out
  O_FROM_BAG["<b>Which bag it came from</b><br/>Number | Member | Seed | Bag | Packets"]:::out
  F_ASK(["<b>New order</b><br/>Member<br/>Seed, picked from a list<br/>Packets"]):::form
  F_ADD(["<b>Add a line</b><br/>Order, picked from a list<br/>Seed, picked from a list<br/>Packets"]):::form
  F_SEND(["<b>Send an order</b><br/>Order, picked from a list"]):::form
  F_NEW_SEED(["<b>A new kind of seed</b><br/>Seed, such as CORN<br/>Name<br/>Price of a packet"]):::form
  F_NEW_BAG(["<b>A new bag</b><br/>Seed, picked from a list<br/>Use by<br/>Packets"]):::form
  START -->|opens on| O_OPEN
  START -->|menu Reports| O_LEFT_OVER
  START -->|menu Reports| O_FROM_BAG
  O_OPEN -->|"button Write it down"| F_ASK
  O_OPEN -->|"button Add it"| F_ADD
  O_OPEN -->|"button Send it"| F_SEND
  O_LEFT_OVER -->|"button Add it"| F_NEW_BAG
  O_LEFT_OVER -->|"button Add it"| F_NEW_SEED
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
  START(["<b>Seed club</b>"]):::step
  O_OPEN["<b>OPEN</b><br/>ORDER_NO | MEMBER | LINES | SENT |<br/>AMOUNT"]:::out
  O_LEFT_OVER["<b>LEFT_OVER</b><br/>BAG | NAME | USE_BY | PACKETS"]:::out
  O_FROM_BAG["<b>FROM_BAG</b><br/>PARCEL | MEMBER | SEED | BAG | QTY"]:::out
  F_ASK(["<b>ASK</b><br/>MEMBER: text<br/>SEED: choice ALL_SEEDS<br/>QTY: number"]):::form
  F_ADD(["<b>ADD</b><br/>ORDER_NO: choice WAITING<br/>SEED: choice ALL_SEEDS<br/>QTY: number"]):::form
  F_SEND(["<b>SEND</b><br/>ORDER_NO: choice WAITING"]):::form
  F_NEW_SEED(["<b>NEW_SEED</b><br/>SEED: text<br/>NAME: text<br/>PRICE: number"]):::form
  F_NEW_BAG(["<b>NEW_BAG</b><br/>SEED: choice ALL_SEEDS<br/>USE_BY: date<br/>PACKETS: number"]):::form
  START -->|opens on| O_OPEN
  START -->|menu Reports| O_LEFT_OVER
  START -->|menu Reports| O_FROM_BAG
  O_OPEN -->|"button ASK"| F_ASK
  O_OPEN -->|"button ADD"| F_ADD
  O_OPEN -->|"button SEND"| F_SEND
  O_LEFT_OVER -->|"button NEW_BAG"| F_NEW_BAG
  O_LEFT_OVER -->|"button NEW_SEED"| F_NEW_SEED
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-SEEDCLUB-ASK"></a>
## New order

`DIAG-SEEDCLUB-ASK` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>New order</b><br/>Member<br/>Seed<br/>Packets"]):::form
  n2{{"[Packets] more than 0?"}}:::ask
  n3["<b>Refused</b><br/>Ask for at least one packet"]:::no
  n4["<b>Keep a new row in Orders</b><br/>Order = the next number<br/>Member"]:::kept
  n5["<b>Keep a new row in Lines</b><br/>Line = the next number<br/>Order = [the new number]<br/>Seed<br/>Packets"]:::kept
  n6(["<b>Done</b><br/>Order [the new number] for [Member]"]):::out
  n1 --> n2
  n2 -->|no| n3
  n2 -->|yes| n4
  n4 --> n5
  n5 --> n6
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
  n1(["<b>ASK</b><br/>MEMBER: text<br/>SEED: text<br/>QTY: whole"]):::form
  n2{{"{QTY} more than 0?"}}:::ask
  n3["<b>Refused</b><br/>Ask for at least one packet"]:::no
  n4["<b>Keep a new row in ORDERS</b><br/>ORDER_NO = the next number<br/>MEMBER = {MEMBER}"]:::kept
  n5["<b>Keep a new row in LINES</b><br/>LINE = the next number<br/>ORDER_NO = {new ORDERS.ORDER_NO}<br/>SEED = {SEED}<br/>QTY = {QTY}"]:::kept
  n6(["<b>Done</b><br/>Order {new ORDERS.ORDER_NO} for<br/>{MEMBER}"]):::out
  n1 --> n2
  n2 -->|no| n3
  n2 -->|yes| n4
  n4 --> n5
  n5 --> n6
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-SEEDCLUB-ADD"></a>
## Add a line

`DIAG-SEEDCLUB-ADD` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>Add a line</b><br/>Order<br/>Seed<br/>Packets"]):::form
  n2{{"[Packets] more than 0?"}}:::ask
  n3["<b>Refused</b><br/>Ask for at least one packet"]:::no
  n4{{"Some in Orders with this Order, Sent<br/>empty?"}}:::ask
  n5["<b>Refused</b><br/>That order is already sent"]:::no
  n6["<b>Keep a new row in Lines</b><br/>Line = the next number<br/>Order<br/>Seed<br/>Packets"]:::kept
  n7(["<b>Done</b><br/>Order [Order] also asks for [Packets]<br/>[Seed]"]):::out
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
  n1(["<b>ADD</b><br/>ORDER_NO: whole<br/>SEED: text<br/>QTY: whole"]):::form
  n2{{"{QTY} more than 0?"}}:::ask
  n3["<b>Refused</b><br/>Ask for at least one packet"]:::no
  n4{{"Some in ORDERS with ORDER_NO =<br/>{ORDER_NO}, SENT empty?"}}:::ask
  n5["<b>Refused</b><br/>That order is already sent"]:::no
  n6["<b>Keep a new row in LINES</b><br/>LINE = the next number<br/>ORDER_NO = {ORDER_NO}<br/>SEED = {SEED}<br/>QTY = {QTY}"]:::kept
  n7(["<b>Done</b><br/>Order {ORDER_NO} also asks for {QTY}<br/>{SEED}"]):::out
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

<a id="DIAG-SEEDCLUB-SEND"></a>
## Send an order

`DIAG-SEEDCLUB-SEND` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>Send an order</b><br/>Order"]):::form
  n2["<b>Look up</b><br/>member: Member in Orders<br/>sent: Sent in Orders"]:::step
  n3{{"[sent] is empty?"}}:::ask
  n4["<b>Refused</b><br/>That order is already sent"]:::no
  n5["<b>Change Orders</b><br/>Sent = today<br/>Amount = 0"]:::kept
  n6{{"Are there such rows in Lines?"}}:::ask
  n7["<b>Refused</b><br/>Order [Order] has no lines"]:::no
  subgraph g8["<b>For each row</b>"]
  n9["<b>Lines</b><br/>with this Order"]:::step
  n10["<b>Look up</b><br/>name: Name in Seeds<br/>price: Price in Seeds<br/>where Seed = [seed]"]:::step
  n11{{"Do these rows of Bags together have<br/>[qty]?"}}:::ask
  n12["<b>Refused</b><br/>There are fewer than [qty] packets of<br/>[name] left, so nothing is sent"]:::no
  subgraph g13["<b>For each row</b>"]
  n14["<b>Bags</b><br/>spread [qty] over their Packets<br/>with Seed = [seed], Use by at least<br/>today, Packets more than 0<br/>first by Use by"]:::step
  n15["<b>Change Bags</b><br/>Packets = Packets - [part]<br/>where Bag = [bag]"]:::kept
  n16["<b>Keep a new row in Parcels</b><br/>Number = the next number<br/>Line = [line]<br/>Bag = [bag]<br/>Packets = [part]"]:::kept
  end
  n17["<b>Change Orders</b><br/>Amount = Amount + [qty] * [price]"]:::kept
  end
  n18["<b>Look up</b><br/>amount: Amount in Orders"]:::step
  n19(["<b>Done</b><br/>Order [Order] is sent to [member]:<br/>[amount]"]):::out
  n1 --> n2
  n2 --> n3
  n3 -->|no| n4
  n3 -->|yes| n5
  n5 --> n6
  n6 -->|no| n7
  n6 -->|yes| n9
  n9 --> n10
  n10 --> n11
  n11 -->|no| n12
  n11 -->|yes| n14
  n14 --> n15
  n15 --> n16
  n16 -.->|next row| n14
  n16 -->|no more| n17
  n17 -.->|next row| n9
  n17 -->|no more| n18
  n18 --> n19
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
  n1(["<b>SEND</b><br/>ORDER_NO: whole"]):::form
  n2["<b>Look up</b><br/>member: MEMBER in ORDERS<br/>sent: SENT in ORDERS"]:::step
  n3{{"{sent} is empty?"}}:::ask
  n4["<b>Refused</b><br/>That order is already sent"]:::no
  n5["<b>Change ORDERS</b><br/>SENT = today<br/>AMOUNT = 0"]:::kept
  n6{{"Are there such rows in LINES?"}}:::ask
  n7["<b>Refused</b><br/>Order {ORDER_NO} has no lines"]:::no
  subgraph g8["<b>For each row</b>"]
  n9["<b>LINES</b><br/>with ORDER_NO = {ORDER_NO}"]:::step
  n10["<b>Look up</b><br/>name: NAME in SEEDS<br/>price: PRICE in SEEDS<br/>where SEED = {seed}"]:::step
  n11{{"Do these rows of BAGS together have<br/>{qty}?"}}:::ask
  n12["<b>Refused</b><br/>There are fewer than {qty} packets of<br/>{name} left, so nothing is sent"]:::no
  subgraph g13["<b>For each row</b>"]
  n14["<b>BAGS</b><br/>spread {qty} over their PACKETS<br/>with SEED = {seed}, USE_BY at least<br/>today, PACKETS more than 0<br/>first by USE_BY"]:::step
  n15["<b>Change BAGS</b><br/>PACKETS = PACKETS - {part}<br/>where BAG = {bag}"]:::kept
  n16["<b>Keep a new row in PARCELS</b><br/>PARCEL = the next number<br/>LINE = {line}<br/>BAG = {bag}<br/>QTY = {part}"]:::kept
  end
  n17["<b>Change ORDERS</b><br/>AMOUNT = AMOUNT + {qty} * {price}"]:::kept
  end
  n18["<b>Look up</b><br/>amount: AMOUNT in ORDERS"]:::step
  n19(["<b>Done</b><br/>Order {ORDER_NO} is sent to {member}:<br/>{amount}"]):::out
  n1 --> n2
  n2 --> n3
  n3 -->|no| n4
  n3 -->|yes| n5
  n5 --> n6
  n6 -->|no| n7
  n6 -->|yes| n9
  n9 --> n10
  n10 --> n11
  n11 -->|no| n12
  n11 -->|yes| n14
  n14 --> n15
  n15 --> n16
  n16 -.->|next row| n14
  n16 -->|no more| n17
  n17 -.->|next row| n9
  n17 -->|no more| n18
  n18 --> n19
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-SEEDCLUB-NEW_SEED"></a>
## A new kind of seed

`DIAG-SEEDCLUB-NEW_SEED` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>A new kind of seed</b><br/>Seed, such as CORN<br/>Name<br/>Price of a packet"]):::form
  n2{{"[Price of a packet] at least 0?"}}:::ask
  n3["<b>Refused</b><br/>A price cannot be below 0"]:::no
  n4["<b>Keep a new row in Seeds</b><br/>Seed = [Seed, such as CORN]<br/>Name<br/>Price = [Price of a packet]"]:::kept
  n5(["<b>Done</b><br/>[Name] can be ordered, when there is a<br/>bag of it"]):::out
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
  n1(["<b>NEW_SEED</b><br/>SEED: text<br/>NAME: text<br/>PRICE: money"]):::form
  n2{{"{PRICE} at least 0?"}}:::ask
  n3["<b>Refused</b><br/>A price cannot be below 0"]:::no
  n4["<b>Keep a new row in SEEDS</b><br/>SEED = {SEED}<br/>NAME = {NAME}<br/>PRICE = {PRICE}"]:::kept
  n5(["<b>Done</b><br/>{NAME} can be ordered, when there is a<br/>bag of it"]):::out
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

<a id="DIAG-SEEDCLUB-NEW_BAG"></a>
## A new bag

`DIAG-SEEDCLUB-NEW_BAG` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>A new bag</b><br/>Seed<br/>Use by<br/>Packets"]):::form
  n2{{"[Packets] more than 0?"}}:::ask
  n3["<b>Refused</b><br/>An empty bag is no help"]:::no
  n4["<b>Keep a new row in Bags</b><br/>Bag = the next number<br/>Seed<br/>Use by<br/>Packets"]:::kept
  n5(["<b>Done</b><br/>Bag [the new number] has [Packets]<br/>packets of [Seed]"]):::out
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
  n1(["<b>NEW_BAG</b><br/>SEED: text<br/>USE_BY: date<br/>PACKETS: whole"]):::form
  n2{{"{PACKETS} more than 0?"}}:::ask
  n3["<b>Refused</b><br/>An empty bag is no help"]:::no
  n4["<b>Keep a new row in BAGS</b><br/>BAG = the next number<br/>SEED = {SEED}<br/>USE_BY = {USE_BY}<br/>PACKETS = {PACKETS}"]:::kept
  n5(["<b>Done</b><br/>Bag {new BAGS.BAG} has {PACKETS}<br/>packets of {SEED}"]):::out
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
