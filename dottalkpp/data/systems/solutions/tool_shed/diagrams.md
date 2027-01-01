# Tool shed: diagrams

Drawn from `solution.yaml` by `solution.py`. Change that file, not this one.
Say which diagram you mean by its anchor, the word that starts with `DIAG-`. It stays the same when the diagram is drawn again.

<a id="DIAG-TOOLSHED-DATA"></a>
## What is kept

`DIAG-TOOLSHED-DATA` Is everything we must remember here?

```mermaid
flowchart LR
  TOOLS[("<b>Tools</b><br/>Number<br/>Tool")]:::kept
  NEIGHBORS[("<b>Neighbors</b><br/>Number<br/>Name")]:::kept
  LOANS[("<b>Loans</b><br/>Loan<br/>Tool<br/>Neighbor<br/>Lent<br/>Back, may be empty")]:::kept
  WAITING[("<b>Waiting</b><br/>Number<br/>Tool<br/>Neighbor<br/>Set aside, may be empty")]:::kept
  LOANS ---|"Tool"| TOOLS
  LOANS ---|"Neighbor"| NEIGHBORS
  TOOLS ---|"Tool"| WAITING
  NEIGHBORS ---|"Neighbor"| WAITING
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
  TOOLS {
    text4 TOOL PK "Number"
    text30 NAME  "Tool"
  }
  NEIGHBORS {
    text4 NEIGHBOR PK "Number"
    text30 NAME  "Name"
  }
  LOANS {
    whole LOAN PK "Loan"
    text4 TOOL FK "Tool"
    text4 NEIGHBOR FK "Neighbor"
    date LENT  "Lent"
    date BACK  "Back, may be empty"
  }
  TOOLS ||--o{ LOANS : TOOL
  NEIGHBORS ||--o{ LOANS : NEIGHBOR
  WAITING {
    whole WAIT PK "Number"
    text4 TOOL FK "Tool"
    text4 NEIGHBOR FK "Neighbor"
    date HELD  "Set aside, may be empty"
  }
  TOOLS ||--o{ WAITING : TOOL
  NEIGHBORS ||--o{ WAITING : NEIGHBOR
```

</details>

<a id="DIAG-TOOLSHED-FLOW"></a>
## How the work goes

`DIAG-TOOLSHED-FLOW` Is this how the work goes?

