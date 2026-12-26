# Who Holds Up the Boats? v0

Status: draft
Audience: student, self-learner, instructor
Registry ID: lesson.student.who_holds_up_the_boats

## Purpose

A boat shop sent 30 of its 206 boat orders after the day the customer asked for. The report says that one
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
| How full | hours worked, as a share of the hours open | 302 hours of work in a month with 336 open is 90% |
| Bottleneck | the step that sets the pace of everything after it | what you are looking for |
| Buffer | finished pieces on a shelf, so that the next step need not wait | welded hulls |
| Forecast | a guess at what customers will want, made before they order | how many hulls of each kind to weld |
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
| Portland final assembly | 104% | March |
| Portland welding | 90% | March |
| Medford welding | 79% | March |
| Medford wood bay | 76% | June |

More than 100% looks impossible. All the hours of an aluminum boat are counted on the day it is finished, and some of March's boats were begun in February.

Choose one, and write one sentence saying why: a third spot and one more fitter for Portland's final assembly, a second shift
there, more welders somewhere, or something else. Then write how many of the 30 late orders you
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

Find the order that was latest. Then find four orders that waited for the same thing at the same time. Then look at the dates and the boats of Medford's orders that
waited for a hull. What do they have in common?

**5. Explain the puzzle.** Medford's welding was never more than 79% full, and yet its shelf ran out of hulls. How
can that be? A hull is welded weeks before anyone orders the boat, so somebody has to guess. The planner guessed in November 2024 that 2025 would
sell what 2024 had sold, and looked again in April, July and October. See the guess, and what customers wanted:

    python labtalk/labs/who_holds_up_the_boats/late_boats.py --forecast

Which hull did the shop weld too few of, and which too many? In which month could the planner first have known?

**6. Test another way out.** Start the year with 5 more drift boat hulls and 5 more lake boat hulls in
Medford. Predict the number of late orders before you run it.

    python labtalk/labs/who_holds_up_the_boats/late_boats.py --more-hulls 5

Then find the smallest number with which no Medford boat waits for a hull. If the program ever answers `STOP: nobody at plant ...`, the workers' hours
did not fit that version of the year. Try another number.

**7. Now doubt the records.** The company's year has a blind spot. It gives a boat its workdays in final assembly however many other
boats are there. So "something else" would be 0 even if the crew were buried in work. This is a separate sum. It
sends the year's boats through the two real spots, one after another, and counts how long each waits:

    python labtalk/labs/who_holds_up_the_boats/late_boats.py --queue POR-FIT
    python labtalk/labs/who_holds_up_the_boats/late_boats.py --queue POR-FIT --spots 3

Final assembly needs only 56% of its open hours over the year. Why do so many boats wait? Does this change your answer?

**8. Was the second welder right?** Portland got its second welding spot when the jet sled came. Check that decision. First as it is, then
with one spot, then with one spot and no sleds, and then with one spot open for two shifts:

    python labtalk/labs/who_holds_up_the_boats/late_boats.py --queue POR-WELD
    python labtalk/labs/who_holds_up_the_boats/late_boats.py --queue POR-WELD --spots 1
    python labtalk/labs/who_holds_up_the_boats/late_boats.py --queue POR-WELD --spots 1 --without-sleds
    python labtalk/labs/who_holds_up_the_boats/late_boats.py --queue POR-WELD --spots 1 --hours 16

Could Medford have welded the sled hulls instead? Work it out by hand. Its two spots are open 2 x 8 hours on 261 weekdays, and are 69% full over
the year. One sled hull takes about 47 hours to weld. Do 30 fit?

**9. Decide again, and ask who pays.** Write your answer for Portland's final assembly, and what you would want to know before you
spend the money. Fill in one line each for the fitters, the customers, the owners and the town. An hour in the shop
costs the company about $35, so one more full-time person costs about 2,080 x $35 = $72,800 a year.

## Expected Observations

The company's data is still growing, so your numbers may differ a little from these. They were printed on 2026-12-26
(UTC), with all six kinds of boat in the year and hulls welded to a forecast.

