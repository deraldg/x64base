# Library from old files: diagrams

Drawn from `solution.yaml` by `solution.py`. Change that file, not this one.
Say which diagram you mean by its anchor, the word that starts with `DIAG-`. It stays the same when the diagram is drawn again.

<a id="DIAG-OLDLIBRARY-DATA"></a>
## What is kept

`DIAG-OLDLIBRARY-DATA` Is everything we must remember here?

```mermaid
flowchart LR
  MEMBERS[("<b>Members</b><br/>Number<br/>Name<br/>Joined<br/>Owes, may be empty<br/>Kind")]:::kept
  BOOKS[("<b>Books</b><br/>Number<br/>Title<br/>Author<br/>Bought, may be empty<br/>Price")]:::kept
  LOANS[("<b>Loans</b><br/>Loan<br/>Member<br/>Book<br/>Lent<br/>Back, may be empty")]:::kept
  LOANS ---|"Member"| MEMBERS
  LOANS ---|"Book"| BOOKS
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
  MEMBERS {
    whole MEMBER PK "Number"
    text30 NAME  "Name"
    date JOINED  "Joined"
    money OWES  "Owes, may be empty"
    text8 KIND  "Kind"
  }
  BOOKS {
    text6 BOOK PK "Number"
    text30 TITLE  "Title"
    text20 AUTHOR  "Author"
    date BOUGHT  "Bought, may be empty"
    money PRICE  "Price"
  }
  LOANS {
    whole LOAN PK "Loan"
    whole MEMBER FK "Member"
    text6 BOOK FK "Book"
    date LENT  "Lent"
    date BACK  "Back, may be empty"
  }
  MEMBERS ||--o{ LOANS : MEMBER
  BOOKS ||--o{ LOANS : BOOK
```

</details>

<a id="DIAG-OLDLIBRARY-FLOW"></a>
## How the work goes

`DIAG-OLDLIBRARY-FLOW` Is this how the work goes?

