# Who Holds Up the Boats? v0

Status: draft
Audience: student, self-learner, instructor
Registry ID: lesson.student.who_holds_up_the_boats

## Purpose

A boat shop sent 31 of its 172 boat orders after the day the customer asked for. The report says that one
welding spot is more than full. Someone suggests hiring a second welder.

Would you? You will decide on paper first. Then you will look at what each late boat was really waiting
for, and decide again.

## Source story

The company is Oregon Rain Forest LLC, a boat builder with plants in Medford and Portland, Oregon. **It is
fictional, and so are its customers, workers and suppliers.** Its hours, costs and volumes are estimates.

This lesson comes from a real mistake. The project's own summary of the year put two true facts side by
side: Portland's welding was at 102% of its hours, and 31 orders were late. It concluded that welding "holds up the
boats", and offered a lesson about hiring a second welder. Nobody had checked. When we did, the conclusion was wrong.

## Concepts

| Word | Meaning | In this lesson |
| --- | --- | --- |
| Erg | a place where a crew turns inputs into an output. SAP calls it a work center | `POR-WELD` is welding in Portland |
| Spot | room for one job at a time | Portland can weld one hull at a time, Medford two |
| How full | hours worked, as a share of the hours open | 163 hours of work in a month with 160 open is 102% |
| Bottleneck | the step that sets the pace of everything after it | what you are looking for |
| Buffer | finished pieces on a shelf, so that the next step need not wait | welded hulls |
| Cause | what would have to change for the boat to leave on time | what step 4 shows |

## App, data and command

- Python 3. Nothing else to install, and no internet needed.
- One command: `labtalk/labs/who_holds_up_the_boats/late_boats.py`
- Data: one invented business year, 2025. Medford builds drift boats and lake boats. Portland builds bay skiffs.

**Safety.** The program works in a temporary folder and deletes it afterwards. It changes no project file,
so you can run it as often as you like.

## Student Path

Open a terminal in the top folder of the project. On Windows, if `python` is not found, type
`.venv312\Scripts\python.exe` in its place.

**1. Decide first.** Here are the fullest Ergs, each in its fullest month:

| Erg | How full | Month |
| --- | --- | --- |
| Portland welding | 102% | November |
| Portland fitting | 95% | June |
| Medford welding | 74% | November |
| Medford seat shop | 68% | May |

Choose one, and write one sentence saying why: hire a second welder for Portland, add a second shift
there, move some of its welding to Medford, or something else. Then write how many of the 31 late orders you
think your choice would fix.

**2. Say what you should see.** If Portland's welding holds up the boats, then some late Portland boats waited for
a hull. Write down one more thing that must be true. A guess that could not turn out wrong tells you nothing.

**3. Look at the year.**

    python labtalk/labs/who_holds_up_the_boats/late_boats.py

Read the middle table first. How many boats in Portland waited for a hull? Then read the last table.
What does it tell you about Portland's shelf? About Medford's?

**4. Follow single boats.**

    python labtalk/labs/who_holds_up_the_boats/late_boats.py --list

Find the order that was latest, and one that waited for something cheap. Then look at the dates of the orders that
waited for a hull. What do they have in common?

**5. Explain the puzzle.** Medford's welding was never more than 74% full, and yet its shelf ran out of hulls. How
can that be? Two facts help. The shop welds hulls at the same pace all year. Customers want drift boats most in
March to May, and lake boats in April to June.

**6. Test another way out.** Start the year with 5 more drift boat hulls and 5 more lake boat hulls in
Medford. Predict the number of late orders before you run it.

    python labtalk/labs/who_holds_up_the_boats/late_boats.py --more-hulls 5

Then find the smallest number that still works. If the program answers `STOP: nobody at plant ...`, the workers' hours
did not fit that version of the year. Try another number.

**7. Now ask when a second welder is right.** The company plans a new boat for Portland, the jet sled, 30 a
year. Nobody has set the hours for its hull, so we use the bay skiff's as a stand-in. This is a separate
sum: it sends the hulls through one welding spot, one after another.

    python labtalk/labs/who_holds_up_the_boats/late_boats.py --queue
    python labtalk/labs/who_holds_up_the_boats/late_boats.py --queue --extra 30

Now try your ideas from step 1. A second spot, and then one spot open for two shifts:

    python labtalk/labs/who_holds_up_the_boats/late_boats.py --queue --extra 30 --spots 2
    python labtalk/labs/who_holds_up_the_boats/late_boats.py --queue --extra 30 --hours 16

**8. Work out the third idea by hand.** Medford's two spots are open 2 x 8 hours on 261 weekdays, and are 69% full over
the year. How many hours are free? One bay skiff hull takes about 40 hours to weld. Do 30 fit? What does the number leave
out?