**Step 3.** Nothing is in "something else":

    Erg          spots  whole year   fullest month
    POR-FIT          2         56%     104% 2025-03
    POR-WELD         2         73%      90% 2025-03
    MED-WELD         2         69%      79% 2025-03
    MED-WOOD         1         43%      76% 2025-06
    MED-FIT          2         33%      73% 2025-04
    MED-SEAT         1         35%      66% 2025-04

    Boat orders sent: 206. Sent after the day the customer asked for: 30.
    waited for                    Medford  Portland  days late, added up
    a hull                             14         1                  103
    a bought part                       3         8                   35
    the customer's credit               0         2                   82
    goods sold with the boat            1         1                    6
    something else                      0         0                    0

    Fewest hulls on the shelf at the end of a day:
      Medford   16 ft drift boat hull, welded     0  first on 2025-06-18
      Medford   14 ft lake boat hull, welded      0  first on 2025-06-03
      Portland  17 ft bay skiff hull, welded      0  first on 2025-07-10
      Portland  18 ft jet sled hull, welded       0  first on 2025-03-25

Portland's twelve late orders waited for bought parts, goods, a hull, or the customer's credit. Nothing in the records says that final
assembly delayed one of them.

**Step 4.** The latest order, 79 workdays, was blocked because it would have taken the customer, a boat dealer, over its credit limit. Two credit
cases make up 82 of the 226 days. Four Portland boats waited for one delivery of floor plate, which costs the shop
$4.14 a pound:

     order boat      wanted      sent        days late  waited for
       104 FG-BS17-S 2025-04-02  2025-04-03          1  a bought part: Aluminum diamond plate, floor
       105 FG-JS18   2025-04-02  2025-04-08          4  a bought part: Aluminum diamond plate, floor
       108 FG-BS17-F 2025-04-02  2025-04-03          1  a bought part: Aluminum diamond plate, floor
        82 FG-JS18   2025-04-04  2025-04-07          1  a bought part: Aluminum diamond plate, floor
       600 FG-BS17-F 2025-08-26  2025-12-15         79  the customer's credit

Medford's orders that waited for a hull all wanted their boat between June 16 and August 29. Thirteen of the fourteen wanted a lake boat.

**Step 5.** The shop expected the wrong mix. These are the two boats that Medford welds:

    16 ft drift boat hull, welded
                                  01  02  03  04  05  06  07  08  09  10  11  12  year
      expected in November 2024    4   9  16  17  16  12   8   6   6   3   2   1   100
      customers wanted             4   7  13  14  14  11   7   5   6   4   3   2    90
      hulls to weld                9   7   9   7   8   6   7   7   7   8   6   7    88

    14 ft lake boat hull, welded
                                  01  02  03  04  05  06  07  08  09  10  11  12  year
      expected in November 2024    1   2   4   7  10  10   7   4   2   1   1   2    51
      customers wanted             1   2   6  10  12  11   8   4   2   1   1   2    60
      hulls to weld                4   4   5   5   6   5   5   5   6   5   5   5    60

Last year brought more drift boat orders and fewer lake boat orders than this year. So all winter Medford welded hulls for drift boats that nobody
ordered, and too few lake boats. In April the shop saw it and changed the plan: 16 lake boat hulls from April to June, where the winter's plan had 12. But April to June is when
customers want 33 lake boats, and the shelf was empty by June 3. Being full
is about hours. Being late is about having the right thing on the right day.

**Step 6.** Nobody was hired, and 30 late orders became 15. This is the middle of what it prints:

    10 more Medford hulls on the shelf on January 1. They cost 20,684.75 to make.

    Boat orders sent: 205. Sent after the day the customer asked for: 15.
    waited for                    Medford  Portland  days late, added up
    a hull                              0         1                    7
    a bought part                       2        10                   54
    the customer's credit               0         2                   75
    goods sold with the boat            0         0                    0
    something else                      0         0                    0

Two orders more in Portland waited for a part. That is a side effect: with more hulls, boats start on other
days, and the program's chance events (such as how late a supplier is) fall differently.

In our runs 4 of each was enough for Medford. With 1 of each, 9 of its orders still waited for a hull, with 2 of each 4 did, and with 3 of each 2 did.
Only the lake boats were short, so most of the drift boat hulls would have sat there. A better forecast would have cost nothing.

**Step 7.** The separate sum tells another story:

    POR-FIT: 90 jobs, 2 spot(s), 8 hours a day
      hours needed, of the hours open: 56%
      jobs that wait more than a day:  35
      longest wait for a spot:         5.2 workdays
      average wait, last ten jobs:     0.0 workdays
    POR-FIT: 90 jobs, 3 spot(s), 8 hours a day
      hours needed, of the hours open: 38%
      jobs that wait more than a day:  3
      longest wait for a spot:         3.2 workdays
      average wait, last ten jobs:     0.0 workdays