```mermaid
flowchart LR
  subgraph IN["<b>What goes in</b>"]
    F_LEND(["<b>Lend a book</b>"]):::form
    F_RETURN(["<b>Book came back</b>"]):::form
    F_GIVE_BOOKS(["<b>Books for the old program</b>"]):::form
    F_GIVE_OUT(["<b>What a member has out</b>"]):::form
    F_NEW_BOOK(["<b>A new book</b>"]):::form
    F_NEW_MEMBER(["<b>A new member</b>"]):::form
  end
  subgraph KEPT["<b>What is kept</b>"]
    T_MEMBERS[("<b>Members</b>")]:::kept
    T_BOOKS[("<b>Books</b>")]:::kept
    T_LOANS[("<b>Loans</b>")]:::kept
  end
  subgraph OUT["<b>What comes out</b>"]
    O_OUT["<b>Out now</b><br/>with Books, Members"]:::out
    O_OWING["<b>Who owes</b>"]:::out
    O_SHELF["<b>Books</b>"]:::out
    X1[/"<b>File BOOKS_[today].DAT</b>"/]:::out
    X2[/"<b>File out_[Member].csv</b>"/]:::out
  end
  F_LEND ==>|adds| T_LOANS
  F_RETURN ==>|changes| T_LOANS
  F_NEW_BOOK ==>|adds| T_BOOKS
  F_NEW_MEMBER ==>|adds| T_MEMBERS
  T_LOANS --> O_OUT
  T_MEMBERS --> O_OWING
  T_BOOKS --> O_SHELF
  F_GIVE_BOOKS -->|makes| X1
  F_GIVE_OUT -->|makes| X2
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
    F_LEND(["<b>LEND</b><br/>reads BOOKS, MEMBERS"]):::form
    F_RETURN(["<b>RETURN</b>"]):::form
    F_GIVE_BOOKS(["<b>GIVE_BOOKS</b><br/>reads BOOKS"]):::form
    F_GIVE_OUT(["<b>GIVE_OUT</b><br/>reads MEMBERS, LOANS"]):::form
    F_NEW_BOOK(["<b>NEW_BOOK</b>"]):::form
    F_NEW_MEMBER(["<b>NEW_MEMBER</b>"]):::form
  end
  subgraph KEPT["<b>What is kept</b>"]
    T_MEMBERS[("<b>MEMBERS</b>")]:::kept
    T_BOOKS[("<b>BOOKS</b>")]:::kept
    T_LOANS[("<b>LOANS</b>")]:::kept
  end
  subgraph OUT["<b>What comes out</b>"]
    O_OUT["<b>OUT</b><br/>with BOOKS, MEMBERS"]:::out
    O_OWING["<b>OWING</b>"]:::out
    O_SHELF["<b>SHELF</b>"]:::out
    X1[/"<b>File BOOKS_{today}.DAT</b>"/]:::out
    X2[/"<b>File out_{MEMBER}.csv</b>"/]:::out
  end
  F_LEND ==>|adds| T_LOANS
  F_RETURN ==>|changes| T_LOANS
  F_NEW_BOOK ==>|adds| T_BOOKS
  F_NEW_MEMBER ==>|adds| T_MEMBERS
  T_LOANS --> O_OUT
  T_MEMBERS --> O_OWING
  T_BOOKS --> O_SHELF
  F_GIVE_BOOKS -->|makes| X1
  F_GIVE_OUT -->|makes| X2
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-OLDLIBRARY-SCREENS"></a>
## What you see

`DIAG-OLDLIBRARY-SCREENS` Can you find what you need?

```mermaid
flowchart LR
  START(["<b>Library from old files</b>"]):::step
  O_OUT["<b>Out now</b><br/>Loan | Book | Who has it | Lent | Due"]:::out
  O_OWING["<b>Who owes</b><br/>Number | Name | Kind | Owes"]:::out
  O_SHELF["<b>Books</b><br/>Number | Title | Bought | Price"]:::out
  F_LEND(["<b>Lend a book</b><br/>Book, picked from a list<br/>Member, picked from a list<br/>Day"]):::form
  F_RETURN(["<b>Book came back</b><br/>Loan, picked from a list<br/>Day"]):::form
  F_GIVE_BOOKS(["<b>Books for the old program</b>"]):::form
  F_GIVE_OUT(["<b>What a member has out</b><br/>Member, picked from a list"]):::form
  F_NEW_BOOK(["<b>A new book</b><br/>Number, such as 000099<br/>Title<br/>Author<br/>Bought<br/>Price"]):::form
  F_NEW_MEMBER(["<b>A new member</b><br/>Name<br/>Kind, picked from a list"]):::form
  START -->|opens on| O_OUT
  START -->|menu Reports| O_OWING
  START -->|menu Reports| O_SHELF
  O_OUT -->|"button Lend it"| F_LEND
  O_OUT -->|"button It is back"| F_RETURN
  O_OUT -->|"button Add it"| F_NEW_BOOK
  O_OUT -->|"button Add them"| F_NEW_MEMBER
  START -->|menu Do| F_GIVE_BOOKS
  START -->|menu Do| F_GIVE_OUT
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
  START(["<b>Library from old files</b>"]):::step
  O_OUT["<b>OUT</b><br/>LOAN | TITLE | NAME | LENT | DUE"]:::out
  O_OWING["<b>OWING</b><br/>MEMBER | NAME | KIND | OWES"]:::out
  O_SHELF["<b>SHELF</b><br/>BOOK | TITLE | BOUGHT | PRICE"]:::out
  F_LEND(["<b>LEND</b><br/>BOOK: choice ON_SHELF<br/>MEMBER: choice ALL_MEMBERS<br/>DAY: date"]):::form
  F_RETURN(["<b>RETURN</b><br/>LOAN: choice OUT_NOW<br/>DAY: date"]):::form
  F_GIVE_BOOKS(["<b>GIVE_BOOKS</b>"]):::form
  F_GIVE_OUT(["<b>GIVE_OUT</b><br/>MEMBER: choice ALL_MEMBERS"]):::form
  F_NEW_BOOK(["<b>NEW_BOOK</b><br/>BOOK: text<br/>TITLE: text<br/>AUTHOR: text<br/>BOUGHT: date<br/>PRICE: number"]):::form
  F_NEW_MEMBER(["<b>NEW_MEMBER</b><br/>NAME: text<br/>KIND: choice KINDS"]):::form
  START -->|opens on| O_OUT
  START -->|menu Reports| O_OWING
  START -->|menu Reports| O_SHELF
  O_OUT -->|"button LEND"| F_LEND
  O_OUT -->|"button RETURN"| F_RETURN
  O_OUT -->|"button NEW_BOOK"| F_NEW_BOOK
  O_OUT -->|"button NEW_MEMBER"| F_NEW_MEMBER
  START -->|menu Do| F_GIVE_BOOKS
  START -->|menu Do| F_GIVE_OUT
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-OLDLIBRARY-LEND"></a>
## Lend a book

