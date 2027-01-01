# Shared purse: diagrams

Drawn from `solution.yaml` by `solution.py`. Change that file, not this one.
Say which diagram you mean by its anchor, the word that starts with `DIAG-`. It stays the same when the diagram is drawn again.

<a id="DIAG-SHAREDPURSE-DATA"></a>
## What is kept

`DIAG-SHAREDPURSE-DATA` Is everything we must remember here?

```mermaid
flowchart LR
  PEOPLE[("<b>People</b><br/>Number<br/>Name<br/>Job<br/>On the board<br/>Account on the computer, may be empty")]:::kept
  REQUESTS[("<b>Requests</b><br/>Number<br/>Asked by<br/>What for<br/>Amount<br/>Asked on<br/>Agreed by, may be empty<br/>Agreed on, may be empty<br/>Paid on, may be empty")]:::kept
  REQUESTS ---|"Asked by"| PEOPLE
  REQUESTS ---|"Agreed by"| PEOPLE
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
  PEOPLE {
    text4 PERSON PK "Number"
    text30 NAME  "Name"
    text10 JOB  "Job"
    text1 BOARD  "On the board"
    text40 ACCOUNT  "Account on the computer, may be empty"
  }
  REQUESTS {
    whole REQUEST PK "Number"
    text4 WHO FK "Asked by"
    text40 WHAT  "What for"
    money AMOUNT  "Amount"
    date ASKED  "Asked on"
    text4 AGREED_BY FK "Agreed by, may be empty"
    date AGREED_ON  "Agreed on, may be empty"
    date PAID  "Paid on, may be empty"
  }
  PEOPLE ||--o{ REQUESTS : WHO
  PEOPLE ||--o{ REQUESTS : AGREED_BY
```

</details>

<a id="DIAG-SHAREDPURSE-FLOW"></a>
## How the work goes

`DIAG-SHAREDPURSE-FLOW` Is this how the work goes?

```mermaid
flowchart LR
  subgraph IN["<b>What goes in</b>"]
    F_ASK(["<b>Ask for money</b>"]):::form
    F_AGREE(["<b>Agree</b>"]):::form
    F_PAY(["<b>Pay</b>"]):::form
  end
  subgraph KEPT["<b>What is kept</b>"]
    T_PEOPLE[("<b>People</b>")]:::kept
    T_REQUESTS[("<b>Requests</b>")]:::kept
  end
  subgraph OUT["<b>What comes out</b>"]
    O_OPEN["<b>Requests</b><br/>with People"]:::out
  end
  F_ASK ==>|adds| T_REQUESTS
  F_AGREE ==>|changes| T_REQUESTS
  F_PAY ==>|changes| T_REQUESTS
  T_REQUESTS --> O_OPEN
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
    F_ASK(["<b>ASK</b><br/>reads PEOPLE"]):::form
    F_AGREE(["<b>AGREE</b><br/>reads PEOPLE"]):::form
    F_PAY(["<b>PAY</b><br/>reads PEOPLE"]):::form
  end
  subgraph KEPT["<b>What is kept</b>"]
    T_PEOPLE[("<b>PEOPLE</b>")]:::kept
    T_REQUESTS[("<b>REQUESTS</b>")]:::kept
  end
  subgraph OUT["<b>What comes out</b>"]
    O_OPEN["<b>OPEN</b><br/>with PEOPLE"]:::out
  end
  F_ASK ==>|adds| T_REQUESTS
  F_AGREE ==>|changes| T_REQUESTS
  F_PAY ==>|changes| T_REQUESTS
  T_REQUESTS --> O_OPEN
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-SHAREDPURSE-SCREENS"></a>
## What you see

`DIAG-SHAREDPURSE-SCREENS` Can you find what you need?

```mermaid
flowchart LR
  START(["<b>Shared purse</b>"]):::step
  O_OPEN["<b>Requests</b><br/>Number | What for | Amount | Asked by<br/>| Agreed by | Paid on"]:::out
  F_ASK(["<b>Ask for money</b><br/>What for<br/>Amount"]):::form
  F_AGREE(["<b>Agree</b><br/>Request, picked from a list"]):::form
  F_PAY(["<b>Pay</b><br/>Request, picked from a list"]):::form
  START -->|opens on| O_OPEN
  O_OPEN -->|"button Ask"| F_ASK
  O_OPEN -->|"button I agree"| F_AGREE
  O_OPEN -->|"button Paid"| F_PAY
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
  START(["<b>Shared purse</b>"]):::step
  O_OPEN["<b>OPEN</b><br/>REQUEST | WHAT | AMOUNT | NAME | YES |<br/>PAID"]:::out
  F_ASK(["<b>ASK</b><br/>WHAT: text<br/>AMOUNT: number"]):::form
  F_AGREE(["<b>AGREE</b><br/>REQUEST: choice OPEN"]):::form
  F_PAY(["<b>PAY</b><br/>REQUEST: choice AGREED"]):::form
  START -->|opens on| O_OPEN
  O_OPEN -->|"button ASK"| F_ASK
  O_OPEN -->|"button AGREE"| F_AGREE
  O_OPEN -->|"button PAY"| F_PAY
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-SHAREDPURSE-ASK"></a>
## Ask for money