**9. Decide again, and ask who pays.** Write two answers: one for 2025 as it was, and one for a year with
the jet sled. For each, fill in one line for the welders, the customers, the owners and the town. An hour in the shop
costs the company about $35, so a full-time welder costs about 2,080 x $35 = $72,800 a year.

## Expected Observations

The company's data is still growing, so your numbers may differ a little from these. They were printed on 2026-12-26
(UTC), with the data of pull request 974.

**Step 3.** No Portland boat waited for a hull. Portland's shelf never held fewer than 3:

    Erg          spots  whole year   fullest month
    POR-WELD         1         84%     102% 2025-11
    POR-FIT          1         56%      95% 2025-06
    MED-WELD         2         69%      74% 2025-11
    MED-SEAT         1         30%      68% 2025-05
    MED-FIT          2         33%      67% 2025-04
    MED-CUT          1         48%      65% 2025-05

    Boat orders sent: 172. Sent after the day the customer asked for: 31.
    waited for                    Medford  Portland  days late, added up
    a hull                             15         0                   66
    a bought part                       3         5                   40
    the customer's credit               0         4                  246
    goods sold with the boat            4         0                   30

    Fewest hulls on the shelf at the end of a day:
      Medford   16 ft drift boat hull, welded     0  first on 2025-05-23
      Medford   14 ft lake boat hull, welded      0  first on 2025-06-03
      Portland  17 ft bay skiff hull, welded      3  first on 2025-08-19

Portland's nine late orders waited for bought parts, or for the customer's credit. **A second welder would not have
sent one of them earlier.**

**Step 4.** The latest order, 82 workdays, was blocked because the order would have taken the customer, a marina, over its credit limit. Four credit
cases make up 246 of the 382 days. Three boats, already built, stood waiting for a first aid kit that sells
for $39:

     order boat      wanted      sent        days late  waited for
       214 FG-BS17-S 2025-05-06  2025-08-28         82  the customer's credit
       472 FG-DB16   2025-08-07  2025-08-25         12  goods sold with the boat: First aid kit
       659 FG-DB16   2025-09-29  2025-10-13         10  goods sold with the boat: First aid kit
       649 FG-DB16   2025-10-03  2025-10-13          6  goods sold with the boat: First aid kit

The orders that waited for a hull all wanted their boat between June 9 and September 8.

**Step 5.** The busy months came first and the steady pace could not refill the shelf in time. Being full
is about hours. Being late is about having the right thing on the right day. An Erg can be too slow
for June and still have free hours over the year.

**Step 6.** Nobody was hired, and 31 late orders became 14:

    10 more Medford hulls on the shelf on January 1. They cost 20,684.75 to make.

    Boat orders sent: 172. Sent after the day the customer asked for: 14.
    waited for                    Medford  Portland  days late, added up
    a hull                              0         0                    0
    a bought part                       3         4                   31
    the customer's credit               0         4                  224
    goods sold with the boat            3         0                   13

    Fewest hulls on the shelf at the end of a day:
      Medford   16 ft drift boat hull, welded     2  first on 2025-06-03
      Medford   14 ft lake boat hull, welded      1  first on 2025-07-15
      Portland  17 ft bay skiff hull, welded      2  first on 2025-09-26

One late order fewer waited for a part, and one fewer for goods. Those are side effects: with more hulls, boats start on other
days, and the program's chance events (such as how late a supplier is) fall differently.

In our runs 4 of each was enough, and 1 and 3 stopped for lack of workers' hours.

**Step 7.** As the year was, hulls hardly wait. With 30 more, one spot falls months behind, and either idea
fixes it:

    Portland welding: 44 hulls, 1 spot(s), 8 hours a day
      hours needed, of the hours open: 86%
      longest wait for a spot:         0.2 workdays
      average wait, last ten hulls:    0.0 workdays
    Portland welding: 74 hulls, 1 spot(s), 8 hours a day
      hours needed, of the hours open: 144%
      longest wait for a spot:         114.1 workdays
      average wait, last ten hulls:    108.0 workdays
    Portland welding: 74 hulls, 2 spot(s), 8 hours a day
      hours needed, of the hours open: 72%
      longest wait for a spot:         0.2 workdays
      average wait, last ten hulls:    0.0 workdays
    Portland welding: 74 hulls, 1 spot(s), 16 hours a day
      hours needed, of the hours open: 72%
      longest wait for a spot:         2.0 workdays
      average wait, last ten hulls:    0.4 workdays

**Step 8.** 2 x 8 x 261 is 4,176 hours, and 31% of that is about 1,290 free. Thirty hulls need about 1,200, so they just fit. That leaves
out the welders' own hours, holidays, the truck that must carry each hull to Portland, and any growth in Medford.

