<?php
// @dottalk.file v1
// subsystem: labtalk.lti
// layer: helper
// owns: test-harness read of an LTI activity's gradebook column in the sandbox (slice L3)
// project: project.labtalk.lms
// lane: AIF-194
// owner: member.derald
// status: candidate
//
// Runs INSIDE the moodle-docker webserver container (moodle_sandbox.sh lti-grades).
//   php lti_activity_grades.php <cmid>
// Reads the grade column from Moodle's own gradebook API (grade_get_grades),
// so the end-to-end test checks what the platform stored, not what the tool
// believes it sent. Only the sandbox's fake users exist here.
// Prints one line: LTIGRADES {"cmid":..,"max":..,"grades":{"<username>":<grade or null>}}.
define('CLI_SCRIPT', true);
require('/var/www/html/config.php');
require_once($CFG->libdir . '/gradelib.php');

if ($argc < 2) {
    fwrite(STDERR, "usage: php lti_activity_grades.php <cmid>\n");
    exit(2);
}
$cm = get_coursemodule_from_id('lti', (int)$argv[1], 0, false, MUST_EXIST);
$users = $DB->get_records_list('user', 'username', ['lti_student1', 'lti_student2'], '', 'id, username');
$ids = array_keys($users);
$gg = grade_get_grades($cm->course, 'mod', 'lti', $cm->instance, $ids);
$out = ['cmid' => (int)$cm->id, 'max' => null, 'grades' => []];
if (!empty($gg->items)) {
    $item = reset($gg->items);
    $out['max'] = (float)$item->grademax;
    foreach ($users as $u) {
        $g = $item->grades[$u->id] ?? null;
        $out['grades'][$u->username] = ($g && $g->grade !== null) ? (float)$g->grade : null;
    }
}
echo 'LTIGRADES ' . json_encode($out, JSON_UNESCAPED_SLASHES) . "\n";