`DIAG-SHAREDPURSE-ASK` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>Ask for money</b><br/>What for<br/>Amount"]):::form
  n2{{"[Amount] more than 0?"}}:::ask
  n3["<b>Refused</b><br/>Ask for more than nothing"]:::no
  n4{{"[Amount] at most 300?"}}:::ask
  n5["<b>Refused</b><br/>300 is the most for one request"]:::no
  n6["<b>Keep a new row in Requests</b><br/>Number = the next number<br/>Asked by = [you]<br/>What for<br/>Amount<br/>Asked on = [today]"]:::kept
  n7(["<b>Done</b><br/>Request [the new number] waits for<br/>somebody's yes"]):::out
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
  n1(["<b>ASK</b><br/>WHAT: text<br/>AMOUNT: money"]):::form
  n2{{"{AMOUNT} more than 0?"}}:::ask
  n3["<b>Refused</b><br/>Ask for more than nothing"]:::no
  n4{{"{AMOUNT} at most MOST (300)?"}}:::ask
  n5["<b>Refused</b><br/>MOST (300) is the most for one request"]:::no
  n6["<b>Keep a new row in REQUESTS</b><br/>REQUEST = the next number<br/>WHO = {me}<br/>WHAT = {WHAT}<br/>AMOUNT = {AMOUNT}<br/>ASKED = {today}"]:::kept
  n7(["<b>Done</b><br/>Request {new REQUESTS.REQUEST} waits<br/>for somebody's yes"]):::out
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

<a id="DIAG-SHAREDPURSE-AGREE"></a>
## Agree

