"""Grade REGRESSION TRIGGERVETO's two-pass autocommit continuation probe.

Exit 0: no silent staging, 1: reproduced defect, 2: invalid/missing experiment.
The native arm still grades its existing trigger/retention/recovery invariants.
"""
import re
import sys
from pathlib import Path


def grade(text):
    blocks = re.findall(
        r'^AIF177-AUTOCOMMIT-NEXT-BEGIN\r?\n(.*?)^AIF177-AUTOCOMMIT-NEXT-END',
        text, re.M | re.S)
    required = ['TRIGGER VETO CONTROL: PASS', 'Before callback consulted ',
                'SQLSEL: UPDATE commit failed --']
    if len(blocks) != 2 or any(s not in text for s in required) or text.count('TRGVETO-TEARDOWN-END') != 2:
        print('UNMEASURED: require two complete passes, successful control, actual refusal and cleanup')
        return 2
    control, veto = blocks
    if 'SQLSEL: UPDATE affected 1 row(s)' not in control or 'AIF177_SECOND_COMMITTED:.T.' not in control:
        print('UNMEASURED: second UPDATE did not commit in the positive control')
        return 2
    if 'SQLSEL: UPDATE staged 1 row(s) in the active transaction.' in veto:
        if 'AIF177_SECOND_COMMITTED:.F.' not in veto:
            print('UNMEASURED: staged-write and committed readback disagree')
            return 2
        print('FAIL: after a refused implicit commit, the next implicit UPDATE silently staged; disk readback stayed unchanged')
        return 1
    if 'SQLSEL: UPDATE commit failed --' not in veto and 'SQLSEL: UPDATE refused --' not in veto:
        print('UNMEASURED: no explicit retry/refusal verdict on second UPDATE under veto')
        return 2
    print('PASS: second implicit UPDATE was explicitly retried/refused rather than silently staged')
    return 0


if __name__ == '__main__':
    if len(sys.argv) != 2:
        raise SystemExit('Usage: check_autocommit_failure.py <TRIGGERVETO transcript>')
    raise SystemExit(grade(Path(sys.argv[1]).read_text(encoding='utf-8-sig')))
