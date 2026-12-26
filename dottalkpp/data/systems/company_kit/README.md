# Company kit

Code that any sample company in `systems/` can use. It came out of Oregon Rain Forest LLC, the boat builder, so that the next
company starts with its own facts instead of a copy of the boats' code. Status: review-needed.

| File | Does |
|---|---|
| `workdays.py` | A calendar of workdays without holidays, and a year's orders spread over its months |
| `steps.py` | Asks questions of a company's year and writes steps to it, all or nothing, in x64base or in a SQLite copy |
| `record.py` | Compares the rows just made with the recorded ones, or records them |
| `table_drawing.py` | Draws tables as boxes and finds a clear path for the lines between them |
| `pictures/shapes.py`, `pictures/render.py` | Solid shapes, and a small renderer that makes a picture of them. Needs numpy and Pillow |
| `chromium.py` | Prints a page to PDF |

## Rules

- Nothing in here names a product, a town, a plant, an account or a table. The company hands those in.
- Read a company's facts when they are needed, never copy them when a file is loaded. The lessons in `labtalk/labs` change prices
  and stock in memory and run the year again.
- A change here can change every company. Afterwards run each company's own checks. For the boats, the rows of the year must
  still be the recorded ones, and `orf_pictures.py --check` and `orf_screens.py --check` ask for a new run when `pictures/` changes.

## Use

A script in a company's `scripts` folder puts `systems` on the path, then imports from the kit:

    sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
    from company_kit.workdays import Calendar

Still in the boat folder, because it still knows about boats: the generator, pay, books, build sheets, checks and the running loop.