**Step 9.** There is no single right answer for the year with the jet sled. For 2025, the data does not support
a second welder.

## What to take away

1. **The fullest place is a suspect. It is not yet the cause.** Two true facts side by side do not explain each
   other. Follow the late orders one at a time and see what each one waited for.
2. A shelf of finished pieces can protect customers from a busy step. When the shelf is empty, even a step
   with free hours makes people wait.
3. Counting and adding up give different answers. A hull was the most common cause. Credit cost the most days.
4. An answer belongs to its question. A second welder solves nothing in this 2025, and may be needed as soon as the
   jet sled comes.

## Questions

1. Five more hulls of each kind cost $20,684.75 to make, and the money sits on the shelf until they are
   used. What does the company get for it?
2. Instead of a bigger shelf, Medford could weld faster in winter and slower in summer. What would that mean for the
   welders?
3. The first aid kits ran out three times in the year. What would you change so that a $39 item can't stop a $6,400 boat?
4. The four credit orders came from two marinas. Should the shop have built their boats before they had paid their older invoices? Who would
   carry the risk?
5. A second shift and a second spot both need another welder. What else does each one need?
6. Portland's welder has a bad month and is welding only 6.5 hours a day. Try `--queue --hours 6.5`, then 7. Why does
   half an hour matter so much?

## Where the numbers come from

| On the screen | Read from |
| --- | --- |
| how full | `RUN_STEPS` (minutes reported), `BOM_STEPS` (which Erg), `ERGS` (spots and hours open) |
| sent late | `ORDERS` (day asked for) and `MOVES` (day sent) |
| waited for | `RUNS` (planned start), `RUN_PARTS` (what the boat needs) and `MOVES` (what was on the shelf each evening) |
| fewest hulls | `MOVES`, added up day by day |

These are the company's own names. `SAP_NAMES.md`, in the company's folder, says what the ERP system SAP S/4HANA calls each one.

Each late order gets one cause, for the boat in it that was finished last. If that boat was ready by the day asked for, the
order waited for goods. If a credit block delayed its start, the cause is credit. Otherwise it is whatever
was missing on the last evening before the boat was started, and a hull counts before a bought part.

## Where the comparison stops

- **The company's year does not make a job wait for a free spot.** It gives every bay skiff hull 8 workdays, however
  full the Erg is. So the year alone cannot prove that welding was fast enough. The sum in step 7 checks
  that part: with 8 welding hours a day the longest wait is a fifth of a day. At 6.5 hours a day it would be more
  than 18 days, and welding would be a real problem.
- **It is one year with one set of chance events.** We rebuilt it with 11 others, each with its own customers. Medford's
  hulls were the most common cause in every one. But in 10 of the 11, between 1 and 10 Portland orders did
  wait for a hull, and Portland fitting was fuller than welding in all 11. Try `--seed 4 --list`. Trace your own year,
  and do not copy this one's answer.
- All the hours of a hull are counted on the day it is finished. That is part of why November shows 102%, while the
  whole year shows 84%. Holidays are not taken off the open hours.
- The program uses the SQLite copy of the year. Asking the same questions in DotTalk++ is a later version of
  this lesson.
- Nobody has tested whether this lesson teaches the idea well.

## Proof Links

- `proof.lesson.who_holds_up_the_boats`: the runs of the program, its tests, and the 11 other years
- `labtalk/labs/who_holds_up_the_boats/late_boats.py`
- `dottalkpp/data/systems/oregon_rain_forest/README.md`: the company, and what is simplified
- The lesson before this one: `labtalk/lessons/student/what_should_we_charge_v0.md`

Not affiliated with or endorsed by SAP SE. SAP and S/4HANA are trademarks of SAP SE.

## Credits

- **Derald**, the project owner: the Erg, the idea that this company's choices are business lessons, and the yes to
  this one.
- **Claude** (Anthropic, `member.ai.claude`): the company's data, the lesson, the program and its tests. The wrong
  conclusion that welding held up the boats was Claude's too.

## Instructor Notes

- Allow about 50 minutes (an estimate, not yet timed with a class). Steps 1 and 9 work well in groups.
- Collect the step 1 answers before anyone runs the program. Many students may choose the second welder. So did we.
- Step 2 is the heart of the lesson. Good answers: Portland's shelf of hulls was empty on some day; Portland's late
  boats started on a day a hull was finished.
- Question 5: a second spot needs room, a hull jig and a welding machine. A second shift needs someone to
  lead it, and people willing to work evenings.
- Question 6: at 7 hours a day the work takes 98% of the time, and at 6.5 it takes 105%. Above 100% the line only grows.

## Next Gate

The owner reviews the draft. Then a student who did not write it follows it on Windows. The steps were run
on Linux only.
