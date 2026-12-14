<?php
// @dottalk.file v1
// subsystem: labtalk.lti
// layer: helper
// owns: test-harness step that saves a deep-linked LTI activity in the sandbox (slices L2-L3)
// project: project.labtalk.lms
// lane: AIF-194
// owner: member.derald
// status: candidate
//
// Runs INSIDE the moodle-docker webserver container (moodle_sandbox.sh lti-add-activity).
//   php add_deep_linked_activity.php <returndata_json_file>
// In a browser, Moodle's contentitem_return.php hands the configuration it
// built from the tool's signed LtiDeepLinkingResponse to JavaScript, which
// fills the add-activity form, and the teacher presses Save. This helper does
// that Save step with the same configuration (name, toolurl, typeid,
// instructorcustomparameters, and from L3 the grade column: acceptgrades,
// grade_modgrade_point, lineitem resource id and tag), so the end-to-end test
// needs no browser.
// It does not invent any field: everything comes from Moodle's returndata.
// Prints one line: LTIACT {"cmid":..,"launch_page":..}.
define('CLI_SCRIPT', true);
require('/var/www/html/config.php');
require_once($CFG->dirroot . '/mod/lti/locallib.php');
require_once($CFG->dirroot . '/course/modlib.php');

if ($argc < 2) {
    fwrite(STDERR, "usage: php add_deep_linked_activity.php <returndata_json_file> [course_shortname]\n");
    exit(2);
}
$rd = json_decode(file_get_contents($argv[1]));
// typeid is 0 when the content item carries a url (Moodle then finds the tool
// type by matching toolurl at launch time); from AIF-200 S5 the tool sends no
// url, so typeid is the tool type and toolurl is empty, exactly as a form save.
if (!$rd || !isset($rd->typeid) || ((int)$rd->typeid === 0 && empty($rd->toolurl))) {
    fwrite(STDERR, "returndata has no typeid/toolurl\n");
    exit(2);
}
\core\session\manager::set_user(get_admin());
// Course: LTI101 by default; AIF-200 S5 passes a house course shortname (MCC-...).
$course = $DB->get_record('course', ['shortname' => $argv[2] ?? 'LTI101'], '*', MUST_EXIST);

$mi = new stdClass();
$mi->modulename = 'lti';
$mi->module = $DB->get_field('modules', 'id', ['name' => 'lti'], MUST_EXIST);
$mi->course = $course->id;
$mi->section = 0;
$mi->visible = 1;
$mi->name = $rd->name;
$mi->intro = 'Deep-linked LabTalk item (AIF-194 slice L2).';
$mi->introformat = FORMAT_HTML;
$mi->typeid = (int)$rd->typeid;
$mi->toolurl = $rd->toolurl ?? '';
$mi->securetoolurl = '';
$mi->instructorcustomparameters = $rd->instructorcustomparameters ?? '';
$mi->launchcontainer = LTI_LAUNCH_CONTAINER_WINDOW;
$mi->instructorchoicesendname = 0;
$mi->instructorchoicesendemailaddr = 0;
$mi->instructorchoiceacceptgrades = (int)($rd->instructorchoiceacceptgrades ?? 0);
$mi->instructorchoiceallowroster = 0;
$mi->grade = (int)($rd->grade_modgrade_point ?? 0);
foreach (['lineitemresourceid', 'lineitemtag', 'lineitemsubreviewurl', 'lineitemsubreviewparams'] as $k) {
    if (!empty($rd->$k)) {
        $mi->$k = $rd->$k;
    }
}
$mi->cmidnumber = '';
$mi = add_moduleinfo($mi, $course);
echo 'LTIACT ' . json_encode([
    'cmid' => (int)$mi->coursemodule,
    'graded' => (int)$mi->instructorchoiceacceptgrades === LTI_SETTING_ALWAYS,
    'grade_max' => (int)$mi->grade,
    'launch_page' => $CFG->wwwroot . '/mod/lti/launch.php?id=' . $mi->coursemodule,
], JSON_UNESCAPED_SLASHES) . "\n";
