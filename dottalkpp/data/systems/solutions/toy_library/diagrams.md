# Toy library: diagrams

Drawn from `solution.yaml` by `solution.py`. Change that file, not this one.
Say which diagram you mean by its anchor, the word that starts with `DIAG-`. It stays the same when the diagram is drawn again.

<a id="DIAG-TOYLIBRARY-DATA"></a>
## What is kept

`DIAG-TOYLIBRARY-DATA` Is everything we must remember here?

```mermaid
flowchart LR
  FAMILIES[("<b>Families</b><br/>Number<br/>Name<br/>Mail address, may be empty<br/>Phone")]:::kept
  TOYS[("<b>Toys</b><br/>Number<br/>Name")]:::kept
  LOANS[("<b>Loans</b><br/>Number<br/>Toy<br/>Family<br/>Lent on<br/>Back on, may be empty<br/>Reminded on, may be empty")]:::kept
  LOANS ---|"Toy"| TOYS
  LOANS ---|"Family"| FAMILIES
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
  FAMILIES {
    text4 FAMILY PK "Number"
    text30 NAME  "Name"
    text60 MAIL  "Mail address, may be empty"
    text20 PHONE  "Phone"
  }
  TOYS {
    text4 TOY PK "Number"
    text30 NAME  "Name"
  }
  LOANS {
    whole LOAN PK "Number"
    text4 TOY FK "Toy"
    text4 FAMILY FK "Family"
    date LENT  "Lent on"
    date BACK  "Back on, may be empty"
    date REMINDED  "Reminded on, may be empty"
  }
  TOYS ||--o{ LOANS : TOY
  FAMILIES ||--o{ LOANS : FAMILY
```

</details>

<a id="DIAG-TOYLIBRARY-FLOW"></a>
## How the work goes

`DIAG-TOYLIBRARY-FLOW` Is this how the work goes?

