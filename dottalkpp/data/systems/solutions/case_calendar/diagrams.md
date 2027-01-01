# Case calendar: diagrams

Drawn from `solution.yaml` by `solution.py`. Change that file, not this one.
Say which diagram you mean by its anchor, the word that starts with `DIAG-`. It stays the same when the diagram is drawn again.

<a id="DIAG-CASECALENDAR-DATA"></a>
## What is kept

`DIAG-CASECALENDAR-DATA` Is everything we must remember here?

```mermaid
flowchart LR
  PEOPLE[("<b>People</b><br/>Number<br/>Name<br/>May see names<br/>Account on the computer, may be empty")]:::kept
  TREES[("<b>Trees</b><br/>Tree")]:::kept
  CLOCK[("<b>Clock</b><br/>Time<br/>Shown as")]:::kept
  KINDS[("<b>Kinds</b><br/>Kind<br/>Shown as")]:::kept
  SIZES[("<b>Sizes</b><br/>Children")]:::kept
  CASES[("<b>Cases</b><br/>Number<br/>Case<br/>Mine since<br/>Closed on, may be empty<br/>Name, may be empty")]:::kept
  CHILDREN[("<b>Children</b><br/>Number here<br/>Case number<br/>Child<br/>In the case since<br/>No longer since, may be empty<br/>Name, may be empty")]:::kept
  EVENTS[("<b>Events</b><br/>Number<br/>Kind<br/>Case number, may be empty<br/>Day<br/>Time, may be empty<br/>For court day number, may be empty<br/>Done on, may be empty<br/>Minutes, may be empty<br/>Miles, may be empty")]:::kept
  SEEN[("<b>Seen</b><br/>Number<br/>Visit<br/>Child<br/>Seen on")]:::kept
  CASES ---|"Case"| TREES
  CHILDREN ---|"Case number"| CASES
  EVENTS ---|"Kind"| KINDS
  EVENTS ---|"Case number"| CASES
  EVENTS ---|"Time"| CLOCK
  SEEN ---|"Visit"| EVENTS
  SEEN ---|"Child"| CHILDREN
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
    text1 NAMES  "May see names"
    text40 ACCOUNT  "Account on the computer, may be empty"
  }
  TREES {
    text10 TREE PK "Tree"
  }
  CLOCK {
    text5 CLOCK PK "Time"
    text8 SHOWN  "Shown as"
  }
  KINDS {
    text6 KIND PK "Kind"
    text20 NAME  "Shown as"
  }
  SIZES {
    whole NR PK "Children"
  }
  CASES {
    whole CASE_NO PK "Number"
    text10 TREE FK "Case"
    date OPENED  "Mine since"
    date CLOSED  "Closed on, may be empty"
    text30 NAME  "Name, may be empty"
  }
  TREES ||--o{ CASES : TREE
  CHILDREN {
    whole CHILD PK "Number here"
    whole CASE_NO FK "Case number"
    whole NR  "Child"
    date SINCE  "In the case since"
    date GONE  "No longer since, may be empty"
    text30 NAME  "Name, may be empty"
  }
  CASES ||--o{ CHILDREN : CASE_NO
  EVENTS {
    whole EVENT PK "Number"
    text6 KIND FK "Kind"
    whole CASE_NO FK "Case number, may be empty"
    date DAY  "Day"
    text5 CLOCK FK "Time, may be empty"
    whole HEARING  "For court day number, may be empty"
    date DONE  "Done on, may be empty"
    whole MINUTES  "Minutes, may be empty"
    whole MILES  "Miles, may be empty"
  }
  KINDS ||--o{ EVENTS : KIND
  CASES ||--o{ EVENTS : CASE_NO
  CLOCK ||--o{ EVENTS : CLOCK
  SEEN {
    whole SEEN PK "Number"
    whole EVENT FK "Visit"
    whole CHILD FK "Child"
    date DAY  "Seen on"
  }
  EVENTS ||--o{ SEEN : EVENT
  CHILDREN ||--o{ SEEN : CHILD
```

</details>

<a id="DIAG-CASECALENDAR-FLOW"></a>
## How the work goes

`DIAG-CASECALENDAR-FLOW` Is this how the work goes?