The boats don't come evenly. Several arrive in the same week, and most of those weeks are in the busy half of the year. A boat is planned to be ready three
workdays before the customer wants it, so a wait of a few days can make it late. The records did not show this, because
the program that made them never lets a boat wait its turn. **"No sign of it in the data" is only worth something if the data could have
shown it.** So final assembly is still a suspect, and a third spot would help in spring. It would also stand empty for much of the autumn.

**Step 8.** With the sleds, one welding spot falls months behind. Without them, one was enough. A second shift would also do:

    POR-WELD: 72 jobs, 2 spot(s), 8 hours a day
      hours needed, of the hours open: 74%
      jobs that wait more than a day:  0
      longest wait for a spot:         0.3 workdays
      average wait, last ten jobs:     0.0 workdays
    POR-WELD: 72 jobs, 1 spot(s), 8 hours a day
      hours needed, of the hours open: 148%
      jobs that wait more than a day:  71
      longest wait for a spot:         131.1 workdays
      average wait, last ten jobs:     121.8 workdays
    POR-WELD: 43 jobs, 1 spot(s), 8 hours a day
      hours needed, of the hours open: 82%
      jobs that wait more than a day:  0
      longest wait for a spot:         0.3 workdays
      average wait, last ten jobs:     0.1 workdays
    POR-WELD: 72 jobs, 1 spot(s), 16 hours a day
      hours needed, of the hours open: 74%
      jobs that wait more than a day:  15
      longest wait for a spot:         2.5 workdays
      average wait, last ten jobs:     0.5 workdays

Medford: 2 x 8 x 261 is 4,176 hours, and 31% of that is about 1,290 free. Thirty sled hulls need about 1,400, so they don't fit.

**Step 9.** There is no single right answer. A good one says that the late orders of 2025 need the right hulls and floor plate on the shelf, not a fitter, and that
the wait for a fitting spot should be measured in the shop before anyone is hired.

## What to take away

1. **The fullest place is a suspect. It is not yet the cause.** Two true facts side by side do not explain each
   other. Follow the late orders one at a time and see what each one waited for.
2. **Ask what your records could never show.** A cause that nobody wrote down looks the same as a cause that isn't there.
3. A shelf of finished pieces can protect customers from a busy step. It has to hold the right pieces, and what is right was decided
   months before by a forecast. When that is wrong, even a step with free hours makes people wait.
4. An answer belongs to its question. A second welder would have solved nothing before the jet sled, and the shop could not do
   without one after it.

## Questions

1. Four more hulls of each kind cost about $16,500 to make, and the money sits on the shelf until they are
   used. What does the company get for it?
2. Instead of a bigger shelf, Medford could weld faster in winter and slower in summer. What would that mean for the
   welders?
3. One delivery of floor plate held up four orders worth more than $28,000 each. It came on the day it was promised. What would you change so that plate at $4 a pound can't do that?
4. The credit orders came from a marina and a boat dealer. Should the shop have built their boats before they had paid their older invoices? Who would
   carry the risk?
5. A second shift and a second spot both need another worker. What else does each one need?
6. The first forecast was last year's sales. What else could the planner have asked or looked at in November? What would you do in March,
   when lake boat orders come in faster than expected?
7. Go back to the time before the jet sled. The one welder has a bad year and welds only 6.5 hours a day. Try
   `--queue POR-WELD --spots 1 --without-sleds --hours 6.5`, then 7. Why does half an hour matter so much?

## Where the numbers come from

| On the screen | Read from |
| --- | --- |
| how full | `RUN_STEPS` (minutes reported), `BOM_STEPS` (which Erg), `ERGS` (spots and hours open) |
| expected, wanted, to weld | `FORECASTS` and `FORECAST_LINES`, beside `ORDERS` and `ORDER_LINES` |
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
  hulls were the most common cause in every one. But in all 11, between 2 and 13 Portland orders waited for a hull too,
  and in 2 of the 11 welding was Portland's fullest Erg, not final assembly. Try `--seed 4 --list`. Trace your own year,
  and do not copy this one's answer.
- Customers want the same number of each boat in each month in every one of those years. Only who they are and the chance events differ. So the forecast is wrong in the same
  way every time. Real years are not like that.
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
- Question 6: ask who gets hurt by each kind of wrong guess. Too many hulls tie up money. Too few cost customers their summer.
- Question 7: at 7 hours a day the work takes 94% of the time, and at 6.5 it takes 101%. Above 100% the line only grows.

## Next Gate

The owner reviews the draft. Then a student who did not write it follows it on Windows. The steps were run
on Linux only.
