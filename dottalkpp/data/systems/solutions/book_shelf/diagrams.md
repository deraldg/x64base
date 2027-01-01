# Classroom book shelf: diagrams

Drawn from `solution.yaml` by `solution.py`. Change that file, not this one.
Say which diagram you mean by its anchor, the word that starts with `DIAG-`. It stays the same when the diagram is drawn again.

<a id="DIAG-BOOKSHELF-DATA"></a>
## What is kept

`DIAG-BOOKSHELF-DATA` Is everything we must remember here?

```mermaid
flowchart LR
  BOOKS[("<b>Books</b><br/>Number<br/>Title<br/>Author")]:::kept
  READERS[("<b>Readers</b><br/>Number<br/>Name")]:::kept
  LOANS[("<b>Loans</b><br/>Loan<br/>Book<br/>Reader<br/>Lent<br/>Back, may be empty")]:::kept
  LOANS ---|"Book"| BOOKS
  LOANS ---|"Reader"| READERS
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
  BOOKS {
    text4 BOOK PK "Number"
    text40 TITLE  "Title"
    text30 AUTHOR  "Author"
  }
  READERS {
    text4 READER PK "Number"
    text30 NAME  "Name"
  }
  LOANS {
    whole LOAN PK "Loan"
    text4 BOOK FK "Book"
    text4 READER FK "Reader"
    date LENT  "Lent"
    date BACK  "Back, may be empty"
  }
  BOOKS ||--o{ LOANS : BOOK
  READERS ||--o{ LOANS : READER
```

</details>

<a id="DIAG-BOOKSHELF-FLOW"></a>
## How the work goes

`DIAG-BOOKSHELF-FLOW` Is this how the work goes?

```mermaid
flowchart LR
  subgraph IN["<b>What goes in</b>"]
    F_LEND(["<b>Lend a book</b>"]):::form
    F_RETURN(["<b>Book came back</b>"]):::form
    F_NEW_BOOK(["<b>A new book</b>"]):::form
    F_NEW_READER(["<b>A new reader</b>"]):::form
  end
  subgraph KEPT["<b>What is kept</b>"]
    T_BOOKS[("<b>Books</b>")]:::kept
    T_READERS[("<b>Readers</b>")]:::kept
    T_LOANS[("<b>Loans</b>")]:::kept
  end
  subgraph OUT["<b>What comes out</b>"]
    O_OUT["<b>Out now</b><br/>with Books, Readers"]:::out
    O_POPULAR["<b>Most borrowed</b><br/>with Books"]:::out
  end
  F_LEND ==>|adds| T_LOANS
  F_RETURN ==>|changes| T_LOANS
  F_NEW_BOOK ==>|adds| T_BOOKS
  F_NEW_READER ==>|adds| T_READERS
  T_LOANS --> O_OUT
  T_LOANS --> O_POPULAR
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
    F_LEND(["<b>LEND</b><br/>reads BOOKS, READERS"]):::form
    F_RETURN(["<b>RETURN</b>"]):::form
    F_NEW_BOOK(["<b>NEW_BOOK</b>"]):::form
    F_NEW_READER(["<b>NEW_READER</b>"]):::form
  end
  subgraph KEPT["<b>What is kept</b>"]
    T_BOOKS[("<b>BOOKS</b>")]:::kept
    T_READERS[("<b>READERS</b>")]:::kept
    T_LOANS[("<b>LOANS</b>")]:::kept
  end
  subgraph OUT["<b>What comes out</b>"]
    O_OUT["<b>OUT</b><br/>with BOOKS, READERS"]:::out
    O_POPULAR["<b>POPULAR</b><br/>with BOOKS"]:::out
  end
  F_LEND ==>|adds| T_LOANS
  F_RETURN ==>|changes| T_LOANS
  F_NEW_BOOK ==>|adds| T_BOOKS
  F_NEW_READER ==>|adds| T_READERS
  T_LOANS --> O_OUT
  T_LOANS --> O_POPULAR
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-BOOKSHELF-SCREENS"></a>
## What you see

`DIAG-BOOKSHELF-SCREENS` Can you find what you need?

```mermaid
flowchart LR
  START(["<b>Classroom book shelf</b>"]):::step
  O_OUT["<b>Out now</b><br/>Loan | Book | Who has it | Lent | Due<br/>| State"]:::out
  O_POPULAR["<b>Most borrowed</b><br/>Number | Book | Times borrowed"]:::out
  F_LEND(["<b>Lend a book</b><br/>Book, picked from a list<br/>Reader, picked from a list<br/>Day"]):::form
  F_RETURN(["<b>Book came back</b><br/>Loan, picked from a list<br/>Day"]):::form
  F_NEW_BOOK(["<b>A new book</b><br/>Number, such as B007<br/>Title<br/>Author"]):::form
  F_NEW_READER(["<b>A new reader</b><br/>Number, such as R005<br/>Name"]):::form
  START -->|opens on| O_OUT
  START -->|menu Reports| O_POPULAR
  O_OUT -->|"button Lend it"| F_LEND
  O_OUT -->|"button It is back"| F_RETURN
  O_OUT -->|"button Add it"| F_NEW_BOOK
  O_OUT -->|"button Add them"| F_NEW_READER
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
  START(["<b>Classroom book shelf</b>"]):::step
  O_OUT["<b>OUT</b><br/>LOAN | TITLE | NAME | LENT | DUE |<br/>STATE"]:::out
  O_POPULAR["<b>POPULAR</b><br/>BOOK | TITLE | TIMES"]:::out
  F_LEND(["<b>LEND</b><br/>BOOK: choice ON_SHELF<br/>READER: choice ALL_READERS<br/>DAY: date"]):::form
  F_RETURN(["<b>RETURN</b><br/>LOAN: choice OUT_NOW<br/>DAY: date"]):::form
  F_NEW_BOOK(["<b>NEW_BOOK</b><br/>BOOK: text<br/>TITLE: text<br/>AUTHOR: text"]):::form
  F_NEW_READER(["<b>NEW_READER</b><br/>READER: text<br/>NAME: text"]):::form
  START -->|opens on| O_OUT
  START -->|menu Reports| O_POPULAR
  O_OUT -->|"button LEND"| F_LEND
  O_OUT -->|"button RETURN"| F_RETURN
  O_OUT -->|"button NEW_BOOK"| F_NEW_BOOK
  O_OUT -->|"button NEW_READER"| F_NEW_READER
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-BOOKSHELF-LEND"></a>
## Lend a book