```mermaid
flowchart LR
  subgraph IN["<b>What goes in</b>"]
    F_VISIT(["<b>Plan a visit</b>"]):::form
    F_COURT(["<b>A court day</b>"]):::form
    F_REPORT(["<b>Another report</b>"]):::form
    F_MEET(["<b>Meet supervisor</b>"]):::form
    F_DONE(["<b>It is done</b>"]):::form
    F_MOVE(["<b>Move it</b>"]):::form
    F_CANCEL(["<b>Call it off</b>"]):::form
    F_NEW_CASE(["<b>A new case</b>"]):::form
    F_NEW_CHILD(["<b>One more child</b>"]):::form
    F_NAME_CASE(["<b>Name a case</b>"]):::form
    F_NAME_CHILD(["<b>Name a child</b>"]):::form
    F_CHILD_OUT(["<b>A child is out</b>"]):::form
    F_CLOSE_CASE(["<b>Close a case</b>"]):::form
    F_FORGET(["<b>Take a case out</b>"]):::form
    F_HOURS(["<b>Add up my hours</b>"]):::form
    F_SHEET(["<b>Print my month</b>"]):::form
    F_GOOGLE(["<b>To my Google calendar</b>"]):::form
  end
  subgraph KEPT["<b>What is kept</b>"]
    T_PEOPLE[("<b>People</b>")]:::kept
    T_TREES[("<b>Trees</b>")]:::kept
    T_CLOCK[("<b>Clock</b>")]:::kept
    T_KINDS[("<b>Kinds</b>")]:::kept
    T_SIZES[("<b>Sizes</b>")]:::kept
    T_CASES[("<b>Cases</b>")]:::kept
    T_CHILDREN[("<b>Children</b>")]:::kept
    T_EVENTS[("<b>Events</b>")]:::kept
    T_SEEN[("<b>Seen</b>")]:::kept
  end
  subgraph OUT["<b>What comes out</b>"]
    O_COMING["<b>What comes next</b><br/>with Kinds, Clock"]:::out
    O_MINE["<b>My cases</b>"]:::out
    O_LOG["<b>What I did</b><br/>with Kinds"]:::out
    O_AGENDA["<b>For my Google calendar</b><br/>with Kinds"]:::out
    X1[/"<b>Paper Hours and miles, [First day] to</b><br/><b>[Last day]</b>"/]:::out
    X2[/"<b>Google calendar Case calendar</b>"/]:::out
  end
  F_VISIT ==>|adds| T_EVENTS
  F_COURT ==>|adds| T_EVENTS
  F_REPORT ==>|adds| T_EVENTS
  F_MEET ==>|adds| T_EVENTS
  F_DONE ==>|changes| T_EVENTS
  F_DONE ==>|adds| T_SEEN
  F_MOVE ==>|changes| T_EVENTS
  F_CANCEL ==>|removes| T_EVENTS
  F_NEW_CASE ==>|adds| T_CASES
  F_NEW_CASE ==>|adds| T_CHILDREN
  F_NEW_CHILD ==>|adds| T_CHILDREN
  F_NAME_CASE ==>|changes| T_CASES
  F_NAME_CHILD ==>|changes| T_CHILDREN
  F_CHILD_OUT ==>|changes| T_CHILDREN
  F_CLOSE_CASE ==>|changes| T_CASES
  F_FORGET ==>|removes| T_SEEN
  F_FORGET ==>|removes| T_EVENTS
  F_FORGET ==>|changes, removes| T_CHILDREN
  F_FORGET ==>|changes, removes| T_CASES
  T_EVENTS --> O_COMING
  T_CASES --> O_COMING
  T_CHILDREN --> O_MINE
  T_CASES --> O_MINE
  T_SEEN --> O_MINE
  T_EVENTS --> O_MINE
  T_EVENTS --> O_LOG
  T_CASES --> O_LOG
  T_EVENTS --> O_AGENDA
  T_CASES --> O_AGENDA
  F_SHEET -->|makes| X1
  F_GOOGLE -->|makes| X2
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
    F_VISIT(["<b>VISIT</b><br/>reads CASES, KINDS, CLOCK"]):::form
    F_COURT(["<b>COURT</b><br/>reads CASES, KINDS, CLOCK"]):::form
    F_REPORT(["<b>REPORT</b><br/>reads CASES, KINDS"]):::form
    F_MEET(["<b>MEET</b><br/>reads KINDS, CLOCK"]):::form
    F_DONE(["<b>DONE</b><br/>reads CHILDREN"]):::form
    F_MOVE(["<b>MOVE</b><br/>reads CLOCK"]):::form
    F_CANCEL(["<b>CANCEL</b><br/>reads SEEN"]):::form
    F_NEW_CASE(["<b>NEW_CASE</b><br/>reads TREES, SIZES"]):::form
    F_NEW_CHILD(["<b>NEW_CHILD</b><br/>reads CASES"]):::form
    F_NAME_CASE(["<b>NAME_CASE</b><br/>reads PEOPLE"]):::form
    F_NAME_CHILD(["<b>NAME_CHILD</b><br/>reads PEOPLE, CASES"]):::form
    F_CHILD_OUT(["<b>CHILD_OUT</b>"]):::form
    F_CLOSE_CASE(["<b>CLOSE_CASE</b><br/>reads EVENTS"]):::form
    F_FORGET(["<b>FORGET</b>"]):::form
    F_HOURS(["<b>HOURS</b><br/>reads EVENTS"]):::form
    F_SHEET(["<b>SHEET</b><br/>reads EVENTS, KINDS, CASES"]):::form
    F_GOOGLE(["<b>GOOGLE</b><br/>reads EVENTS, KINDS, CASES"]):::form
  end
  subgraph KEPT["<b>What is kept</b>"]
    T_PEOPLE[("<b>PEOPLE</b>")]:::kept
    T_TREES[("<b>TREES</b>")]:::kept
    T_CLOCK[("<b>CLOCK</b>")]:::kept
    T_KINDS[("<b>KINDS</b>")]:::kept
    T_SIZES[("<b>SIZES</b>")]:::kept
    T_CASES[("<b>CASES</b>")]:::kept
    T_CHILDREN[("<b>CHILDREN</b>")]:::kept
    T_EVENTS[("<b>EVENTS</b>")]:::kept
    T_SEEN[("<b>SEEN</b>")]:::kept
  end
  subgraph OUT["<b>What comes out</b>"]
    O_COMING["<b>COMING</b><br/>with KINDS, CLOCK"]:::out
    O_MINE["<b>MINE</b>"]:::out
    O_LOG["<b>LOG</b><br/>with KINDS"]:::out
    O_AGENDA["<b>AGENDA</b><br/>with KINDS"]:::out
    X1[/"<b>Paper Hours and miles, {SINCE} to</b><br/><b>{UNTIL}</b>"/]:::out
    X2[/"<b>Google calendar Case calendar</b>"/]:::out
  end
  F_VISIT ==>|adds| T_EVENTS
  F_COURT ==>|adds| T_EVENTS
  F_REPORT ==>|adds| T_EVENTS
  F_MEET ==>|adds| T_EVENTS
  F_DONE ==>|changes| T_EVENTS
  F_DONE ==>|adds| T_SEEN
  F_MOVE ==>|changes| T_EVENTS
  F_CANCEL ==>|removes| T_EVENTS
  F_NEW_CASE ==>|adds| T_CASES
  F_NEW_CASE ==>|adds| T_CHILDREN
  F_NEW_CHILD ==>|adds| T_CHILDREN
  F_NAME_CASE ==>|changes| T_CASES
  F_NAME_CHILD ==>|changes| T_CHILDREN
  F_CHILD_OUT ==>|changes| T_CHILDREN
  F_CLOSE_CASE ==>|changes| T_CASES
  F_FORGET ==>|removes| T_SEEN
  F_FORGET ==>|removes| T_EVENTS
  F_FORGET ==>|changes, removes| T_CHILDREN
  F_FORGET ==>|changes, removes| T_CASES
  T_EVENTS --> O_COMING
  T_CASES --> O_COMING
  T_CHILDREN --> O_MINE
  T_CASES --> O_MINE
  T_SEEN --> O_MINE
  T_EVENTS --> O_MINE
  T_EVENTS --> O_LOG
  T_CASES --> O_LOG
  T_EVENTS --> O_AGENDA
  T_CASES --> O_AGENDA
  F_SHEET -->|makes| X1
  F_GOOGLE -->|makes| X2
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-CASECALENDAR-SCREENS"></a>
## What you see

`DIAG-CASECALENDAR-SCREENS` Can you find what you need?

```mermaid
flowchart LR
  START(["<b>Case calendar</b>"]):::step
  O_COMING["<b>What comes next</b><br/>Number | Day | Time | What | Case |<br/>Name | Days from now | Watch out"]:::out
  O_MINE["<b>My cases</b><br/>Case | Child | Name | Last seen | See<br/>again before | Next visit | Court |<br/>Report due | State"]:::out
  O_LOG["<b>What I did</b><br/>Number | Done on | What | Case |<br/>Minutes | Miles"]:::out
  O_AGENDA["<b>For my Google calendar</b><br/>Number | Day | Starts at | What | Case"]:::out
  F_VISIT(["<b>Plan a visit</b><br/>Case, picked from a list<br/>Day<br/>Time, picked from a list"]):::form
  F_COURT(["<b>A court day</b><br/>Case, picked from a list<br/>Court day<br/>Time, picked from a list<br/>Report due on"]):::form
  F_REPORT(["<b>Another report</b><br/>Case, picked from a list<br/>Due on"]):::form
  F_MEET(["<b>Meet supervisor</b><br/>Day<br/>Time, picked from a list"]):::form
  F_DONE(["<b>It is done</b><br/>What, picked from a list<br/>Done on<br/>Only this child, picked from a list<br/>Minutes<br/>Miles"]):::form
  F_MOVE(["<b>Move it</b><br/>What, picked from a list<br/>New day<br/>New time, picked from a list"]):::form
  F_CANCEL(["<b>Call it off</b><br/>What, picked from a list"]):::form
  F_NEW_CASE(["<b>A new case</b><br/>Call it, picked from a list<br/>Name<br/>How many children, picked from a list<br/>Mine since"]):::form
  F_NEW_CHILD(["<b>One more child</b><br/>Case, picked from a list<br/>Name<br/>In the case since"]):::form
  F_NAME_CASE(["<b>Name a case</b><br/>Case, picked from a list<br/>Name"]):::form
  F_NAME_CHILD(["<b>Name a child</b><br/>Child, picked from a list<br/>Name"]):::form
  F_CHILD_OUT(["<b>A child is out</b><br/>Child, picked from a list"]):::form
  F_CLOSE_CASE(["<b>Close a case</b><br/>Case, picked from a list"]):::form
  F_FORGET(["<b>Take a case out</b><br/>Case, picked from a list<br/>My program has my notes and hours"]):::form
  F_HOURS(["<b>Add up my hours</b><br/>From<br/>Up to and with"]):::form
  F_SHEET(["<b>Print my month</b><br/>First day<br/>Last day"]):::form
  F_GOOGLE(["<b>To my Google calendar</b>"]):::form
  START -->|opens on| O_COMING
  START -->|menu Reports| O_MINE
  START -->|menu Reports| O_LOG
  START -->|menu Reports| O_AGENDA
  O_COMING -->|"button Plan a visit"| F_VISIT
  O_COMING -->|"button Add a court day"| F_COURT
  O_COMING -->|"button Add a report"| F_REPORT
  O_COMING -->|"button Plan a meeting"| F_MEET
  O_COMING -->|"button It is done"| F_DONE
  O_COMING -->|"button Move it"| F_MOVE
  O_COMING -->|"button Call it off"| F_CANCEL
  O_MINE -->|"button A new case"| F_NEW_CASE
  O_MINE -->|"button One more child"| F_NEW_CHILD
  O_MINE -->|"button Save"| F_NAME_CASE
  O_MINE -->|"button Save"| F_NAME_CHILD
  O_MINE -->|"button A child is out"| F_CHILD_OUT
  O_MINE -->|"button Close a case"| F_CLOSE_CASE
  O_MINE -->|"button Take it out"| F_FORGET
  O_LOG -->|"button Add up my hours"| F_HOURS
  O_LOG -->|"button Print my month"| F_SHEET
  O_AGENDA -->|"button Put it on my Google calendar"| F_GOOGLE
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
  START(["<b>Case calendar</b>"]):::step
  O_COMING["<b>COMING</b><br/>EVENT | DAY | SHOWN | WHAT | TREE |<br/>NAME | DAYS | WATCH"]:::out
  O_MINE["<b>MINE</b><br/>TREE | NR | NAME | LAST | SEE_BY |<br/>VISIT | COURT | REPORT | STATE"]:::out
  O_LOG["<b>LOG</b><br/>EVENT | DONE | WHAT | TREE | MINUTES |<br/>MILES"]:::out
  O_AGENDA["<b>AGENDA</b><br/>EVENT | DAY | CLOCK | WHAT | TREE"]:::out
  F_VISIT(["<b>VISIT</b><br/>CASE_NO: choice OPEN_CASES<br/>DAY: date<br/>CLOCK: choice TIMES"]):::form
  F_COURT(["<b>COURT</b><br/>CASE_NO: choice OPEN_CASES<br/>DAY: date<br/>CLOCK: choice TIMES<br/>REPORT: date"]):::form
  F_REPORT(["<b>REPORT</b><br/>CASE_NO: choice OPEN_CASES<br/>DAY: date"]):::form
  F_MEET(["<b>MEET</b><br/>DAY: date<br/>CLOCK: choice TIMES"]):::form
  F_DONE(["<b>DONE</b><br/>EVENT: choice TO_DO<br/>DAY: date<br/>CHILD: choice CHILDREN<br/>MINUTES: number<br/>MILES: number"]):::form
  F_MOVE(["<b>MOVE</b><br/>EVENT: choice TO_DO<br/>DAY: date<br/>CLOCK: choice TIMES"]):::form
  F_CANCEL(["<b>CANCEL</b><br/>EVENT: choice TO_DO"]):::form
  F_NEW_CASE(["<b>NEW_CASE</b><br/>TREE: choice FREE_TREES<br/>NAME: text<br/>NR: choice SIZES<br/>OPENED: date"]):::form
  F_NEW_CHILD(["<b>NEW_CHILD</b><br/>CASE_NO: choice OPEN_CASES<br/>NAME: text<br/>SINCE: date"]):::form
  F_NAME_CASE(["<b>NAME_CASE</b><br/>CASE_NO: choice OPEN_CASES<br/>NAME: text"]):::form
  F_NAME_CHILD(["<b>NAME_CHILD</b><br/>CHILD: choice CHILDREN<br/>NAME: text"]):::form
  F_CHILD_OUT(["<b>CHILD_OUT</b><br/>CHILD: choice CHILDREN"]):::form
  F_CLOSE_CASE(["<b>CLOSE_CASE</b><br/>CASE_NO: choice OPEN_CASES"]):::form
  F_FORGET(["<b>FORGET</b><br/>CASE_NO: choice CLOSED_CASES<br/>GIVEN: check"]):::form
  F_HOURS(["<b>HOURS</b><br/>SINCE: date<br/>UNTIL: date"]):::form
  F_SHEET(["<b>SHEET</b><br/>SINCE: date<br/>UNTIL: date"]):::form
  F_GOOGLE(["<b>GOOGLE</b>"]):::form
  START -->|opens on| O_COMING
  START -->|menu Reports| O_MINE
  START -->|menu Reports| O_LOG
  START -->|menu Reports| O_AGENDA
  O_COMING -->|"button VISIT"| F_VISIT
  O_COMING -->|"button COURT"| F_COURT
  O_COMING -->|"button REPORT"| F_REPORT
  O_COMING -->|"button MEET"| F_MEET
  O_COMING -->|"button DONE"| F_DONE
  O_COMING -->|"button MOVE"| F_MOVE
  O_COMING -->|"button CANCEL"| F_CANCEL
  O_MINE -->|"button NEW_CASE"| F_NEW_CASE
  O_MINE -->|"button NEW_CHILD"| F_NEW_CHILD
  O_MINE -->|"button NAME_CASE"| F_NAME_CASE
  O_MINE -->|"button NAME_CHILD"| F_NAME_CHILD
  O_MINE -->|"button CHILD_OUT"| F_CHILD_OUT
  O_MINE -->|"button CLOSE_CASE"| F_CLOSE_CASE
  O_MINE -->|"button FORGET"| F_FORGET
  O_LOG -->|"button HOURS"| F_HOURS
  O_LOG -->|"button SHEET"| F_SHEET
  O_AGENDA -->|"button GOOGLE"| F_GOOGLE
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-CASECALENDAR-VISIT"></a>
## Plan a visit