```mermaid
flowchart LR
  subgraph IN["<b>What goes in</b>"]
    F_BORROW(["<b>Borrow a tool</b>"]):::form
    F_RETURN(["<b>Tool came back</b>"]):::form
    F_NEW_TOOL(["<b>A new tool</b>"]):::form
    F_NEW_PERSON(["<b>A new neighbor</b>"]):::form
  end
  subgraph KEPT["<b>What is kept</b>"]
    T_TOOLS[("<b>Tools</b>")]:::kept
    T_NEIGHBORS[("<b>Neighbors</b>")]:::kept
    T_LOANS[("<b>Loans</b>")]:::kept
    T_WAITING[("<b>Waiting</b>")]:::kept
  end
  subgraph OUT["<b>What comes out</b>"]
    O_OUT["<b>Out now</b><br/>with Tools, Neighbors"]:::out
    O_LIST["<b>Who waits</b><br/>with Tools, Neighbors"]:::out
  end
  F_BORROW ==>|adds, removes| T_WAITING
  F_BORROW ==>|adds| T_LOANS
  F_RETURN ==>|changes| T_LOANS
  F_RETURN ==>|changes| T_WAITING
  F_NEW_TOOL ==>|adds| T_TOOLS
  F_NEW_PERSON ==>|adds| T_NEIGHBORS
  T_LOANS --> O_OUT
  T_WAITING --> O_LIST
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
    F_BORROW(["<b>BORROW</b><br/>reads TOOLS, NEIGHBORS"]):::form
    F_RETURN(["<b>RETURN</b><br/>reads TOOLS, NEIGHBORS"]):::form
    F_NEW_TOOL(["<b>NEW_TOOL</b>"]):::form
    F_NEW_PERSON(["<b>NEW_PERSON</b>"]):::form
  end
  subgraph KEPT["<b>What is kept</b>"]
    T_TOOLS[("<b>TOOLS</b>")]:::kept
    T_NEIGHBORS[("<b>NEIGHBORS</b>")]:::kept
    T_LOANS[("<b>LOANS</b>")]:::kept
    T_WAITING[("<b>WAITING</b>")]:::kept
  end
  subgraph OUT["<b>What comes out</b>"]
    O_OUT["<b>OUT</b><br/>with TOOLS, NEIGHBORS"]:::out
    O_LIST["<b>LIST</b><br/>with TOOLS, NEIGHBORS"]:::out
  end
  F_BORROW ==>|adds, removes| T_WAITING
  F_BORROW ==>|adds| T_LOANS
  F_RETURN ==>|changes| T_LOANS
  F_RETURN ==>|changes| T_WAITING
  F_NEW_TOOL ==>|adds| T_TOOLS
  F_NEW_PERSON ==>|adds| T_NEIGHBORS
  T_LOANS --> O_OUT
  T_WAITING --> O_LIST
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-TOOLSHED-SCREENS"></a>
## What you see

`DIAG-TOOLSHED-SCREENS` Can you find what you need?

```mermaid
flowchart LR
  START(["<b>Tool shed</b>"]):::step
  O_OUT["<b>Out now</b><br/>Loan | Tool | Who has it | Due"]:::out
  O_LIST["<b>Who waits</b><br/>Number | Tool | Who waits | Set aside"]:::out
  F_BORROW(["<b>Borrow a tool</b><br/>Tool, picked from a list<br/>Neighbor, picked from a list"]):::form
  F_RETURN(["<b>Tool came back</b><br/>Loan, picked from a list"]):::form
  F_NEW_TOOL(["<b>A new tool</b><br/>Number, such as T4<br/>Tool"]):::form
  F_NEW_PERSON(["<b>A new neighbor</b><br/>Number, such as N4<br/>Name"]):::form
  START -->|opens on| O_OUT
  START -->|menu Reports| O_LIST
  O_OUT -->|"button Borrow"| F_BORROW
  O_OUT -->|"button It is back"| F_RETURN
  O_OUT -->|"button Add it"| F_NEW_TOOL
  O_OUT -->|"button Add them"| F_NEW_PERSON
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
  START(["<b>Tool shed</b>"]):::step
  O_OUT["<b>OUT</b><br/>LOAN | TOOL | NAME | DUE"]:::out
  O_LIST["<b>LIST</b><br/>WAIT | TOOL | NAME | HELD"]:::out
  F_BORROW(["<b>BORROW</b><br/>TOOL: choice ALL_TOOLS<br/>NEIGHBOR: choice ALL_NEIGHBORS"]):::form
  F_RETURN(["<b>RETURN</b><br/>LOAN: choice OUT_NOW"]):::form
  F_NEW_TOOL(["<b>NEW_TOOL</b><br/>TOOL: text<br/>NAME: text"]):::form
  F_NEW_PERSON(["<b>NEW_PERSON</b><br/>NEIGHBOR: text<br/>NAME: text"]):::form
  START -->|opens on| O_OUT
  START -->|menu Reports| O_LIST
  O_OUT -->|"button BORROW"| F_BORROW
  O_OUT -->|"button RETURN"| F_RETURN
  O_OUT -->|"button NEW_TOOL"| F_NEW_TOOL
  O_OUT -->|"button NEW_PERSON"| F_NEW_PERSON
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-TOOLSHED-BORROW"></a>
## Borrow a tool

