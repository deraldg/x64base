"""Long Tom Creamery: its tables. They are the kit's, with batches, tests, standing orders and credits, and our words for some of them."""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from company_kit import books, tables  # noqa: E402

T = tables.with_byproducts(tables.with_credits(tables.with_standing_orders(tables.with_tests(tables.with_batches(tables.for_company({
    ("PARTS", "KIND"): "PART for milk, culture and packing, PRODUCT for yogurt, cheese and whey",
    ("PARTS", "FAMILY"): "What it belongs with: MILK, CULTURE, FRUIT, PACKING, YOGURT, CHEESE, WHEY",
    ("CUSTOMERS", "KIND"): "COOP, GROCER, CAFE, SCHOOL or FARM",
    ("RUNS", "QTY"): "Tubs, cups or wheels in the vat",
}))))))
T = tables.finer(tables.finer(T, "BOM_LINES", "QTY", 6), "BOM_STEPS", "MINUTES", 6)     # a recipe is for one tub out of a vat of 1,400
LINES = books.Lines({
    "Paid above or below the planned part price": "Paid above or below the planned price", "Parts to build with": "Milk, culture and tubs",
    "Finished products and options": "Yogurt, cheese and whey", "Unfinished work": "Yogurt and cheese being made", "Thrown out past its day": "Milk, yogurt and cheese thrown out",
    "Credits for goods gone bad at a customer": "Credits for tubs that expired in a store",
}, batches=True, credits=True)