`DIAG-CASECALENDAR-VISIT` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>Plan a visit</b><br/>Case<br/>Day<br/>Time"]):::form
  n2["<b>Look up</b><br/>tree: Case in Cases"]:::step
  n3{{"[Day] at least [today] - 60?"}}:::ask
  n4["<b>Refused</b><br/>[Day] is long ago. Look at the year"]:::no
  n5["<b>Count</b><br/>same: number of rows in Events<br/>where this Day, this Time, Done on<br/>empty"]:::step
  n6["<b>Decide</b><br/>watch: WATCH OUT: something else<br/>starts at that time. when [same] more<br/>than 0, else Nothing else starts at<br/>that time."]:::step
  n7["<b>Keep a new row in Events</b><br/>Number = the next number<br/>Kind = VISIT<br/>Case number = [Case]<br/>Day<br/>Time"]:::kept
  n8(["<b>Done</b><br/>Visit for [tree] on [Day]. [watch]"]):::out
  n1 --> n2
  n2 --> n3
  n3 -->|no| n4
  n3 -->|yes| n5
  n5 --> n6
  n6 --> n7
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
  n1(["<b>VISIT</b><br/>CASE_NO: whole<br/>DAY: date<br/>CLOCK: text"]):::form
  n2["<b>Look up</b><br/>tree: TREE in CASES"]:::step
  n3{{"{DAY} at least {today} - BACK (60)?"}}:::ask
  n4["<b>Refused</b><br/>{DAY} is long ago. Look at the year"]:::no
  n5["<b>Count</b><br/>same: number of rows in EVENTS<br/>where DAY = {DAY}, CLOCK = {CLOCK},<br/>DONE empty"]:::step
  n6["<b>Decide</b><br/>watch: WATCH OUT: something else<br/>starts at that time. when {same} more<br/>than 0, else Nothing else starts at<br/>that time."]:::step
  n7["<b>Keep a new row in EVENTS</b><br/>EVENT = the next number<br/>KIND = VISIT<br/>CASE_NO = {CASE_NO}<br/>DAY = {DAY}<br/>CLOCK = {CLOCK}"]:::kept
  n8(["<b>Done</b><br/>Visit for {tree} on {DAY}. {watch}"]):::out
  n1 --> n2
  n2 --> n3
  n3 -->|no| n4
  n3 -->|yes| n5
  n5 --> n6
  n6 --> n7
  n7 --> n8
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-CASECALENDAR-COURT"></a>
## A court day