`DIAG-TOOLSHED-BORROW` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>Borrow a tool</b><br/>Tool<br/>Neighbor"]):::form
  n2["<b>Look up</b><br/>tool: Tool in Tools<br/>name: Name in Neighbors"]:::step
  n3{{"None in Loans with this Tool, this<br/>Neighbor, Back empty?"}}:::ask
  n4["<b>Refused</b><br/>[name] has the [tool] already"]:::no
  n5["<b>Count</b><br/>out: number of rows in Loans<br/>where this Tool, Back empty"]:::step
  n6["<b>Count</b><br/>held: number of rows in Waiting<br/>where this Tool, Neighbor not<br/>[Neighbor], Set aside not empty"]:::step
  n7["<b>Count</b><br/>listed: number of rows in Waiting<br/>where this Tool, this Neighbor"]:::step
  n8{{"[out] + [held] more than 0?"}}:::ask
  n9{{"[listed] is 0?"}}:::ask
  n10["<b>Refused</b><br/>[name] is on the list for the [tool]<br/>already"]:::no
  n11["<b>Keep a new row in Waiting</b><br/>Number = the next number<br/>Tool<br/>Neighbor"]:::kept
  n12(["<b>Done</b><br/>The [tool] is not free. [name] is on<br/>the list."]):::out
  n13{{"[listed] is 1?"}}:::ask
  n14["<b>Take a row away from Waiting</b><br/>where this Tool, this Neighbor"]:::kept
  n15["<b>Keep a new row in Loans</b><br/>Loan = the next number<br/>Tool<br/>Neighbor<br/>Lent = [today]"]:::kept
  n16(["<b>Done</b><br/>[name] has the [tool] for 7 days."]):::out
  n1 --> n2
  n2 --> n3
  n3 -->|no| n4
  n3 -->|yes| n5
  n5 --> n6
  n6 --> n7
  n7 --> n8
  n8 -->|yes| n9
  n9 -->|no| n10
  n9 -->|yes| n11
  n11 --> n12
  n8 -->|no| n13
  n13 -->|yes| n14
  n14 --> n15
  n13 -->|no| n15
  n15 --> n16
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
  n1(["<b>BORROW</b><br/>TOOL: text<br/>NEIGHBOR: text"]):::form
  n2["<b>Look up</b><br/>tool: NAME in TOOLS<br/>name: NAME in NEIGHBORS"]:::step
  n3{{"None in LOANS with TOOL = {TOOL},<br/>NEIGHBOR = {NEIGHBOR}, BACK empty?"}}:::ask
  n4["<b>Refused</b><br/>{name} has the {tool} already"]:::no
  n5["<b>Count</b><br/>out: number of rows in LOANS<br/>where TOOL = {TOOL}, BACK empty"]:::step
  n6["<b>Count</b><br/>held: number of rows in WAITING<br/>where TOOL = {TOOL}, NEIGHBOR not<br/>{NEIGHBOR}, HELD not empty"]:::step
  n7["<b>Count</b><br/>listed: number of rows in WAITING<br/>where TOOL = {TOOL}, NEIGHBOR =<br/>{NEIGHBOR}"]:::step
  n8{{"{out} + {held} more than 0?"}}:::ask
  n9{{"{listed} is 0?"}}:::ask
  n10["<b>Refused</b><br/>{name} is on the list for the {tool}<br/>already"]:::no
  n11["<b>Keep a new row in WAITING</b><br/>WAIT = the next number<br/>TOOL = {TOOL}<br/>NEIGHBOR = {NEIGHBOR}"]:::kept
  n12(["<b>Done</b><br/>The {tool} is not free. {name} is on<br/>the list."]):::out
  n13{{"{listed} is 1?"}}:::ask
  n14["<b>Take a row away from WAITING</b><br/>where TOOL = {TOOL}, NEIGHBOR =<br/>{NEIGHBOR}"]:::kept
  n15["<b>Keep a new row in LOANS</b><br/>LOAN = the next number<br/>TOOL = {TOOL}<br/>NEIGHBOR = {NEIGHBOR}<br/>LENT = {today}"]:::kept
  n16(["<b>Done</b><br/>{name} has the {tool} for DAYS (7)<br/>days."]):::out
  n1 --> n2
  n2 --> n3
  n3 -->|no| n4
  n3 -->|yes| n5
  n5 --> n6
  n6 --> n7
  n7 --> n8
  n8 -->|yes| n9
  n9 -->|no| n10
  n9 -->|yes| n11
  n11 --> n12
  n8 -->|no| n13
  n13 -->|yes| n14
  n14 --> n15
  n13 -->|no| n15
  n15 --> n16
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-TOOLSHED-RETURN"></a>
## Tool came back

