# Who Holds Up the Boats? v0

Status: draft
Audience: student, self-learner, instructor
Registry ID: lesson.student.who_holds_up_the_boats

## Purpose

A boat shop sent 29 of its 206 boat orders after the day the customer asked for. The report says that one
Erg is fuller than all the others: final assembly in Portland. Someone suggests adding a spot there and hiring one more fitter.

Would you? You will decide on paper first. Then you will look at what each late boat was really waiting
for, and decide again. At the end you find out what the records can't tell you.

## Source story

The company is Oregon Rain Forest LLC, a boat builder with plants in Medford and Portland, Oregon. **It is
fictional, and so are its customers, workers and suppliers.** Its hours, costs and volumes are estimates.

This lesson comes from a real mistake. In an earlier version of this year the shop built three kinds of boat, and Portland had one
welding spot. The project's own summary put two true facts side by side: that spot was at 102% of its hours, and 31 orders
were late. It concluded that welding "holds up the boats", and offered a lesson about hiring a second welder. Nobody had checked.
When we did, no late boat had waited for welding.

Then the jet sled came, and with it a second welding spot. So the fullest Erg is another one now, and it is tempting to make the same mistake again.

## Concepts

| Word | Meaning | In this lesson |
| --- | --- | --- |
| Erg | a place where a crew turns inputs into an output. SAP calls it a work center | `POR-FIT` is final assembly in Portland |
| Spot | room for one job at a time | Portland can weld two hulls at a time, and put two boats together |
| How full | hours worked, as a share of the hours open | 305 hours of work in a month with 336 open is 91% |
| Bottleneck | the step that sets the pace of everything after it | what you are looking for |
| Buffer | finished pieces on a shelf, so that the next step need not wait | welded hulls |
| Cause | what would have to change for the boat to leave on time | what step 4 shows |

## App, data and command

- Python 3. Nothing else to install, and no internet needed.
- One command: `labtalk/labs/who_holds_up_the_boats/late_boats.py`
- Data: one invented business year, 2025. Medford builds drift boats and lake boats. Portland builds bay skiffs and jet sleds. Two kinds
  of wooden boat are built in Medford, a few a year.

**Safety.** The program works in a temporary folder and deletes it afterwards. It changes no project file,
so you can run it as often as you like.

## Student Path

Open a terminal in the top folder of the project. On Windows, if `python` is not found, type
`.venv312\Scripts\python.exe` in its place.

**1. Decide first.** Here are some of the fullest Ergs, each in its fullest month:

| Erg | How full | Month |
| --- | --- | --- |
| Portland final assembly | 91% | March |
| Portland welding | 88% | August |
| Medford wood bay | 82% | June |
| Medford welding | 74% | February |

Choose one, and write one sentence saying why: a third spot and one more fitter for Portland's final assembly, a second shift
there, more welders somewhere, or something else. Then write how many of the 29 late orders you
think your choice would fix.

**2. Say what you should see.** Portland's crew takes a boat in only when every part for it is there. So if final assembly holds up the
boats, some late Portland boats had everything they needed on time, and still came out late. Write down one more thing that must be true. A
guess that could not turn out wrong tells you nothing.

**3. Look at the year.**

    python labtalk/labs/who_holds_up_the_boats/late_boats.py

Read the middle table first. "Something else" is where a boat goes when nothing was missing. How many are there? What did
Portland's late boats wait for, and what did Medford's?

**4. Follow single boats.**

    python labtalk/labs/who_holds_up_the_boats/late_boats.py --list

Find the order that was latest. Then find five orders that waited for the same thing at the same time. Then look at the dates of the orders that
waited for a hull. What do they have in common?

**5. Explain the puzzle.** Medford's welding was never more than 74% full, and yet its shelf ran out of hulls. How
can that be? Two facts help. The shop welds hulls at the same pace all year. Customers want drift boats most in
March to May, and lake boats in April to June.

**6. Test another way out.** Start the year with 5 more drift boat hulls and 5 more lake boat hulls in
Medford. Predict the number of late orders before you run it.

    python labtalk/labs/who_holds_up_the_boats/late_boats.py --more-hulls 5

Then find the smallest number with which no boat waits for a hull. If the program ever answers `STOP: nobody at plant ...`, the workers' hours
did not fit that version of the year. Try another number.

**7. Now doubt the records.** The company's year has a blind spot. It gives a boat its workdays in final assembly however many other
boats are there. So "something else" would be 0 even if the crew were buried in work. This is a separate sum. It
sends the year's boats through the two real spots, one after another, and counts how long each waits:

    python labtalk/labs/who_holds_up_the_boats/late_boats.py --queue POR-FIT
    python labtalk/labs/who_holds_up_the_boats/late_boats.py --queue POR-FIT --spots 3

Final assembly needs only 57% of its open hours over the year. Why do so many boats wait? Does this change your answer?