`DIAG-CASECALENDAR-COURT` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>A court day</b><br/>Case<br/>Court day<br/>Time<br/>Report due on"]):::form
  n2["<b>Look up</b><br/>tree: Case in Cases"]:::step
  n3{{"[Court day] at least [today] - 60?"}}:::ask
  n4["<b>Refused</b><br/>[Court day] is long ago. Look at the<br/>year"]:::no
  n5["<b>Count</b><br/>same: number of rows in Events<br/>where Day = [Court day], this Time,<br/>Done on empty"]:::step
  n6["<b>Decide</b><br/>watch: WATCH OUT: something else<br/>starts at that time. when [same] more<br/>than 0, else Nothing else starts at<br/>that time."]:::step
  n7{{"[Report due on] is empty?"}}:::ask
  n8["<b>Work out</b><br/>due = [Court day] - 14"]:::step
  n9{{"[Report due on] at most [Court day]?"}}:::ask
  n10["<b>Refused</b><br/>The report would be due after the<br/>court day"]:::no
  n11["<b>Work out</b><br/>due = [Report due on] + 0"]:::step
  n12["<b>Keep a new row in Events</b><br/>Number = the next number<br/>Kind = COURT<br/>Case number = [Case]<br/>Day = [Court day]<br/>Time"]:::kept
  n13["<b>Choose</b><br/>hearing: Number in Events<br/>where Case number = [Case], Kind =<br/>COURT<br/>the last by Number"]:::step
  n14["<b>Keep a new row in Events</b><br/>Number = the next number<br/>Kind = REPORT<br/>Case number = [Case]<br/>Day = [due]<br/>For court day number = [hearing]"]:::kept
  n15(["<b>Done</b><br/>Court for [tree] on [Court day],<br/>report due [due]. [watch]"]):::out
  n1 --> n2
  n2 --> n3
  n3 -->|no| n4
  n3 -->|yes| n5
  n5 --> n6
  n6 --> n7
  n7 -->|yes| n8
  n7 -->|no| n9
  n9 -->|no| n10
  n9 -->|yes| n11
  n8 --> n12
  n11 --> n12
  n12 --> n13
  n13 --> n14
  n14 --> n15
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
  n1(["<b>COURT</b><br/>CASE_NO: whole<br/>DAY: date<br/>CLOCK: text<br/>REPORT: date"]):::form
  n2["<b>Look up</b><br/>tree: TREE in CASES"]:::step
  n3{{"{DAY} at least {today} - BACK (60)?"}}:::ask
  n4["<b>Refused</b><br/>{DAY} is long ago. Look at the year"]:::no
  n5["<b>Count</b><br/>same: number of rows in EVENTS<br/>where DAY = {DAY}, CLOCK = {CLOCK},<br/>DONE empty"]:::step
  n6["<b>Decide</b><br/>watch: WATCH OUT: something else<br/>starts at that time. when {same} more<br/>than 0, else Nothing else starts at<br/>that time."]:::step
  n7{{"{REPORT} is empty?"}}:::ask
  n8["<b>Work out</b><br/>due = {DAY} - REPORTS (14)"]:::step
  n9{{"{REPORT} at most {DAY}?"}}:::ask
  n10["<b>Refused</b><br/>The report would be due after the<br/>court day"]:::no
  n11["<b>Work out</b><br/>due = {REPORT} + 0"]:::step
  n12["<b>Keep a new row in EVENTS</b><br/>EVENT = the next number<br/>KIND = COURT<br/>CASE_NO = {CASE_NO}<br/>DAY = {DAY}<br/>CLOCK = {CLOCK}"]:::kept
  n13["<b>Choose</b><br/>hearing: EVENT in EVENTS<br/>where CASE_NO = {CASE_NO}, KIND =<br/>COURT<br/>the last by EVENT"]:::step
  n14["<b>Keep a new row in EVENTS</b><br/>EVENT = the next number<br/>KIND = REPORT<br/>CASE_NO = {CASE_NO}<br/>DAY = {due}<br/>HEARING = {hearing}"]:::kept
  n15(["<b>Done</b><br/>Court for {tree} on {DAY}, report due<br/>{due}. {watch}"]):::out
  n1 --> n2
  n2 --> n3
  n3 -->|no| n4
  n3 -->|yes| n5
  n5 --> n6
  n6 --> n7
  n7 -->|yes| n8
  n7 -->|no| n9
  n9 -->|no| n10
  n9 -->|yes| n11
  n8 --> n12
  n11 --> n12
  n12 --> n13
  n13 --> n14
  n14 --> n15
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-CASECALENDAR-REPORT"></a>
## Another report

`DIAG-CASECALENDAR-REPORT` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>Another report</b><br/>Case<br/>Due on"]):::form
  n2["<b>Look up</b><br/>tree: Case in Cases"]:::step
  n3{{"[Due on] at least [today] - 60?"}}:::ask
  n4["<b>Refused</b><br/>[Due on] is long ago. Look at the year"]:::no
  n5["<b>Keep a new row in Events</b><br/>Number = the next number<br/>Kind = REPORT<br/>Case number = [Case]<br/>Day = [Due on]"]:::kept
  n6(["<b>Done</b><br/>Report for [tree] due [Due on]"]):::out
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
  n1(["<b>REPORT</b><br/>CASE_NO: whole<br/>DAY: date"]):::form
  n2["<b>Look up</b><br/>tree: TREE in CASES"]:::step
  n3{{"{DAY} at least {today} - BACK (60)?"}}:::ask
  n4["<b>Refused</b><br/>{DAY} is long ago. Look at the year"]:::no
  n5["<b>Keep a new row in EVENTS</b><br/>EVENT = the next number<br/>KIND = REPORT<br/>CASE_NO = {CASE_NO}<br/>DAY = {DAY}"]:::kept
  n6(["<b>Done</b><br/>Report for {tree} due {DAY}"]):::out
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

<a id="DIAG-CASECALENDAR-MEET"></a>
## Meet supervisor

`DIAG-CASECALENDAR-MEET` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>Meet supervisor</b><br/>Day<br/>Time"]):::form
  n2{{"[Day] at least [today] - 60?"}}:::ask
  n3["<b>Refused</b><br/>[Day] is long ago. Look at the year"]:::no
  n4["<b>Count</b><br/>same: number of rows in Events<br/>where this Day, this Time, Done on<br/>empty"]:::step
  n5["<b>Decide</b><br/>watch: WATCH OUT: something else<br/>starts at that time. when [same] more<br/>than 0, else Nothing else starts at<br/>that time."]:::step
  n6["<b>Keep a new row in Events</b><br/>Number = the next number<br/>Kind = MEET<br/>Day<br/>Time"]:::kept
  n7(["<b>Done</b><br/>Supervisor meeting on [Day]. [watch]"]):::out
  n1 --> n2
  n2 -->|no| n3
  n2 -->|yes| n4
  n4 --> n5
  n5 --> n6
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
  n1(["<b>MEET</b><br/>DAY: date<br/>CLOCK: text"]):::form
  n2{{"{DAY} at least {today} - BACK (60)?"}}:::ask
  n3["<b>Refused</b><br/>{DAY} is long ago. Look at the year"]:::no
  n4["<b>Count</b><br/>same: number of rows in EVENTS<br/>where DAY = {DAY}, CLOCK = {CLOCK},<br/>DONE empty"]:::step
  n5["<b>Decide</b><br/>watch: WATCH OUT: something else<br/>starts at that time. when {same} more<br/>than 0, else Nothing else starts at<br/>that time."]:::step
  n6["<b>Keep a new row in EVENTS</b><br/>EVENT = the next number<br/>KIND = MEET<br/>DAY = {DAY}<br/>CLOCK = {CLOCK}"]:::kept
  n7(["<b>Done</b><br/>Supervisor meeting on {DAY}. {watch}"]):::out
  n1 --> n2
  n2 -->|no| n3
  n2 -->|yes| n4
  n4 --> n5
  n5 --> n6
  n6 --> n7
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-CASECALENDAR-DONE"></a>
## It is done