`DIAG-TOOLSHED-RETURN` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>Tool came back</b><br/>Loan"]):::form
  n2["<b>Look up</b><br/>back: Back in Loans<br/>which: Tool in Loans"]:::step
  n3{{"[back] is empty?"}}:::ask
  n4["<b>Refused</b><br/>That loan is already back"]:::no
  n5["<b>Look up</b><br/>tool: Tool in Tools<br/>where Number = [which]"]:::step
  n6["<b>Change Loans</b><br/>Back = [today]"]:::kept
  n7["<b>Count</b><br/>line: number of rows in Waiting<br/>where Tool = [which]"]:::step
  n8{{"[line] more than 0?"}}:::ask
  n9["<b>Choose</b><br/>next: Number in Waiting<br/>where Tool = [which]<br/>the first by Number"]:::step
  n10["<b>Look up</b><br/>who: Neighbor in Waiting<br/>where Number = [next]"]:::step
  n11["<b>Look up</b><br/>name: Name in Neighbors<br/>where Number = [who]"]:::step
  n12["<b>Change Waiting</b><br/>Set aside = [today]<br/>where Number = [next]"]:::kept
  n13["<b>Work out</b><br/>rest = [line] - 1"]:::step
  n14(["<b>Done</b><br/>Keep the [tool] for [name]. [rest]<br/>more on the list."]):::out
  n15(["<b>Done</b><br/>The [tool] goes in the shed."]):::out
  n1 --> n2
  n2 --> n3
  n3 -->|no| n4
  n3 -->|yes| n5
  n5 --> n6
  n6 --> n7
  n7 --> n8
  n8 -->|yes| n9
  n9 --> n10
  n10 --> n11
  n11 --> n12
  n12 --> n13
  n13 --> n14
  n8 -->|no| n15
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
  n1(["<b>RETURN</b><br/>LOAN: whole"]):::form
  n2["<b>Look up</b><br/>back: BACK in LOANS<br/>which: TOOL in LOANS"]:::step
  n3{{"{back} is empty?"}}:::ask
  n4["<b>Refused</b><br/>That loan is already back"]:::no
  n5["<b>Look up</b><br/>tool: NAME in TOOLS<br/>where TOOL = {which}"]:::step
  n6["<b>Change LOANS</b><br/>BACK = {today}"]:::kept
  n7["<b>Count</b><br/>line: number of rows in WAITING<br/>where TOOL = {which}"]:::step
  n8{{"{line} more than 0?"}}:::ask
  n9["<b>Choose</b><br/>next: WAIT in WAITING<br/>where TOOL = {which}<br/>the first by WAIT"]:::step
  n10["<b>Look up</b><br/>who: NEIGHBOR in WAITING<br/>where WAIT = {next}"]:::step
  n11["<b>Look up</b><br/>name: NAME in NEIGHBORS<br/>where NEIGHBOR = {who}"]:::step
  n12["<b>Change WAITING</b><br/>HELD = {today}<br/>where WAIT = {next}"]:::kept
  n13["<b>Work out</b><br/>rest = {line} - 1"]:::step
  n14(["<b>Done</b><br/>Keep the {tool} for {name}. {rest}<br/>more on the list."]):::out
  n15(["<b>Done</b><br/>The {tool} goes in the shed."]):::out
  n1 --> n2
  n2 --> n3
  n3 -->|no| n4
  n3 -->|yes| n5
  n5 --> n6
  n6 --> n7
  n7 --> n8
  n8 -->|yes| n9
  n9 --> n10
  n10 --> n11
  n11 --> n12
  n12 --> n13
  n13 --> n14
  n8 -->|no| n15
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-TOOLSHED-NEW_TOOL"></a>
## A new tool

`DIAG-TOOLSHED-NEW_TOOL` Is this what must happen?

```mermaid
flowchart TB
  n1(["<b>A new tool</b><br/>Number, such as T4<br/>Tool"]):::form
  n2["<b>Keep a new row in Tools</b><br/>Number = [Number, such as T4]<br/>Tool"]:::kept
  n3(["<b>Done</b><br/>The [Tool] is in the shed."]):::out
  n1 --> n2
  n2 --> n3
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
  n1(["<b>NEW_TOOL</b><br/>TOOL: text<br/>NAME: text"]):::form
  n2["<b>Keep a new row in TOOLS</b><br/>TOOL = {TOOL}<br/>NAME = {NAME}"]:::kept
  n3(["<b>Done</b><br/>The {NAME} is in the shed."]):::out
  n1 --> n2
  n2 --> n3
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-TOOLSHED-NEW_PERSON"></a>
## A new neighbor

`DIAG-TOOLSHED-NEW_PERSON` Is this what must happen?

```mermaid
flowchart TB
  n1(["<b>A new neighbor</b><br/>Number, such as N4<br/>Name"]):::form
  n2["<b>Keep a new row in Neighbors</b><br/>Number = [Number, such as N4]<br/>Name"]:::kept
  n3(["<b>Done</b><br/>[Name] may borrow now."]):::out
  n1 --> n2
  n2 --> n3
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
  n1(["<b>NEW_PERSON</b><br/>NEIGHBOR: text<br/>NAME: text"]):::form
  n2["<b>Keep a new row in NEIGHBORS</b><br/>NEIGHBOR = {NEIGHBOR}<br/>NAME = {NAME}"]:::kept
  n3(["<b>Done</b><br/>{NAME} may borrow now."]):::out
  n1 --> n2
  n2 --> n3
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>
