# @dottalk.file v1
# subsystem: gui
# layer: test
# owns: proof that FoxPro's sample forms import and generate: boxes bound to fields, nothing outside a window (step 4)
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
"""gui/uidef/import_form_test.py -- the forms in tools/vfp/fixtures, from .SCX
to a UIDEF document to C++. No compiler: it reads what was written.

    python gui/uidef/import_form_test.py
"""
import os
import re
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import import_scx      # noqa: E402
import uidef           # noqa: E402
import uidef_wx        # noqa: E402

FORMS = os.path.join(HERE, '..', '..', 'tools', 'vfp', 'fixtures')
failed = 0


def check(ok, what):
    global failed
    print('%s %s' % ('PASS' if ok else 'FAIL', what))
    failed += not ok


def through(name, folder):
    """(C++, notes) of one form; edited in place, as foxpro_app is built."""
    stem = os.path.join(folder, name.split('.')[0].upper())
    import_scx.convert(os.path.join(FORMS, name), stem)
    src, notes, _ = uidef_wx.generate(stem + '.DBF', stream=True, edit=True)
    return src, notes


with tempfile.TemporaryDirectory() as folder:
    src, notes = through('STUDENTS.SCX', folder)
    boxes = re.findall(r'record::box\(record_form, \w+, "(\w+)"', src)
    check(boxes == ['SID', 'LNAME', 'FNAME', 'DOB', 'GENDER', 'MAJOR', 'ENROLL_D', 'GPA', 'EMAIL'],
          'STUDENTS: nine boxes, each with its field: %s' % ' '.join(boxes))
    check(src.count('record::buttons_in(') == 1 and 'record::buttons(' not in src,
          "STUDENTS: our buttons go where the wizard's were")
    check(src.index('record::start(') < src.index('->Show()'), 'STUDENTS: the first record is read before the window shows')
    check(not any('REFUSED data' in n for n in notes), 'STUDENTS: every binding is used')

    src, notes = through('ACCOUNTS.SCX', folder)
    check(len(re.findall(r'record::box\(', src)) == 10 and 'wxCheckBox' in src, 'ACCOUNTS: ten boxes, one of them a check box')
    check(src.count('wxTE_MULTILINE') == 2, 'ACCOUNTS: the two memos have several lines')

    # form1 carries what v1 does not: its grids' columns have controls of their
    # own, which used to come out as windows with no parent.
    src, notes = through('form1.scx', folder)
    check('(nullptr, wxID_ANY' in src and src.count('nullptr, wxID_ANY') == 1, 'form1: one window, and every control is in it')
    check(len(import_scx.LAST_NO_PLACE) == 3 and all('.column' in p for p in import_scx.LAST_NO_PLACE),
          'form1: what stood in a grid column is left out, and named')
    refused = dict(import_scx.LAST_GRID_REFUSED)
    check(any('88 characters' in w for w in refused.values()), 'form1: a column list that does not fit is refused, not cut')

    # A value too long for its column was cut without a word.
    try:
        uidef.write(os.path.join(folder, 'LONG.DBF'), os.path.join(folder, 'LONG.FPT'),
                    [dict(RECKIND='OBJ', OBJID='A', BINDING='x' * 65)])
        check(False, 'a value that does not fit its field is refused')
    except ValueError as e:
        check('BINDING' in str(e), 'a value that does not fit its field is refused: %s' % e)

print('%s import_form_test (%d failure(s))' % ('FAIL' if failed else 'PASS', failed))
sys.exit(1 if failed else 0)
