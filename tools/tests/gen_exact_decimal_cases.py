#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: tools
# layer: test
# owns: writes src/tests/exact_decimal_cases.inc from Python's decimal module (DQ-0235)
# project: project.x64base.runtime
# lane: AIF-207
# owner: member.derald
# status: supported
"""Cases for dottalkpp_exact_decimal_test, answered by Python's decimal module.

    python tools/tests/gen_exact_decimal_cases.py > src/tests/exact_decimal_cases.inc

The seed is fixed, so the file only changes when this script does.
"""
import decimal
import random
from decimal import Decimal

decimal.getcontext().prec = 200
LIMIT = Decimal(10) ** 38


def text(value):
    """Plain digits, no trailing zeros after the point; "!" past 38 digits."""
    value = value.normalize()
    sign, digits, exponent = value.as_tuple()
    if len(digits) + max(exponent, 0) > 38:
        return "!"
    out = format(value, "f")
    return "0" if value == 0 else out


def rounded(value, places):
    return value.quantize(Decimal(1).scaleb(-places), rounding=decimal.ROUND_HALF_UP)


def answer(a, op, b):
    x = Decimal(a)
    if op == "r":
        return text(rounded(x, int(b)))
    y = Decimal(b)
    if op == "a":   # AVG: the total over a count, to six decimals
        return text(rounded(x / y, 6))
    return text(x + y if op == "+" else x - y if op == "-" else x * y)


CASES = [
    ("1.005", "r", "2"), ("-1.005", "r", "2"), ("2.675", "r", "2"), ("0.5", "r", "0"), ("-0.5", "r", "0"),
    ("0.49999999999999999999", "r", "0"), ("1250", "r", "-2"), ("49", "r", "-2"), ("50", "r", "-2"),
    ("99999999999999999999999999999999999999", "r", "-1"), ("9.9999999999999999999999999999999999999", "r", "2"),
    ("0.1", "*", "3"), ("0.1", "+", "0.2"), ("1.1", "*", "1.1"), ("0.06", "-", "0.01"),
    ("123456789012345.67", "+", "0.01"), ("1.3225", "*", "1.3225"),
    ("99999999999999999999999999999999999999", "+", "1"), ("99999999999999999999999999999999999999", "-", "-1"),
    ("99999999999999999999999999999999999998", "+", "1"), ("9999999999999999999", "*", "9999999999999999999"),
    ("10000000000000000000", "*", "10000000000000000000"), ("0.00000000000000000001", "*", "0.00000000000000000001"),
    ("12345678901234567890", "*", "0.5"), ("18446744073709551615", "+", "1"), ("18446744073709551616", "-", "1"),
    ("0.0000005", "a", "1"), ("-0.000001", "a", "2"), ("0.000001", "a", "3"), ("1", "a", "4294967296"),
    ("99999999999999999999999999999999", "a", "18446744073709551615"), ("7", "a", "4294967297"),
    ("10000000000000000000000000000000000000", "+", "0.1"), ("5.0000000000000000000", "*", "2.0000000000000000000"),
]


def main():
    rng = random.Random(20261223)

    def number(limit):
        n = rng.randint(1, limit)
        digits = "".join(rng.choice("0123456789") for _ in range(n))
        point = rng.randint(0, n)
        whole, part = digits[:point] or "0", digits[point:]
        return ("-" if rng.random() < 0.4 else "") + whole + ("." + part if part else "")

    cases = list(CASES)
    for limit in (6, 19, 26, 38):
        for _ in range(150):
            cases.append((number(limit), rng.choice("+-*"), number(limit)))
        for _ in range(60):
            cases.append((number(limit), "r", str(rng.randint(-3, 12))))
    for limit in (6, 19, 26, 32):
        for _ in range(100):
            cases.append((number(limit), "a", str(rng.randint(1, 10 ** rng.randint(1, 19)))))
    print("// Written by tools/tests/gen_exact_decimal_cases.py (Python decimal). Do not edit by hand.")
    for a, op, b in cases:
        print('{"%s", \'%s\', "%s", "%s"},' % (a, op, b, answer(a, op, b)))


if __name__ == "__main__":
    main()