`DIAG-BOOKSHELF-LEND` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>Lend a book</b><br/>Book<br/>Reader<br/>Day"]):::form
  n2["<b>Look up</b><br/>title: Title in Books<br/>name: Name in Readers"]:::step
  n3{{"None in Loans with this Book, Back<br/>empty?"}}:::ask
  n4["<b>Refused</b><br/>[title] is already out"]:::no
  n5{{"Fewer than 2 in Loans with this<br/>Reader, Back empty?"}}:::ask
  n6["<b>Refused</b><br/>[name] already has 2 books, and that<br/>is the most"]:::no
  n7["<b>Keep a new row in Loans</b><br/>Loan = the next number<br/>Book<br/>Reader<br/>Lent = [Day]"]:::kept
  n8(["<b>Done</b><br/>[name] has [title] for 14 days"]):::out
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
  n1(["<b>LEND</b><br/>BOOK: text<br/>READER: text<br/>DAY: date"]):::form
  n2["<b>Look up</b><br/>title: TITLE in BOOKS<br/>name: NAME in READERS"]:::step
  n3{{"None in LOANS with BOOK = {BOOK}, BACK<br/>empty?"}}:::ask
  n4["<b>Refused</b><br/>{title} is already out"]:::no
  n5{{"Fewer than MOST (2) in LOANS with<br/>READER = {READER}, BACK empty?"}}:::ask
  n6["<b>Refused</b><br/>{name} already has MOST (2) books, and<br/>that is the most"]:::no
  n7["<b>Keep a new row in LOANS</b><br/>LOAN = the next number<br/>BOOK = {BOOK}<br/>READER = {READER}<br/>LENT = {DAY}"]:::kept
  n8(["<b>Done</b><br/>{name} has {title} for DAYS (14) days"]):::out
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

<a id="DIAG-BOOKSHELF-RETURN"></a>
## Book came back

`DIAG-BOOKSHELF-RETURN` Would you refuse this too?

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

<a id="DIAG-BOOKSHELF-NEW_BOOK"></a>
## A new book

`DIAG-BOOKSHELF-NEW_BOOK` Is this what must happen?

```mermaid
flowchart TB
  n1(["<b>A new book</b><br/>Number, such as B007<br/>Title<br/>Author"]):::form
  n2["<b>Keep a new row in Books</b><br/>Number = [Number, such as B007]<br/>Title<br/>Author"]:::kept
  n3(["<b>Done</b><br/>[Title] is on the shelf"]):::out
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
  n1(["<b>NEW_BOOK</b><br/>BOOK: text<br/>TITLE: text<br/>AUTHOR: text"]):::form
  n2["<b>Keep a new row in BOOKS</b><br/>BOOK = {BOOK}<br/>TITLE = {TITLE}<br/>AUTHOR = {AUTHOR}"]:::kept
  n3(["<b>Done</b><br/>{TITLE} is on the shelf"]):::out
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

<a id="DIAG-BOOKSHELF-NEW_READER"></a>
## A new reader

`DIAG-BOOKSHELF-NEW_READER` Is this what must happen?

```mermaid
flowchart TB
  n1(["<b>A new reader</b><br/>Number, such as R005<br/>Name"]):::form
  n2["<b>Keep a new row in Readers</b><br/>Number = [Number, such as R005]<br/>Name"]:::kept
  n3(["<b>Done</b><br/>[Name] may borrow now"]):::out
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
  n1(["<b>NEW_READER</b><br/>READER: text<br/>NAME: text"]):::form
  n2["<b>Keep a new row in READERS</b><br/>READER = {READER}<br/>NAME = {NAME}"]:::kept
  n3(["<b>Done</b><br/>{NAME} may borrow now"]):::out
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
