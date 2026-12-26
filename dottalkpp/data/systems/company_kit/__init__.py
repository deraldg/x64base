"""Code any sample company can use. Nothing in here knows what a company makes, where it is, or what its tables hold.

A company's own folder keeps its facts, its rules, its words and its drawings, and hands them in. Nothing here copies a
fact when it is loaded, because the lessons change a company's facts in memory and run its year again.

To use it, put the folder that holds company_kit on the path (README.md says how).
"""


class Problem(Exception):
    """Something does not agree, or is missing, and the person can put it right. Programs print it after STOP."""