`DIAG-CASECALENDAR-DONE` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>It is done</b><br/>What<br/>Done on<br/>Only this child<br/>Minutes<br/>Miles"]):::form
  n2["<b>Look up</b><br/>was: Done on in Events<br/>kind: Kind in Events<br/>case: Case number in Events"]:::step
  n3{{"[was] is empty?"}}:::ask
  n4["<b>Refused</b><br/>That was done already"]:::no
  n5{{"[Done on] at most [today]?"}}:::ask
  n6["<b>Refused</b><br/>That day has not come yet"]:::no
  n7["<b>Change Events</b><br/>Done on<br/>Minutes<br/>Miles"]:::kept
  n8{{"[kind] is VISIT?"}}:::ask
  n9{{"[Only this child] is empty?"}}:::ask
  n10{{"Are there such rows in Children?"}}:::ask
  n11["<b>Refused</b><br/>No child was in this case on [Done on]"]:::no
  subgraph g12["<b>For each row</b>"]
  n13["<b>Children</b><br/>with Case number = [case], No longer<br/>since empty, In the case since at most<br/>[Done on]"]:::step
  n14["<b>Keep a new row in Seen</b><br/>Number = the next number<br/>Visit = [What]<br/>Child = [child]<br/>Seen on = [Done on]"]:::kept
  end
  n15["<b>Look up</b><br/>one: Number here in Children<br/>where Number here = [Only this child],<br/>Case number = [case]"]:::step
  n16["<b>Keep a new row in Seen</b><br/>Number = the next number<br/>Visit = [What]<br/>Child = [one]<br/>Seen on = [Done on]"]:::kept
  n17{{"[Only this child] is empty?"}}:::ask
  n18["<b>Refused</b><br/>Only a visit is to a child"]:::no
  n19["<b>Count</b><br/>next: number of rows in Events<br/>where Kind = [kind], Done on empty"]:::step
  n20{{"[kind] is MEET?"}}:::ask
  n21["<b>Decide</b><br/>more: The next meeting is planned.<br/>when [next] more than 0, else No next<br/>meeting is planned yet."]:::step
  n22(["<b>Done</b><br/>Done. [more]"]):::out
  n23(["<b>Done</b><br/>Done."]):::out
  n1 --> n2
  n2 --> n3
  n3 -->|no| n4
  n3 -->|yes| n5
  n5 -->|no| n6
  n5 -->|yes| n7
  n7 --> n8
  n8 -->|yes| n9
  n9 -->|yes| n10
  n10 -->|no| n11
  n10 -->|yes| n13
  n13 --> n14
  n14 -.->|next row| n13
  n9 -->|no| n15
  n15 --> n16
  n8 -->|no| n17
  n17 -->|no| n18
  n14 -->|no more| n19
  n16 --> n19
  n17 -->|yes| n19
  n19 --> n20
  n20 -->|yes| n21
  n21 --> n22
  n20 -->|no| n23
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
  n1(["<b>DONE</b><br/>EVENT: whole<br/>DAY: date<br/>CHILD: whole<br/>MINUTES: whole<br/>MILES: whole"]):::form
  n2["<b>Look up</b><br/>was: DONE in EVENTS<br/>kind: KIND in EVENTS<br/>case: CASE_NO in EVENTS"]:::step
  n3{{"{was} is empty?"}}:::ask
  n4["<b>Refused</b><br/>That was done already"]:::no
  n5{{"{DAY} at most {today}?"}}:::ask
  n6["<b>Refused</b><br/>That day has not come yet"]:::no
  n7["<b>Change EVENTS</b><br/>DONE = {DAY}<br/>MINUTES = {MINUTES}<br/>MILES = {MILES}"]:::kept
  n8{{"{kind} is VISIT?"}}:::ask
  n9{{"{CHILD} is empty?"}}:::ask
  n10{{"Are there such rows in CHILDREN?"}}:::ask
  n11["<b>Refused</b><br/>No child was in this case on {DAY}"]:::no
  subgraph g12["<b>For each row</b>"]
  n13["<b>CHILDREN</b><br/>with CASE_NO = {case}, GONE empty,<br/>SINCE at most {DAY}"]:::step
  n14["<b>Keep a new row in SEEN</b><br/>SEEN = the next number<br/>EVENT = {EVENT}<br/>CHILD = {child}<br/>DAY = {DAY}"]:::kept
  end
  n15["<b>Look up</b><br/>one: CHILD in CHILDREN<br/>where CHILD = {CHILD}, CASE_NO =<br/>{case}"]:::step
  n16["<b>Keep a new row in SEEN</b><br/>SEEN = the next number<br/>EVENT = {EVENT}<br/>CHILD = {one}<br/>DAY = {DAY}"]:::kept
  n17{{"{CHILD} is empty?"}}:::ask
  n18["<b>Refused</b><br/>Only a visit is to a child"]:::no
  n19["<b>Count</b><br/>next: number of rows in EVENTS<br/>where KIND = {kind}, DONE empty"]:::step
  n20{{"{kind} is MEET?"}}:::ask
  n21["<b>Decide</b><br/>more: The next meeting is planned.<br/>when {next} more than 0, else No next<br/>meeting is planned yet."]:::step
  n22(["<b>Done</b><br/>Done. {more}"]):::out
  n23(["<b>Done</b><br/>Done."]):::out
  n1 --> n2
  n2 --> n3
  n3 -->|no| n4
  n3 -->|yes| n5
  n5 -->|no| n6
  n5 -->|yes| n7
  n7 --> n8
  n8 -->|yes| n9
  n9 -->|yes| n10
  n10 -->|no| n11
  n10 -->|yes| n13
  n13 --> n14
  n14 -.->|next row| n13
  n9 -->|no| n15
  n15 --> n16
  n8 -->|no| n17
  n17 -->|no| n18
  n14 -->|no more| n19
  n16 --> n19
  n17 -->|yes| n19
  n19 --> n20
  n20 -->|yes| n21
  n21 --> n22
  n20 -->|no| n23
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-CASECALENDAR-MOVE"></a>
## Move it

`DIAG-CASECALENDAR-MOVE` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>Move it</b><br/>What<br/>New day<br/>New time"]):::form
  n2["<b>Look up</b><br/>was: Done on in Events<br/>kind: Kind in Events<br/>old: Day in Events<br/>clock: Time in Events"]:::step
  n3{{"[was] is empty?"}}:::ask
  n4["<b>Refused</b><br/>That was done already"]:::no
  n5{{"[New day] at least [today]?"}}:::ask
  n6["<b>Refused</b><br/>The new day is over already"]:::no
  n7{{"[New time] is empty?"}}:::ask
  n8["<b>Change Events</b><br/>Day = [New day]"]:::kept
  n9{{"[kind] is not REPORT?"}}:::ask
  n10["<b>Refused</b><br/>A report has a day, and no time"]:::no
  n11["<b>Change Events</b><br/>Day = [New day]<br/>Time = [New time]"]:::kept
  n12["<b>Look up</b><br/>at: Time in Events"]:::step
  n13["<b>Count</b><br/>same: number of rows in Events<br/>where Day = [New day], Time = [at],<br/>Done on empty"]:::step
  n14["<b>Decide</b><br/>watch: WATCH OUT: something else<br/>starts at that time. when [same] more<br/>than 1, else Nothing else starts at<br/>that time."]:::step
  n15["<b>Count</b><br/>reports: number of rows in Events<br/>where For court day number = [What],<br/>Done on empty"]:::step
  n16{{"[reports] more than 0?"}}:::ask
  n17["<b>Choose</b><br/>report: Number in Events<br/>where For court day number = [What],<br/>Done on empty<br/>the first by Day"]:::step
  n18["<b>Look up</b><br/>before: Day in Events<br/>where Number = [report]"]:::step
  n19["<b>Work out</b><br/>due = [before] + ([New day] - [old])"]:::step
  n20["<b>Change Events</b><br/>Day = [due]<br/>where Number = [report]"]:::kept
  n21(["<b>Done</b><br/>Moved to [New day]. The report is now<br/>due [due]: ask whether that is right.<br/>[watch]"]):::out
  n22(["<b>Done</b><br/>Moved to [New day]. [watch]"]):::out
  n1 --> n2
  n2 --> n3
  n3 -->|no| n4
  n3 -->|yes| n5
  n5 -->|no| n6
  n5 -->|yes| n7
  n7 -->|yes| n8
  n7 -->|no| n9
  n9 -->|no| n10
  n9 -->|yes| n11
  n8 --> n12
  n11 --> n12
  n12 --> n13
  n13 --> n14
  n14 --> n15
  n15 --> n16
  n16 -->|yes| n17
  n17 --> n18
  n18 --> n19
  n19 --> n20
  n20 --> n21
  n16 -->|no| n22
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
  n1(["<b>MOVE</b><br/>EVENT: whole<br/>DAY: date<br/>CLOCK: text"]):::form
  n2["<b>Look up</b><br/>was: DONE in EVENTS<br/>kind: KIND in EVENTS<br/>old: DAY in EVENTS<br/>clock: CLOCK in EVENTS"]:::step
  n3{{"{was} is empty?"}}:::ask
  n4["<b>Refused</b><br/>That was done already"]:::no
  n5{{"{DAY} at least {today}?"}}:::ask
  n6["<b>Refused</b><br/>The new day is over already"]:::no
  n7{{"{CLOCK} is empty?"}}:::ask
  n8["<b>Change EVENTS</b><br/>DAY = {DAY}"]:::kept
  n9{{"{kind} is not REPORT?"}}:::ask
  n10["<b>Refused</b><br/>A report has a day, and no time"]:::no
  n11["<b>Change EVENTS</b><br/>DAY = {DAY}<br/>CLOCK = {CLOCK}"]:::kept
  n12["<b>Look up</b><br/>at: CLOCK in EVENTS"]:::step
  n13["<b>Count</b><br/>same: number of rows in EVENTS<br/>where DAY = {DAY}, CLOCK = {at}, DONE<br/>empty"]:::step
  n14["<b>Decide</b><br/>watch: WATCH OUT: something else<br/>starts at that time. when {same} more<br/>than 1, else Nothing else starts at<br/>that time."]:::step
  n15["<b>Count</b><br/>reports: number of rows in EVENTS<br/>where HEARING = {EVENT}, DONE empty"]:::step
  n16{{"{reports} more than 0?"}}:::ask
  n17["<b>Choose</b><br/>report: EVENT in EVENTS<br/>where HEARING = {EVENT}, DONE empty<br/>the first by DAY"]:::step
  n18["<b>Look up</b><br/>before: DAY in EVENTS<br/>where EVENT = {report}"]:::step
  n19["<b>Work out</b><br/>due = {before} + ({DAY} - {old})"]:::step
  n20["<b>Change EVENTS</b><br/>DAY = {due}<br/>where EVENT = {report}"]:::kept
  n21(["<b>Done</b><br/>Moved to {DAY}. The report is now due<br/>{due}: ask whether that is right.<br/>{watch}"]):::out
  n22(["<b>Done</b><br/>Moved to {DAY}. {watch}"]):::out
  n1 --> n2
  n2 --> n3
  n3 -->|no| n4
  n3 -->|yes| n5
  n5 -->|no| n6
  n5 -->|yes| n7
  n7 -->|yes| n8
  n7 -->|no| n9
  n9 -->|no| n10
  n9 -->|yes| n11
  n8 --> n12
  n11 --> n12
  n12 --> n13
  n13 --> n14
  n14 --> n15
  n15 --> n16
  n16 -->|yes| n17
  n17 --> n18
  n18 --> n19
  n19 --> n20
  n20 --> n21
  n16 -->|no| n22
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-CASECALENDAR-CANCEL"></a>
## Call it off