```mermaid
flowchart LR
  subgraph IN["<b>What goes in</b>"]
    F_REMIND(["<b>Remind everybody who is late</b>"]):::form
    F_RETURN(["<b>A toy came back</b>"]):::form
    F_NEW_FAMILY(["<b>A new family</b>"]):::form
    F_NEW_TOY(["<b>A new toy</b>"]):::form
    F_LEND(["<b>Lend a toy</b>"]):::form
  end
  subgraph KEPT["<b>What is kept</b>"]
    T_FAMILIES[("<b>Families</b>")]:::kept
    T_TOYS[("<b>Toys</b>")]:::kept
    T_LOANS[("<b>Loans</b>")]:::kept
  end
  subgraph OUT["<b>What comes out</b>"]
    O_LATE["<b>Late toys</b>"]:::out
    O_TO_WRITE["<b>Gets a letter</b>"]:::out
    O_TO_CALL["<b>To call</b>"]:::out
    X1[/"<b>Letter [toy] is late</b>"/]:::out
    X2[/"<b>Letter [toy] is back, thank you</b>"/]:::out
  end
  F_REMIND ==>|changes| T_LOANS
  F_RETURN ==>|changes| T_LOANS
  F_NEW_FAMILY ==>|adds| T_FAMILIES
  F_NEW_TOY ==>|adds| T_TOYS
  F_LEND ==>|adds| T_LOANS
  T_LOANS --> O_LATE
  T_TOYS --> O_LATE
  T_FAMILIES --> O_LATE
  T_LOANS --> O_TO_WRITE
  T_TOYS --> O_TO_WRITE
  T_FAMILIES --> O_TO_WRITE
  T_LOANS --> O_TO_CALL
  T_TOYS --> O_TO_CALL
  T_FAMILIES --> O_TO_CALL
  F_REMIND -->|makes| X1
  F_RETURN -->|makes| X2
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
    F_REMIND(["<b>REMIND</b><br/>reads TOYS, FAMILIES"]):::form
    F_RETURN(["<b>RETURN</b><br/>reads TOYS, FAMILIES"]):::form
    F_NEW_FAMILY(["<b>NEW_FAMILY</b>"]):::form
    F_NEW_TOY(["<b>NEW_TOY</b>"]):::form
    F_LEND(["<b>LEND</b><br/>reads TOYS, FAMILIES"]):::form
  end
  subgraph KEPT["<b>What is kept</b>"]
    T_FAMILIES[("<b>FAMILIES</b>")]:::kept
    T_TOYS[("<b>TOYS</b>")]:::kept
    T_LOANS[("<b>LOANS</b>")]:::kept
  end
  subgraph OUT["<b>What comes out</b>"]
    O_LATE["<b>LATE</b>"]:::out
    O_TO_WRITE["<b>TO_WRITE</b>"]:::out
    O_TO_CALL["<b>TO_CALL</b>"]:::out
    X1[/"<b>Letter {toy} is late</b>"/]:::out
    X2[/"<b>Letter {toy} is back, thank you</b>"/]:::out
  end
  F_REMIND ==>|changes| T_LOANS
  F_RETURN ==>|changes| T_LOANS
  F_NEW_FAMILY ==>|adds| T_FAMILIES
  F_NEW_TOY ==>|adds| T_TOYS
  F_LEND ==>|adds| T_LOANS
  T_LOANS --> O_LATE
  T_TOYS --> O_LATE
  T_FAMILIES --> O_LATE
  T_LOANS --> O_TO_WRITE
  T_TOYS --> O_TO_WRITE
  T_FAMILIES --> O_TO_WRITE
  T_LOANS --> O_TO_CALL
  T_TOYS --> O_TO_CALL
  T_FAMILIES --> O_TO_CALL
  F_REMIND -->|makes| X1
  F_RETURN -->|makes| X2
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-TOYLIBRARY-SCREENS"></a>
## What you see

`DIAG-TOYLIBRARY-SCREENS` Can you find what you need?

```mermaid
flowchart LR
  START(["<b>Toy library</b>"]):::step
  O_LATE["<b>Late toys</b><br/>Loan | Toy | Family | Due on |<br/>Reminded on"]:::out
  O_TO_WRITE["<b>Gets a letter</b><br/>Loan | Toy | Family | Mail address |<br/>Due on"]:::out
  O_TO_CALL["<b>To call</b><br/>Loan | Family | Phone | Toy"]:::out
  F_REMIND(["<b>Remind everybody who is late</b>"]):::form
  F_RETURN(["<b>A toy came back</b><br/>Toy, picked from a list<br/>Write a thank-you letter"]):::form
  F_NEW_FAMILY(["<b>A new family</b><br/>Number, such as F4<br/>Name<br/>Mail address<br/>Phone"]):::form
  F_NEW_TOY(["<b>A new toy</b><br/>Number, such as T5<br/>Name"]):::form
  F_LEND(["<b>Lend a toy</b><br/>Toy, picked from a list<br/>Family, picked from a list"]):::form
  START -->|opens on| O_LATE
  START -->|menu Reports| O_TO_WRITE
  START -->|menu Reports| O_TO_CALL
  O_LATE -->|"button Write the letters"| F_REMIND
  O_LATE -->|"button It is back"| F_RETURN
  O_LATE -->|"button Lend it"| F_LEND
  O_LATE -->|"button Add them"| F_NEW_FAMILY
  O_LATE -->|"button Add it"| F_NEW_TOY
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
  START(["<b>Toy library</b>"]):::step
  O_LATE["<b>LATE</b><br/>LOAN | TOY | NAME | DUE | REMINDED"]:::out
  O_TO_WRITE["<b>TO_WRITE</b><br/>LOAN | TOY | NAME | MAIL | DUE"]:::out
  O_TO_CALL["<b>TO_CALL</b><br/>LOAN | NAME | PHONE | TOY"]:::out
  F_REMIND(["<b>REMIND</b>"]):::form
  F_RETURN(["<b>RETURN</b><br/>LOAN: choice AWAY<br/>THANK: check"]):::form
  F_NEW_FAMILY(["<b>NEW_FAMILY</b><br/>FAMILY: text<br/>NAME: text<br/>MAIL: text<br/>PHONE: text"]):::form
  F_NEW_TOY(["<b>NEW_TOY</b><br/>TOY: text<br/>NAME: text"]):::form
  F_LEND(["<b>LEND</b><br/>TOY: choice HERE<br/>FAMILY: choice ALL_FAMILIES"]):::form
  START -->|opens on| O_LATE
  START -->|menu Reports| O_TO_WRITE
  START -->|menu Reports| O_TO_CALL
  O_LATE -->|"button REMIND"| F_REMIND
  O_LATE -->|"button RETURN"| F_RETURN
  O_LATE -->|"button LEND"| F_LEND
  O_LATE -->|"button NEW_FAMILY"| F_NEW_FAMILY
  O_LATE -->|"button NEW_TOY"| F_NEW_TOY
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-TOYLIBRARY-REMIND"></a>
## Remind everybody who is late