**8. Was the second welder right?** Portland got its second welding spot when the jet sled came. Check that decision. First as it is, then
with one spot, then with one spot and no sleds, and then with one spot open for two shifts:

    python labtalk/labs/who_holds_up_the_boats/late_boats.py --queue POR-WELD
    python labtalk/labs/who_holds_up_the_boats/late_boats.py --queue POR-WELD --spots 1
    python labtalk/labs/who_holds_up_the_boats/late_boats.py --queue POR-WELD --spots 1 --without-sleds
    python labtalk/labs/who_holds_up_the_boats/late_boats.py --queue POR-WELD --spots 1 --hours 16

Could Medford have welded the sled hulls instead? Work it out by hand. Its two spots are open 2 x 8 hours on 261 weekdays, and are 70% full over
the year. One sled hull takes about 47 hours to weld. Do 30 fit?

**9. Decide again, and ask who pays.** Write your answer for Portland's final assembly, and what you would want to know before you
spend the money. Fill in one line each for the fitters, the customers, the owners and the town. An hour in the shop
costs the company about $35, so one more full-time person costs about 2,080 x $35 = $72,800 a year.

## Expected Observations

The company's data is still growing, so your numbers may differ a little from these. They were printed on 2026-12-26
(UTC), with all six kinds of boat in the year.

**Step 3.** Nothing is in "something else":

    Erg          spots  whole year   fullest month
    POR-FIT          2         56%      91% 2025-03
    POR-WELD         2         74%      88% 2025-08
    MED-WOOD         1         44%      82% 2025-06
    MED-SEAT         1         35%      77% 2025-04
    MED-WELD         2         70%      74% 2025-02
    MED-FIT          2         33%      71% 2025-04

    Boat orders sent: 206. Sent after the day the customer asked for: 29.
    waited for                    Medford  Portland  days late, added up
    a hull                             18         0                   74
    a bought part                       2         7                   51
    the customer's credit               0         2                   57
    goods sold with the boat            0         0                    0
    something else                      0         0                    0

    Fewest hulls on the shelf at the end of a day:
      Medford   16 ft drift boat hull, welded     0  first on 2025-06-09
      Medford   14 ft lake boat hull, welded      0  first on 2025-06-04
      Portland  17 ft bay skiff hull, welded      0  first on 2025-07-10
      Portland  18 ft jet sled hull, welded       0  first on 2025-03-26

Portland's nine late orders waited for bought parts, or for the customer's credit. Nothing in the records says that final
assembly delayed one of them.

**Step 4.** The latest order, 56 workdays, was blocked because it would have taken the customer, a boat dealer, over its credit limit. Two credit
cases make up 57 of the 182 days. Five Portland boats waited for one delivery of interior coating, which costs the shop
$62 a gallon:

     order boat      wanted      sent        days late  waited for
       104 FG-BS17-S 2025-04-02  2025-04-04          2  a bought part: Interior coating
       105 FG-JS18   2025-04-02  2025-04-09          5  a bought part: Interior coating
       108 FG-BS17-F 2025-04-02  2025-04-04          2  a bought part: Interior coating
        82 FG-JS18   2025-04-04  2025-04-08          2  a bought part: Interior coating
        85 FG-JS18   2025-04-04  2025-04-15          7  a bought part: Interior coating
       600 FG-BS17-F 2025-08-26  2025-11-12         56  the customer's credit

The orders that waited for a hull all wanted their boat between June 19 and August 29.

**Step 5.** The busy months came first and the steady pace could not refill the shelf in time. Being full
is about hours. Being late is about having the right thing on the right day. An Erg can be too slow
for June and still have free hours over the year.

**Step 6.** Nobody was hired, and 29 late orders became 13. This is the middle of what it prints:

    10 more Medford hulls on the shelf on January 1. They cost 20,684.75 to make.

    Boat orders sent: 207. Sent after the day the customer asked for: 13.
    waited for                    Medford  Portland  days late, added up
    a hull                              0         0                    0
    a bought part                       2         8                   58
    the customer's credit               0         2                   62
    goods sold with the boat            0         1                    4
    something else                      0         0                    0

One order more waited for a part, and one for goods. Those are side effects: with more hulls, boats start on other
days, and the program's chance events (such as how late a supplier is) fall differently.

In our runs 3 of each was enough. With 1 of each, 6 orders still waited for a hull, and with 2 of each, 2 did.

**Step 7.** The separate sum tells another story:

    POR-FIT: 91 jobs, 2 spot(s), 8 hours a day
      hours needed, of the hours open: 57%
      jobs that wait more than a day:  39
      longest wait for a spot:         7.5 workdays
      average wait, last ten jobs:     0.3 workdays
    POR-FIT: 91 jobs, 3 spot(s), 8 hours a day
      hours needed, of the hours open: 38%
      jobs that wait more than a day:  8
      longest wait for a spot:         3.3 workdays
      average wait, last ten jobs:     0.0 workdays