`DIAG-CASECALENDAR-CANCEL` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>Call it off</b><br/>What"]):::form
  n2["<b>Look up</b><br/>was: Done on in Events"]:::step
  n3{{"[was] is empty?"}}:::ask
  n4["<b>Refused</b><br/>It was done, so it stays"]:::no
  n5["<b>Count</b><br/>reports: number of rows in Events<br/>where For court day number = [What],<br/>Done on empty"]:::step
  n6["<b>Take a row away from Events</b>"]:::kept
  n7{{"[reports] more than 0?"}}:::ask
  n8["<b>Choose</b><br/>report: Number in Events<br/>where For court day number = [What],<br/>Done on empty<br/>the first by Day"]:::step
  n9["<b>Take a row away from Events</b><br/>where Number = [report]"]:::kept
  n10(["<b>Done</b><br/>It is off. So is the report for it."]):::out
  n11(["<b>Done</b><br/>It is off."]):::out
  n1 --> n2
  n2 --> n3
  n3 -->|no| n4
  n3 -->|yes| n5
  n5 --> n6
  n6 --> n7
  n7 -->|yes| n8
  n8 --> n9
  n9 --> n10
  n7 -->|no| n11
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
  n1(["<b>CANCEL</b><br/>EVENT: whole"]):::form
  n2["<b>Look up</b><br/>was: DONE in EVENTS"]:::step
  n3{{"{was} is empty?"}}:::ask
  n4["<b>Refused</b><br/>It was done, so it stays"]:::no
  n5["<b>Count</b><br/>reports: number of rows in EVENTS<br/>where HEARING = {EVENT}, DONE empty"]:::step
  n6["<b>Take a row away from EVENTS</b>"]:::kept
  n7{{"{reports} more than 0?"}}:::ask
  n8["<b>Choose</b><br/>report: EVENT in EVENTS<br/>where HEARING = {EVENT}, DONE empty<br/>the first by DAY"]:::step
  n9["<b>Take a row away from EVENTS</b><br/>where EVENT = {report}"]:::kept
  n10(["<b>Done</b><br/>It is off. So is the report for it."]):::out
  n11(["<b>Done</b><br/>It is off."]):::out
  n1 --> n2
  n2 --> n3
  n3 -->|no| n4
  n3 -->|yes| n5
  n5 --> n6
  n6 --> n7
  n7 -->|yes| n8
  n8 --> n9
  n9 --> n10
  n7 -->|no| n11
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-CASECALENDAR-NEW_CASE"></a>
## A new case

`DIAG-CASECALENDAR-NEW_CASE` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>A new case</b><br/>Call it<br/>Name<br/>How many children<br/>Mine since"]):::form
  n2{{"None in Cases with Case = [Call it]?"}}:::ask
  n3["<b>Refused</b><br/>You have a case [Call it] already"]:::no
  n4["<b>Keep a new row in Cases</b><br/>Number = the next number<br/>Case = [Call it]<br/>Mine since<br/>Name"]:::kept
  subgraph g5["<b>For each row</b>"]
  n6["<b>Sizes</b><br/>with Children at most [How many<br/>children]"]:::step
  n7["<b>Keep a new row in Children</b><br/>Number here = the next number<br/>Case number = [the new number]<br/>Child = [nr]<br/>In the case since = [Mine since]"]:::kept
  end
  n8["<b>Count</b><br/>open: number of rows in Cases<br/>where Closed on empty"]:::step
  n9(["<b>Done</b><br/>[Call it] is a case of yours. That<br/>makes [open] open."]):::out
  n1 --> n2
  n2 -->|no| n3
  n2 -->|yes| n4
  n4 --> n6
  n6 --> n7
  n7 -.->|next row| n6
  n7 -->|no more| n8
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
  n1(["<b>NEW_CASE</b><br/>TREE: text<br/>NAME: text<br/>NR: whole<br/>OPENED: date"]):::form
  n2{{"None in CASES with TREE = {TREE}?"}}:::ask
  n3["<b>Refused</b><br/>You have a case {TREE} already"]:::no
  n4["<b>Keep a new row in CASES</b><br/>CASE_NO = the next number<br/>TREE = {TREE}<br/>OPENED = {OPENED}<br/>NAME = {NAME}"]:::kept
  subgraph g5["<b>For each row</b>"]
  n6["<b>SIZES</b><br/>with NR at most {NR}"]:::step
  n7["<b>Keep a new row in CHILDREN</b><br/>CHILD = the next number<br/>CASE_NO = {new CASES.CASE_NO}<br/>NR = {nr}<br/>SINCE = {OPENED}"]:::kept
  end
  n8["<b>Count</b><br/>open: number of rows in CASES<br/>where CLOSED empty"]:::step
  n9(["<b>Done</b><br/>{TREE} is a case of yours. That makes<br/>{open} open."]):::out
  n1 --> n2
  n2 -->|no| n3
  n2 -->|yes| n4
  n4 --> n6
  n6 --> n7
  n7 -.->|next row| n6
  n7 -->|no more| n8
  n8 --> n9
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-CASECALENDAR-NEW_CHILD"></a>
## One more child

`DIAG-CASECALENDAR-NEW_CHILD` Is this what must happen?