`DIAG-TOYLIBRARY-REMIND` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>Remind everybody who is late</b>"]):::form
  n2["<b>Count</b><br/>letters: number of rows in Gets a<br/>letter"]:::step
  n3{{"Are there such rows in Gets a letter?"}}:::ask
  n4["<b>Refused</b><br/>Nobody needs a letter today"]:::no
  subgraph g5["<b>For each row</b>"]
  n6["<b>Gets a letter</b>"]:::step
  n7["<b>Put a letter in the outbox</b><br/>to [mail]<br/>[toy] is late"]:::out
  n8["<b>Change Loans</b><br/>Reminded on = [today]<br/>where Number = [loan]"]:::kept
  end
  n9(["<b>Done</b><br/>[letters] letters are written"]):::out
  n1 --> n2
  n2 --> n3
  n3 -->|no| n4
  n3 -->|yes| n6
  n6 --> n7
  n7 --> n8
  n8 -.->|next row| n6
  n8 -->|no more| n9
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
  n1(["<b>REMIND</b>"]):::form
  n2["<b>Count</b><br/>letters: number of rows in TO_WRITE"]:::step
  n3{{"Are there such rows in TO_WRITE?"}}:::ask
  n4["<b>Refused</b><br/>Nobody needs a letter today"]:::no
  subgraph g5["<b>For each row</b>"]
  n6["<b>TO_WRITE</b>"]:::step
  n7["<b>Put a letter in the outbox</b><br/>to {mail}<br/>{toy} is late"]:::out
  n8["<b>Change LOANS</b><br/>REMINDED = {today}<br/>where LOAN = {loan}"]:::kept
  end
  n9(["<b>Done</b><br/>{letters} letters are written"]):::out
  n1 --> n2
  n2 --> n3
  n3 -->|no| n4
  n3 -->|yes| n6
  n6 --> n7
  n7 --> n8
  n8 -.->|next row| n6
  n8 -->|no more| n9
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-TOYLIBRARY-RETURN"></a>
## A toy came back

`DIAG-TOYLIBRARY-RETURN` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>A toy came back</b><br/>Toy<br/>Write a thank-you letter"]):::form
  n2["<b>Look up</b><br/>which: Toy in Loans<br/>who: Family in Loans<br/>back: Back on in Loans"]:::step
  n3["<b>Look up</b><br/>toy: Name in Toys<br/>where Number = [which]"]:::step
  n4["<b>Look up</b><br/>name: Name in Families<br/>mail: Mail address in Families<br/>where Number = [who]"]:::step
  n5{{"[back] is empty?"}}:::ask
  n6["<b>Refused</b><br/>[toy] was back already"]:::no
  n7["<b>Change Loans</b><br/>Back on = [today]"]:::kept
  n8{{"[Write a thank-you letter] is Y?"}}:::ask
  n9{{"Is there an address in [mail]?"}}:::ask
  n10["<b>Refused</b><br/>[name] has no mail address. Take the<br/>mark away, and say thank you in person"]:::no
  n11["<b>Put a letter in the outbox</b><br/>to [mail]<br/>[toy] is back, thank you"]:::out
  n12(["<b>Done</b><br/>[toy] is back"]):::out
  n1 --> n2
  n2 --> n3
  n3 --> n4
  n4 --> n5
  n5 -->|no| n6
  n5 -->|yes| n7
  n7 --> n8
  n8 -->|yes| n9
  n9 -->|no| n10
  n9 -->|yes| n11
  n11 --> n12
  n8 -->|no| n12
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
  n1(["<b>RETURN</b><br/>LOAN: whole<br/>THANK: check"]):::form
  n2["<b>Look up</b><br/>which: TOY in LOANS<br/>who: FAMILY in LOANS<br/>back: BACK in LOANS"]:::step
  n3["<b>Look up</b><br/>toy: NAME in TOYS<br/>where TOY = {which}"]:::step
  n4["<b>Look up</b><br/>name: NAME in FAMILIES<br/>mail: MAIL in FAMILIES<br/>where FAMILY = {who}"]:::step
  n5{{"{back} is empty?"}}:::ask
  n6["<b>Refused</b><br/>{toy} was back already"]:::no
  n7["<b>Change LOANS</b><br/>BACK = {today}"]:::kept
  n8{{"{THANK} is Y?"}}:::ask
  n9{{"Is there an address in {mail}?"}}:::ask
  n10["<b>Refused</b><br/>{name} has no mail address. Take the<br/>mark away, and say thank you in person"]:::no
  n11["<b>Put a letter in the outbox</b><br/>to {mail}<br/>{toy} is back, thank you"]:::out
  n12(["<b>Done</b><br/>{toy} is back"]):::out
  n1 --> n2
  n2 --> n3
  n3 --> n4
  n4 --> n5
  n5 -->|no| n6
  n5 -->|yes| n7
  n7 --> n8
  n8 -->|yes| n9
  n9 -->|no| n10
  n9 -->|yes| n11
  n11 --> n12
  n8 -->|no| n12
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-TOYLIBRARY-NEW_FAMILY"></a>
## A new family