`DIAG-SHAREDPURSE-AGREE` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>Agree</b><br/>Request"]):::form
  n2{{"Are you in People with On the board =<br/>Y?"}}:::ask
  n3["<b>Refused</b><br/>Only the board can agree"]:::no
  n4{{"Has nobody approved it yet?"}}:::ask
  n5["<b>Refused</b><br/>Somebody approved it already"]:::no
  n6{{"Did somebody else ask? Asked by is not<br/>[you]"}}:::ask
  n7["<b>Refused</b><br/>You asked for it yourself, so somebody<br/>else must approve it"]:::no
  n8["<b>Approve in Requests</b><br/>Agreed by = [you]<br/>Agreed on = today"]:::kept
  n9["<b>Look up</b><br/>what: What for in Requests<br/>amount: Amount in Requests"]:::step
  n10(["<b>Done</b><br/>[what], [amount]: agreed"]):::out
  n1 --> n2
  n2 -->|no| n3
  n2 -->|yes| n4
  n4 -->|no| n5
  n4 -->|yes| n6
  n6 -->|no| n7
  n6 -->|yes| n8
  n8 --> n9
  n9 --> n10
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
  n1(["<b>AGREE</b><br/>REQUEST: whole"]):::form
  n2{{"Are you in PEOPLE with BOARD = Y?"}}:::ask
  n3["<b>Refused</b><br/>Only the board can agree"]:::no
  n4{{"Has nobody approved it yet?"}}:::ask
  n5["<b>Refused</b><br/>Somebody approved it already"]:::no
  n6{{"Did somebody else ask? WHO is not {me}"}}:::ask
  n7["<b>Refused</b><br/>You asked for it yourself, so somebody<br/>else must approve it"]:::no
  n8["<b>Approve in REQUESTS</b><br/>AGREED_BY = {me}<br/>AGREED_ON = today"]:::kept
  n9["<b>Look up</b><br/>what: WHAT in REQUESTS<br/>amount: AMOUNT in REQUESTS"]:::step
  n10(["<b>Done</b><br/>{what}, {amount}: agreed"]):::out
  n1 --> n2
  n2 -->|no| n3
  n2 -->|yes| n4
  n4 -->|no| n5
  n4 -->|yes| n6
  n6 -->|no| n7
  n6 -->|yes| n8
  n8 --> n9
  n9 --> n10
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-SHAREDPURSE-PAY"></a>
## Pay

`DIAG-SHAREDPURSE-PAY` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>Pay</b><br/>Request"]):::form
  n2["<b>Look up</b><br/>job: Job in People<br/>where Number = [you]"]:::step
  n3{{"[job] is treasurer?"}}:::ask
  n4["<b>Refused</b><br/>Only the treasurer pays"]:::no
  n5["<b>Look up</b><br/>yes: Agreed by in Requests<br/>paid: Paid on in Requests<br/>amount: Amount in Requests<br/>what: What for in Requests"]:::step
  n6{{"[yes] is not empty?"}}:::ask
  n7["<b>Refused</b><br/>Nobody has agreed to it yet"]:::no
  n8{{"[paid] is empty?"}}:::ask
  n9["<b>Refused</b><br/>It was paid already"]:::no
  n10["<b>Change Requests</b><br/>Paid on = [today]"]:::kept
  n11(["<b>Done</b><br/>[amount] for [what] is paid"]):::out
  n1 --> n2
  n2 --> n3
  n3 -->|no| n4
  n3 -->|yes| n5
  n5 --> n6
  n6 -->|no| n7
  n6 -->|yes| n8
  n8 -->|no| n9
  n8 -->|yes| n10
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
  n1(["<b>PAY</b><br/>REQUEST: whole"]):::form
  n2["<b>Look up</b><br/>job: JOB in PEOPLE<br/>where PERSON = {me}"]:::step
  n3{{"{job} is treasurer?"}}:::ask
  n4["<b>Refused</b><br/>Only the treasurer pays"]:::no
  n5["<b>Look up</b><br/>yes: AGREED_BY in REQUESTS<br/>paid: PAID in REQUESTS<br/>amount: AMOUNT in REQUESTS<br/>what: WHAT in REQUESTS"]:::step
  n6{{"{yes} is not empty?"}}:::ask
  n7["<b>Refused</b><br/>Nobody has agreed to it yet"]:::no
  n8{{"{paid} is empty?"}}:::ask
  n9["<b>Refused</b><br/>It was paid already"]:::no
  n10["<b>Change REQUESTS</b><br/>PAID = {today}"]:::kept
  n11(["<b>Done</b><br/>{amount} for {what} is paid"]):::out
  n1 --> n2
  n2 --> n3
  n3 -->|no| n4
  n3 -->|yes| n5
  n5 --> n6
  n6 -->|no| n7
  n6 -->|yes| n8
  n8 -->|no| n9
  n8 -->|yes| n10
  n10 --> n11
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>