`DIAG-OLDLIBRARY-LEND` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>Lend a book</b><br/>Book<br/>Member<br/>Day"]):::form
  n2["<b>Look up</b><br/>title: Title in Books<br/>name: Name in Members"]:::step
  n3{{"None in Loans with this Book, Back<br/>empty?"}}:::ask
  n4["<b>Refused</b><br/>[title] is already out"]:::no
  n5["<b>Keep a new row in Loans</b><br/>Loan = the next number<br/>Member<br/>Book<br/>Lent = [Day]"]:::kept
  n6(["<b>Done</b><br/>[name] has [title] for 21 days"]):::out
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
  n1(["<b>LEND</b><br/>BOOK: text<br/>MEMBER: whole<br/>DAY: date"]):::form
  n2["<b>Look up</b><br/>title: TITLE in BOOKS<br/>name: NAME in MEMBERS"]:::step
  n3{{"None in LOANS with BOOK = {BOOK}, BACK<br/>empty?"}}:::ask
  n4["<b>Refused</b><br/>{title} is already out"]:::no
  n5["<b>Keep a new row in LOANS</b><br/>LOAN = the next number<br/>MEMBER = {MEMBER}<br/>BOOK = {BOOK}<br/>LENT = {DAY}"]:::kept
  n6(["<b>Done</b><br/>{name} has {title} for DAYS (21) days"]):::out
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

<a id="DIAG-OLDLIBRARY-RETURN"></a>
## Book came back

`DIAG-OLDLIBRARY-RETURN` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>Book came back</b><br/>Loan<br/>Day"]):::form
  n2["<b>Look up</b><br/>back: Back in Loans<br/>lent: Lent in Loans"]:::step
  n3{{"[back] is empty?"}}:::ask
  n4["<b>Refused</b><br/>That loan is already back"]:::no
  n5{{"[Day] at least [lent]?"}}:::ask
  n6["<b>Refused</b><br/>It cannot come back before it was lent"]:::no
  n7["<b>Change Loans</b><br/>Back = [Day]"]:::kept
  n8(["<b>Done</b><br/>Loan [Loan] is back"]):::out
  n1 --> n2
  n2 --> n3
  n3 -->|no| n4
  n3 -->|yes| n5
  n5 -->|no| n6
  n5 -->|yes| n7
  n7 --> n8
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
  n1(["<b>RETURN</b><br/>LOAN: whole<br/>DAY: date"]):::form
  n2["<b>Look up</b><br/>back: BACK in LOANS<br/>lent: LENT in LOANS"]:::step
  n3{{"{back} is empty?"}}:::ask
  n4["<b>Refused</b><br/>That loan is already back"]:::no
  n5{{"{DAY} at least {lent}?"}}:::ask
  n6["<b>Refused</b><br/>It cannot come back before it was lent"]:::no
  n7["<b>Change LOANS</b><br/>BACK = {DAY}"]:::kept
  n8(["<b>Done</b><br/>Loan {LOAN} is back"]):::out
  n1 --> n2
  n2 --> n3
  n3 -->|no| n4
  n3 -->|yes| n5
  n5 -->|no| n6
  n5 -->|yes| n7
  n7 --> n8
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-OLDLIBRARY-GIVE_BOOKS"></a>
## Books for the old program