`DIAG-TOYLIBRARY-NEW_FAMILY` Is this what must happen?

```mermaid
flowchart TB
  n1(["<b>A new family</b><br/>Number, such as F4<br/>Name<br/>Mail address<br/>Phone"]):::form
  n2["<b>Keep a new row in Families</b><br/>Number = [Number, such as F4]<br/>Name<br/>Mail address<br/>Phone"]:::kept
  n3(["<b>Done</b><br/>[Name] can borrow toys now"]):::out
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
  n1(["<b>NEW_FAMILY</b><br/>FAMILY: text<br/>NAME: text<br/>MAIL: text<br/>PHONE: text"]):::form
  n2["<b>Keep a new row in FAMILIES</b><br/>FAMILY = {FAMILY}<br/>NAME = {NAME}<br/>MAIL = {MAIL}<br/>PHONE = {PHONE}"]:::kept
  n3(["<b>Done</b><br/>{NAME} can borrow toys now"]):::out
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

<a id="DIAG-TOYLIBRARY-NEW_TOY"></a>
## A new toy

`DIAG-TOYLIBRARY-NEW_TOY` Is this what must happen?

```mermaid
flowchart TB
  n1(["<b>A new toy</b><br/>Number, such as T5<br/>Name"]):::form
  n2["<b>Keep a new row in Toys</b><br/>Number = [Number, such as T5]<br/>Name"]:::kept
  n3(["<b>Done</b><br/>[Name] is on the shelf"]):::out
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
  n1(["<b>NEW_TOY</b><br/>TOY: text<br/>NAME: text"]):::form
  n2["<b>Keep a new row in TOYS</b><br/>TOY = {TOY}<br/>NAME = {NAME}"]:::kept
  n3(["<b>Done</b><br/>{NAME} is on the shelf"]):::out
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

<a id="DIAG-TOYLIBRARY-LEND"></a>
## Lend a toy

`DIAG-TOYLIBRARY-LEND` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>Lend a toy</b><br/>Toy<br/>Family"]):::form
  n2["<b>Look up</b><br/>toy: Name in Toys<br/>name: Name in Families"]:::step
  n3{{"None in Loans with this Toy, Back on<br/>empty?"}}:::ask
  n4["<b>Refused</b><br/>[toy] is not here"]:::no
  n5["<b>Keep a new row in Loans</b><br/>Number = the next number<br/>Toy<br/>Family<br/>Lent on = [today]"]:::kept
  n6(["<b>Done</b><br/>[name] has [toy] for 14 days"]):::out
  n1 --> n2
  n2 --> n3
  n3 -->|no| n4
  n3 -->|yes| n5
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
  n1(["<b>LEND</b><br/>TOY: text<br/>FAMILY: text"]):::form
  n2["<b>Look up</b><br/>toy: NAME in TOYS<br/>name: NAME in FAMILIES"]:::step
  n3{{"None in LOANS with TOY = {TOY}, BACK<br/>empty?"}}:::ask
  n4["<b>Refused</b><br/>{toy} is not here"]:::no
  n5["<b>Keep a new row in LOANS</b><br/>LOAN = the next number<br/>TOY = {TOY}<br/>FAMILY = {FAMILY}<br/>LENT = {today}"]:::kept
  n6(["<b>Done</b><br/>{name} has {toy} for DAYS (14) days"]):::out
  n1 --> n2
  n2 --> n3
  n3 -->|no| n4
  n3 -->|yes| n5
  n5 --> n6
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>