```mermaid
flowchart TB
  n1(["<b>One more child</b><br/>Case<br/>Name<br/>In the case since"]):::form
  n2["<b>Look up</b><br/>tree: Case in Cases"]:::step
  n3["<b>Choose</b><br/>last: Child in Children<br/>where Case number = [Case]<br/>the last by Child"]:::step
  n4["<b>Keep a new row in Children</b><br/>Number here = the next number<br/>Case number = [Case]<br/>Child = [last] + 1<br/>In the case since<br/>Name"]:::kept
  n5["<b>Work out</b><br/>nr = [last] + 1"]:::step
  n6(["<b>Done</b><br/>[tree] has a child [nr] now"]):::out
  n1 --> n2
  n2 --> n3
  n3 --> n4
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
  n1(["<b>NEW_CHILD</b><br/>CASE_NO: whole<br/>NAME: text<br/>SINCE: date"]):::form
  n2["<b>Look up</b><br/>tree: TREE in CASES"]:::step
  n3["<b>Choose</b><br/>last: NR in CHILDREN<br/>where CASE_NO = {CASE_NO}<br/>the last by NR"]:::step
  n4["<b>Keep a new row in CHILDREN</b><br/>CHILD = the next number<br/>CASE_NO = {CASE_NO}<br/>NR = {last} + 1<br/>SINCE = {SINCE}<br/>NAME = {NAME}"]:::kept
  n5["<b>Work out</b><br/>nr = {last} + 1"]:::step
  n6(["<b>Done</b><br/>{tree} has a child {nr} now"]):::out
  n1 --> n2
  n2 --> n3
  n3 --> n4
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

<a id="DIAG-CASECALENDAR-NAME_CASE"></a>
## Name a case

`DIAG-CASECALENDAR-NAME_CASE` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>Name a case</b><br/>Case<br/>Name"]):::form
  n2["<b>Look up</b><br/>ok: May see names in People<br/>where Number = [you]"]:::step
  n3{{"[ok] is Y?"}}:::ask
  n4["<b>Refused</b><br/>Only somebody who may see names can<br/>change one"]:::no
  n5["<b>Change Cases</b><br/>Name"]:::kept
  n6["<b>Look up</b><br/>tree: Case in Cases"]:::step
  n7["<b>Decide</b><br/>what: has no name now when [Name] is<br/>empty, else has a name now"]:::step
  n8(["<b>Done</b><br/>[tree] [what]"]):::out
  n1 --> n2
  n2 --> n3
  n3 -->|no| n4
  n3 -->|yes| n5
  n5 --> n6
  n6 --> n7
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
  n1(["<b>NAME_CASE</b><br/>CASE_NO: whole<br/>NAME: text"]):::form
  n2["<b>Look up</b><br/>ok: NAMES in PEOPLE<br/>where PERSON = {me}"]:::step
  n3{{"{ok} is Y?"}}:::ask
  n4["<b>Refused</b><br/>Only somebody who may see names can<br/>change one"]:::no
  n5["<b>Change CASES</b><br/>NAME = {NAME}"]:::kept
  n6["<b>Look up</b><br/>tree: TREE in CASES"]:::step
  n7["<b>Decide</b><br/>what: has no name now when {NAME} is<br/>empty, else has a name now"]:::step
  n8(["<b>Done</b><br/>{tree} {what}"]):::out
  n1 --> n2
  n2 --> n3
  n3 -->|no| n4
  n3 -->|yes| n5
  n5 --> n6
  n6 --> n7
  n7 --> n8
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-CASECALENDAR-NAME_CHILD"></a>
## Name a child

`DIAG-CASECALENDAR-NAME_CHILD` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>Name a child</b><br/>Child<br/>Name"]):::form
  n2["<b>Look up</b><br/>ok: May see names in People<br/>where Number = [you]"]:::step
  n3{{"[ok] is Y?"}}:::ask
  n4["<b>Refused</b><br/>Only somebody who may see names can<br/>change one"]:::no
  n5["<b>Change Children</b><br/>Name"]:::kept
  n6["<b>Look up</b><br/>case: Case number in Children<br/>nr: Child in Children"]:::step
  n7["<b>Look up</b><br/>tree: Case in Cases<br/>where Number = [case]"]:::step
  n8["<b>Decide</b><br/>what: has no name now when [Name] is<br/>empty, else has a name now"]:::step
  n9(["<b>Done</b><br/>[tree] [nr] [what]"]):::out
  n1 --> n2
  n2 --> n3
  n3 -->|no| n4
  n3 -->|yes| n5
  n5 --> n6
  n6 --> n7
  n7 --> n8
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
  n1(["<b>NAME_CHILD</b><br/>CHILD: whole<br/>NAME: text"]):::form
  n2["<b>Look up</b><br/>ok: NAMES in PEOPLE<br/>where PERSON = {me}"]:::step
  n3{{"{ok} is Y?"}}:::ask
  n4["<b>Refused</b><br/>Only somebody who may see names can<br/>change one"]:::no
  n5["<b>Change CHILDREN</b><br/>NAME = {NAME}"]:::kept
  n6["<b>Look up</b><br/>case: CASE_NO in CHILDREN<br/>nr: NR in CHILDREN"]:::step
  n7["<b>Look up</b><br/>tree: TREE in CASES<br/>where CASE_NO = {case}"]:::step
  n8["<b>Decide</b><br/>what: has no name now when {NAME} is<br/>empty, else has a name now"]:::step
  n9(["<b>Done</b><br/>{tree} {nr} {what}"]):::out
  n1 --> n2
  n2 --> n3
  n3 -->|no| n4
  n3 -->|yes| n5
  n5 --> n6
  n6 --> n7
  n7 --> n8
  n8 --> n9
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-CASECALENDAR-CHILD_OUT"></a>
## A child is out

`DIAG-CASECALENDAR-CHILD_OUT` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>A child is out</b><br/>Child"]):::form
  n2["<b>Look up</b><br/>was: No longer since in Children<br/>case: Case number in Children<br/>nr: Child in Children"]:::step
  n3{{"[was] is empty?"}}:::ask
  n4["<b>Refused</b><br/>That child was out already"]:::no
  n5["<b>Count</b><br/>left: number of rows in Children<br/>where Case number = [case], No longer<br/>since empty"]:::step
  n6{{"[left] more than 1?"}}:::ask
  n7["<b>Refused</b><br/>It is the last child of the case.<br/>Close the case"]:::no
  n8["<b>Change Children</b><br/>No longer since = [today]"]:::kept
  n9(["<b>Done</b><br/>Child [nr] is out. The others stay."]):::out
  n1 --> n2
  n2 --> n3
  n3 -->|no| n4
  n3 -->|yes| n5
  n5 --> n6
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
  n1(["<b>CHILD_OUT</b><br/>CHILD: whole"]):::form
  n2["<b>Look up</b><br/>was: GONE in CHILDREN<br/>case: CASE_NO in CHILDREN<br/>nr: NR in CHILDREN"]:::step
  n3{{"{was} is empty?"}}:::ask
  n4["<b>Refused</b><br/>That child was out already"]:::no
  n5["<b>Count</b><br/>left: number of rows in CHILDREN<br/>where CASE_NO = {case}, GONE empty"]:::step
  n6{{"{left} more than 1?"}}:::ask
  n7["<b>Refused</b><br/>It is the last child of the case.<br/>Close the case"]:::no
  n8["<b>Change CHILDREN</b><br/>GONE = {today}"]:::kept
  n9(["<b>Done</b><br/>Child {nr} is out. The others stay."]):::out
  n1 --> n2
  n2 --> n3
  n3 -->|no| n4
  n3 -->|yes| n5
  n5 --> n6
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

<a id="DIAG-CASECALENDAR-CLOSE_CASE"></a>
## Close a case

`DIAG-CASECALENDAR-CLOSE_CASE` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>Close a case</b><br/>Case"]):::form
  n2["<b>Look up</b><br/>was: Closed on in Cases<br/>tree: Case in Cases"]:::step
  n3{{"[was] is empty?"}}:::ask
  n4["<b>Refused</b><br/>That case was closed already"]:::no
  n5["<b>Count</b><br/>left: number of rows in Events<br/>where Case number = [Case], Done on<br/>empty"]:::step
  n6{{"[left] is 0?"}}:::ask
  n7["<b>Refused</b><br/>[tree] still has [left] open in the<br/>calendar. Say they are done, or call<br/>them off"]:::no
  n8["<b>Change Cases</b><br/>Closed on = [today]"]:::kept
  n9(["<b>Done</b><br/>[tree] is closed. Give your notes back<br/>the way your program wants."]):::out
  n1 --> n2
  n2 --> n3
  n3 -->|no| n4
  n3 -->|yes| n5
  n5 --> n6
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
  n1(["<b>CLOSE_CASE</b><br/>CASE_NO: whole"]):::form
  n2["<b>Look up</b><br/>was: CLOSED in CASES<br/>tree: TREE in CASES"]:::step
  n3{{"{was} is empty?"}}:::ask
  n4["<b>Refused</b><br/>That case was closed already"]:::no
  n5["<b>Count</b><br/>left: number of rows in EVENTS<br/>where CASE_NO = {CASE_NO}, DONE empty"]:::step
  n6{{"{left} is 0?"}}:::ask
  n7["<b>Refused</b><br/>{tree} still has {left} open in the<br/>calendar. Say they are done, or call<br/>them off"]:::no
  n8["<b>Change CASES</b><br/>CLOSED = {today}"]:::kept
  n9(["<b>Done</b><br/>{tree} is closed. Give your notes back<br/>the way your program wants."]):::out
  n1 --> n2
  n2 --> n3
  n3 -->|no| n4
  n3 -->|yes| n5
  n5 --> n6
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

<a id="DIAG-CASECALENDAR-FORGET"></a>
## Take a case out

`DIAG-CASECALENDAR-FORGET` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>Take a case out</b><br/>Case<br/>My program has my notes and hours"]):::form
  n2["<b>Look up</b><br/>was: Closed on in Cases<br/>tree: Case in Cases"]:::step
  n3{{"[was] is not empty?"}}:::ask
  n4["<b>Refused</b><br/>Close the case first"]:::no
  n5{{"[My program has my notes and hours] is<br/>Y?"}}:::ask
  n6["<b>Refused</b><br/>Give your notes and hours to your<br/>program first"]:::no
  n7["<b>Count</b><br/>days: number of rows in Events<br/>where Case number = [Case]"]:::step
  n8{{"[days] more than 0?"}}:::ask
  subgraph g9["<b>For each row</b>"]
  n10["<b>Events</b><br/>with Case number = [Case]"]:::step
  n11["<b>Count</b><br/>seen: number of rows in Seen<br/>where Visit = [event]"]:::step
  n12{{"[seen] more than 0?"}}:::ask
  subgraph g13["<b>For each row</b>"]
  n14["<b>Seen</b><br/>with Visit = [event]"]:::step
  n15["<b>Take a row away from Seen</b><br/>where Number = [one]"]:::kept
  end
  n16["<b>Take a row away from Events</b><br/>where Number = [event]"]:::kept
  end
  subgraph g17["<b>For each row</b>"]
  n18["<b>Children</b><br/>with Case number = [Case]"]:::step
  n19["<b>Change Children</b><br/>Name = empty<br/>where Number here = [child]"]:::kept
  n20["<b>Take a row away from Children</b><br/>where Number here = [child]"]:::kept
  end
  n21["<b>Change Cases</b><br/>Name = empty"]:::kept
  n22["<b>Take a row away from Cases</b>"]:::kept
  n23(["<b>Done</b><br/>[tree] is out, with [days] days of the<br/>calendar."]):::out
  n1 --> n2
  n2 --> n3
  n3 -->|no| n4
  n3 -->|yes| n5
  n5 -->|no| n6
  n5 -->|yes| n7
  n7 --> n8
  n8 -->|yes| n10
  n10 --> n11
  n11 --> n12
  n12 -->|yes| n14
  n14 --> n15
  n15 -.->|next row| n14
  n15 -->|no more| n16
  n12 -->|no| n16
  n16 -.->|next row| n10
  n16 -->|no more| n18
  n8 -->|no| n18
  n18 --> n19
  n19 --> n20
  n20 -.->|next row| n18
  n20 -->|no more| n21
  n21 --> n22
  n22 --> n23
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
  n1(["<b>FORGET</b><br/>CASE_NO: whole<br/>GIVEN: check"]):::form
  n2["<b>Look up</b><br/>was: CLOSED in CASES<br/>tree: TREE in CASES"]:::step
  n3{{"{was} is not empty?"}}:::ask
  n4["<b>Refused</b><br/>Close the case first"]:::no
  n5{{"{GIVEN} is Y?"}}:::ask
  n6["<b>Refused</b><br/>Give your notes and hours to your<br/>program first"]:::no
  n7["<b>Count</b><br/>days: number of rows in EVENTS<br/>where CASE_NO = {CASE_NO}"]:::step
  n8{{"{days} more than 0?"}}:::ask
  subgraph g9["<b>For each row</b>"]
  n10["<b>EVENTS</b><br/>with CASE_NO = {CASE_NO}"]:::step
  n11["<b>Count</b><br/>seen: number of rows in SEEN<br/>where EVENT = {event}"]:::step
  n12{{"{seen} more than 0?"}}:::ask
  subgraph g13["<b>For each row</b>"]
  n14["<b>SEEN</b><br/>with EVENT = {event}"]:::step
  n15["<b>Take a row away from SEEN</b><br/>where SEEN = {one}"]:::kept
  end
  n16["<b>Take a row away from EVENTS</b><br/>where EVENT = {event}"]:::kept
  end
  subgraph g17["<b>For each row</b>"]
  n18["<b>CHILDREN</b><br/>with CASE_NO = {CASE_NO}"]:::step
  n19["<b>Change CHILDREN</b><br/>NAME = empty<br/>where CHILD = {child}"]:::kept
  n20["<b>Take a row away from CHILDREN</b><br/>where CHILD = {child}"]:::kept
  end
  n21["<b>Change CASES</b><br/>NAME = empty"]:::kept
  n22["<b>Take a row away from CASES</b>"]:::kept
  n23(["<b>Done</b><br/>{tree} is out, with {days} days of the<br/>calendar."]):::out
  n1 --> n2
  n2 --> n3
  n3 -->|no| n4
  n3 -->|yes| n5
  n5 -->|no| n6
  n5 -->|yes| n7
  n7 --> n8
  n8 -->|yes| n10
  n10 --> n11
  n11 --> n12
  n12 -->|yes| n14
  n14 --> n15
  n15 -.->|next row| n14
  n15 -->|no more| n16
  n12 -->|no| n16
  n16 -.->|next row| n10
  n16 -->|no more| n18
  n8 -->|no| n18
  n18 --> n19
  n19 --> n20
  n20 -.->|next row| n18
  n20 -->|no more| n21
  n21 --> n22
  n22 --> n23
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-CASECALENDAR-HOURS"></a>
## Add up my hours

`DIAG-CASECALENDAR-HOURS` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>Add up my hours</b><br/>From<br/>Up to and with"]):::form
  n2{{"[From] at most [Up to and with]?"}}:::ask
  n3["<b>Refused</b><br/>The first day is after the last"]:::no
  n4["<b>Add up</b><br/>minutes: Minutes in Events<br/>miles: Miles in Events<br/>where Done on at least [From], Done on<br/>at most [Up to and with]"]:::step
  n5["<b>Work out</b><br/>hours = [minutes] / 60.0"]:::step
  n6(["<b>Done</b><br/>From [From] to [Up to and with]:<br/>[hours] hours and [miles] miles"]):::out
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
  n1(["<b>HOURS</b><br/>SINCE: date<br/>UNTIL: date"]):::form
  n2{{"{SINCE} at most {UNTIL}?"}}:::ask
  n3["<b>Refused</b><br/>The first day is after the last"]:::no
  n4["<b>Add up</b><br/>minutes: MINUTES in EVENTS<br/>miles: MILES in EVENTS<br/>where DONE at least {SINCE}, DONE at<br/>most {UNTIL}"]:::step
  n5["<b>Work out</b><br/>hours = {minutes} / 60.0"]:::step
  n6(["<b>Done</b><br/>From {SINCE} to {UNTIL}: {hours} hours<br/>and {miles} miles"]):::out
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

<a id="DIAG-CASECALENDAR-SHEET"></a>
## Print my month

`DIAG-CASECALENDAR-SHEET` Would you refuse this too?

```mermaid
flowchart TB
  n1(["<b>Print my month</b><br/>First day<br/>Last day"]):::form
  n2{{"[First day] at most [Last day]?"}}:::ask
  n3["<b>Refused</b><br/>The first day is after the last"]:::no
  n4["<b>Add up</b><br/>minutes: Minutes in Events<br/>miles: Miles in Events<br/>where Done on at least [First day],<br/>Done on at most [Last day]"]:::step
  n5["<b>Work out</b><br/>hours = [minutes] / 60.0"]:::step
  n6["<b>Print Hours and miles, [First day] to</b><br/><b>[Last day]</b><br/>rows of What I did<br/>Done on at least [First day], Done on<br/>at most [Last day]"]:::out
  n7(["<b>Done</b><br/>[hours] hours and [miles] miles"]):::out
  n1 --> n2
  n2 -->|no| n3
  n2 -->|yes| n4
  n4 --> n5
  n5 --> n6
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
  n1(["<b>SHEET</b><br/>SINCE: date<br/>UNTIL: date"]):::form
  n2{{"{SINCE} at most {UNTIL}?"}}:::ask
  n3["<b>Refused</b><br/>The first day is after the last"]:::no
  n4["<b>Add up</b><br/>minutes: MINUTES in EVENTS<br/>miles: MILES in EVENTS<br/>where DONE at least {SINCE}, DONE at<br/>most {UNTIL}"]:::step
  n5["<b>Work out</b><br/>hours = {minutes} / 60.0"]:::step
  n6["<b>Print Hours and miles, {SINCE} to</b><br/><b>{UNTIL}</b><br/>rows of LOG<br/>DONE at least {SINCE}, DONE at most<br/>{UNTIL}"]:::out
  n7(["<b>Done</b><br/>{hours} hours and {miles} miles"]):::out
  n1 --> n2
  n2 -->|no| n3
  n2 -->|yes| n4
  n4 --> n5
  n5 --> n6
  n6 --> n7
  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
```

</details>

<a id="DIAG-CASECALENDAR-GOOGLE"></a>
## To my Google calendar

`DIAG-CASECALENDAR-GOOGLE` Is this what must happen?

```mermaid
flowchart TB
  n1(["<b>To my Google calendar</b>"]):::form
  n2["<b>Put on the Google calendar Case</b><br/><b>calendar</b><br/>rows of For my Google calendar"]:::out
  n3(["<b>Done</b><br/>Your calendar at Google and this list<br/>are the same now"]):::out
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
  n1(["<b>GOOGLE</b>"]):::form
  n2["<b>Put on the Google calendar Case</b><br/><b>calendar</b><br/>rows of AGENDA"]:::out
  n3(["<b>Done</b><br/>Your calendar at Google and this list<br/>are the same now"]):::out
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