`DIAG-OLDLIBRARY-GIVE_BOOKS` Is this what must happen?

```mermaid
flowchart TB
  n1(["<b>Books for the old program</b>"]):::form
  n2["<b>Make the file BOOKS_[today].DAT</b><br/>rows of Books"]:::out
  n3(["<b>Done</b><br/>The books are ready for the old<br/>program."]):::out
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
  n1(["<b>GIVE_BOOKS</b>"]):::form
  n2["<b>Make the file BOOKS_{today}.DAT</b><br/>rows of BOOKS"]:::out
  n3(["<b>Done</b><br/>The books are ready for the old<br/>program."]):::out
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

<a id="DIAG-OLDLIBRARY-GIVE_OUT"></a>
## What a member has out

`DIAG-OLDLIBRARY-GIVE_OUT` Is this what must happen?

```mermaid
flowchart TB
  n1(["<b>What a member has out</b><br/>Member"]):::form
  n2["<b>Look up</b><br/>name: Name in Members"]:::step
  n3["<b>Make the file out_[Member].csv</b><br/>rows of Loans<br/>this Member, Back empty"]:::out
  n4(["<b>Done</b><br/>What [name] has out is in a file."]):::out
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
  n1(["<b>GIVE_OUT</b><br/>MEMBER: whole"]):::form
  n2["<b>Look up</b><br/>name: NAME in MEMBERS"]:::step
  n3["<b>Make the file out_{MEMBER}.csv</b><br/>rows of LOANS<br/>MEMBER = {MEMBER}, BACK empty"]:::out
  n4(["<b>Done</b><br/>What {name} has out is in a file."]):::out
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

<a id="DIAG-OLDLIBRARY-NEW_BOOK"></a>
## A new book

`DIAG-OLDLIBRARY-NEW_BOOK` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>A new book</b><br/>Number, such as 000099<br/>Title<br/>Author<br/>Bought<br/>Price"]):::form
  n2{{"[Price] at least 0?"}}:::ask
  n3["<b>Refused</b><br/>A price cannot be below 0"]:::no
  n4["<b>Keep a new row in Books</b><br/>Number = [Number, such as 000099]<br/>Title<br/>Author<br/>Bought<br/>Price"]:::kept
  n5(["<b>Done</b><br/>[Title] can be lent now"]):::out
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
  n1(["<b>NEW_BOOK</b><br/>BOOK: text<br/>TITLE: text<br/>AUTHOR: text<br/>BOUGHT: date<br/>PRICE: money"]):::form
  n2{{"{PRICE} at least 0?"}}:::ask
  n3["<b>Refused</b><br/>A price cannot be below 0"]:::no
  n4["<b>Keep a new row in BOOKS</b><br/>BOOK = {BOOK}<br/>TITLE = {TITLE}<br/>AUTHOR = {AUTHOR}<br/>BOUGHT = {BOUGHT}<br/>PRICE = {PRICE}"]:::kept
  n5(["<b>Done</b><br/>{TITLE} can be lent now"]):::out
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

<a id="DIAG-OLDLIBRARY-NEW_MEMBER"></a>
## A new member

`DIAG-OLDLIBRARY-NEW_MEMBER` Is this what must happen?

```mermaid
flowchart TB
  n1(["<b>A new member</b><br/>Name<br/>Kind"]):::form
  n2["<b>Keep a new row in Members</b><br/>Number = the next number<br/>Name<br/>Joined = [today]<br/>Kind"]:::kept
  n3(["<b>Done</b><br/>[Name] is member [the new number]"]):::out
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
  n1(["<b>NEW_MEMBER</b><br/>NAME: text<br/>KIND: text"]):::form
  n2["<b>Keep a new row in MEMBERS</b><br/>MEMBER = the next number<br/>NAME = {NAME}<br/>JOINED = {today}<br/>KIND = {KIND}"]:::kept
  n3(["<b>Done</b><br/>{NAME} is member {new MEMBERS.MEMBER}"]):::out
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