The boats don't come evenly. Most of the waiting is from late January to early August, when several boats arrive in the same week. A boat is planned to be ready three
workdays before the customer wants it, so a wait of a few days can make it late. The records did not show this, because
the program that made them never lets a boat wait its turn. **"No sign of it in the data" is only worth something if the data could have
shown it.** So final assembly is still a suspect, and a third spot would help in spring. It would also stand empty for much of the autumn.

**Step 8.** With the sleds, one welding spot falls months behind. Without them, one was enough. A second shift would also do:

    POR-WELD: 73 jobs, 2 spot(s), 8 hours a day
      hours needed, of the hours open: 75%
      jobs that wait more than a day:  0
      longest wait for a spot:         0.3 workdays
      average wait, last ten jobs:     0.0 workdays
    POR-WELD: 73 jobs, 1 spot(s), 8 hours a day
      hours needed, of the hours open: 151%
      jobs that wait more than a day:  72
      longest wait for a spot:         137.1 workdays
      average wait, last ten jobs:     128.5 workdays
    POR-WELD: 44 jobs, 1 spot(s), 8 hours a day
      hours needed, of the hours open: 85%
      jobs that wait more than a day:  0
      longest wait for a spot:         0.3 workdays
      average wait, last ten jobs:     0.0 workdays
    POR-WELD: 73 jobs, 1 spot(s), 16 hours a day
      hours needed, of the hours open: 75%
      jobs that wait more than a day:  18
      longest wait for a spot:         2.1 workdays
      average wait, last ten jobs:     0.4 workdays

Medford: 2 x 8 x 261 is 4,176 hours, and 30% of that is about 1,250 free. Thirty sled hulls need about 1,400, so they don't fit.

**Step 9.** There is no single right answer. A good one says that the late orders of 2025 need hulls and coating on the shelf, not a fitter, and that
the wait for a fitting spot should be measured in the shop before anyone is hired.

## What to take away

1. **The fullest place is a suspect. It is not yet the cause.** Two true facts side by side do not explain each
   other. Follow the late orders one at a time and see what each one waited for.
2. **Ask what your records could never show.** A cause that nobody wrote down looks the same as a cause that isn't there.
3. A shelf of finished pieces can protect customers from a busy step. When the shelf is empty, even a step
   with free hours makes people wait.
4. An answer belongs to its question. A second welder would have solved nothing before the jet sled, and the shop could not do
   without one after it.

## Questions

1. Three more hulls of each kind cost about $12,400 to make, and the money sits on the shelf until they are
   used. What does the company get for it?
2. Instead of a bigger shelf, Medford could weld faster in winter and slower in summer. What would that mean for the
   welders?
3. One late delivery of coating held up five boats worth more than $17,000 each. What would you change so that a $62 gallon can't do that?
4. The credit orders came from a marina and a boat dealer. Should the shop have built their boats before they had paid their older invoices? Who would
   carry the risk?
5. A second shift and a second spot both need another worker. What else does each one need?
6. Go back to the time before the jet sled. The one welder has a bad year and welds only 6.5 hours a day. Try
   `--queue POR-WELD --spots 1 --without-sleds --hours 6.5`, then 7. Why does half an hour matter so much?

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

- **The company's year does not make a job wait for a free spot.** It gives every boat its planned workdays, however
  full the Erg is. The sum in steps 7 and 8 checks that part. It is simple too: it starts each job on the day its run began, and gives a spot
  one worker who is never on vacation.
- **It is one year with one set of chance events.** We rebuilt it with 11 others, each with its own customers. Medford's
  hulls were the most common cause in every one. But in 10 of the 11, between 1 and 10 Portland orders did
  wait for a hull, and in 7 of the 11 welding was Portland's fullest Erg, not final assembly. Try `--seed 4 --list`. Trace your own year,
  and do not copy this one's answer.
- All the hours of an aluminum boat are counted on the day it is finished. So a month can show more hours than were worked in it. Holidays are not
  taken off the open hours.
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
  conclusion that welding held up the boats was Claude's too, and so is the blind spot in step 7: Claude wrote the generator that has it.

## Instructor Notes

- Allow about an hour (an estimate, not yet timed with a class). Steps 1 and 9 work well in groups.
- Collect the step 1 answers before anyone runs the program. Many students may choose the fullest Erg. So did we.
- Steps 2 and 7 are the heart of the lesson. Good answers to step 2: Portland's late boats started on time; there is a line of boats in front of final assembly.
- Let students enjoy being right after step 3. Then ask in step 7 how the table would look if final assembly were the cause. It would look the same.
- Question 5: a second spot needs room, tools and, for welding, a hull jig. A second shift needs someone to
  lead it, and people willing to work evenings.
- Question 6: at 7 hours a day the work takes 97% of the time, and at 6.5 it takes 104%. Above 100% the line only grows.

## Next Gate

The owner reviews the draft. Then a student who did not write it follows it on Windows. The steps were run
on Linux only.
