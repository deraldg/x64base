"""What follows from a company's facts: weights, which step takes a part in, the loan's payments, wear. co is the facts module."""
from __future__ import annotations


def weight(co, m):
    """Pounds. A bought part has its own; anything we make weighs what its parts do, without offcuts, gas and what else came out of them."""
    if m in co.BOUGHT:
        return co.BOUGHT[m][3]
    if m in co.BYPRODUCTS:
        return co.BYPRODUCTS[m][3]
    return sum(q * weight(co, p) for p, q, _offcut in co.MADE[m][4] if p not in co.USED_UP) - sum(q * weight(co, p) for p, q in co.ALSO_MAKES.get(m, {}).items())


def erg_name(co, code, plant):
    """Short name of an Erg, such as MED-WELD."""
    return f"{co.PLANT_CODES[plant]}-{co.ERG_KINDS[code][0]}"


def takes_at(co, m, part):
    """The number of the step of `m` that takes `part` in: 0 for the first."""
    for i, (_code, text, _hours) in enumerate(co.MADE[m][5]):
        if part in co.STEP_TAKES_IN.get(text, ()):
            return i
    code = next((c for c, parts in co.TAKES_IN.items() if part in parts), co.ASSEMBLY)
    return [step[0] for step in co.MADE[m][5]].index(code)


def step_makes(co, m, i):
    """What step i of `m` hands on."""
    return co.MADE[m][2] if i == len(co.MADE[m][5]) - 1 else co.STEP_MAKES[co.MADE[m][5][i][1]]


def loan_payments(loan, percent, months):
    """Month by month: (interest, paid back)."""
    rate, left, plan = percent / 1200, loan, []
    payment = round(loan * rate / (1 - (1 + rate) ** -months), 2)
    for month in range(months):
        interest = round(left * rate, 2)
        back = round(left if month == months - 1 else payment - interest, 2)
        left = round(left - back, 2)
        plan.append((interest, back))
    return plan


def worn_off(worth, years, months):
    """How much of a machine has worn off after this many months."""
    return round(worth * min(months, years * 12) / (years * 12), 2)
