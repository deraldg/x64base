<?php
// @dottalk.file v1
// subsystem: labtalk.lti
// layer: helper
// owns: idempotent seed of the local Moodle LTI sandbox (course LTI101, one teacher, two students)
// project: project.labtalk.lms
// lane: AIF-194
// owner: member.derald
// status: candidate
//
// Runs INSIDE the moodle-docker webserver container (moodle_sandbox.sh seed).
// --check reports what exists and changes nothing.
// Test users get random passwords that are not printed or stored: the sandbox
// signs in as them through LTI launches (later slices) or the admin's
// "log in as", never with a password.
define('CLI_SCRIPT', true);
require('/var/www/html/config.php');
require_once($CFG->dirroot . '/user/lib.php');
require_once($CFG->dirroot . '/course/lib.php');
require_once($CFG->libdir . '/enrollib.php');

$check = in_array('--check', $argv ?? [], true);

$people = [
    ['lti_teacher',  'Tess',  'Teacher', 'editingteacher'],
    ['lti_student1', 'Sam',   'Student', 'student'],
    ['lti_student2', 'Sasha', 'Student', 'student'],
];

function out($s) { echo "seed: $s\n"; }

$course = $DB->get_record('course', ['shortname' => 'LTI101']);
if (!$course && !$check) {
    $c = new stdClass();
    $c->fullname = 'LTI 101 -- x64base tool sandbox';
    $c->shortname = 'LTI101';
    $c->category = $DB->get_field_select('course_categories', 'MIN(id)', '1=1');
    $c->summary = 'Local test course for the x64base LTI 1.3 tool lane (AIF-194).';
    $course = create_course($c);
    out("course LTI101 created (id {$course->id})");
} else {
    out($course ? "course LTI101 present (id {$course->id})" : "course LTI101 MISSING");
}

foreach ($people as [$username, $first, $last, $role]) {
    $u = $DB->get_record('user', ['username' => $username, 'deleted' => 0]);
    if (!$u && !$check) {
        $n = new stdClass();
        $n->username = $username;
        $n->firstname = $first;
        $n->lastname = $last;
        $n->email = $username . '@example.com';
        $n->password = bin2hex(random_bytes(12)) . 'Aa1#';
        $n->auth = 'manual';
        $n->confirmed = 1;
        $n->mnethostid = $CFG->mnet_localhost_id;
        // Moodle 5.3 deprecates user_create_user() (MDL-82650).
        if (class_exists('\\core\\user') && method_exists('\\core\\user', 'create_user')) {
            $id = \core\user::create_user($n, true, false);
        } else {
            $id = user_create_user($n, true, false);
        }
        $u = $DB->get_record('user', ['id' => $id]);
        out("user $username created (id $id)");
    } else {
        out($u ? "user $username present (id {$u->id})" : "user $username MISSING");
    }
    if ($u && $course) {
        $ctx = context_course::instance($course->id);
        $enrolled = is_enrolled($ctx, $u);
        if (!$enrolled && !$check) {
            $roleid = $DB->get_field('role', 'id', ['shortname' => $role]);
            enrol_try_internal_enrol($course->id, $u->id, $roleid);
            out("  enrolled $username as $role");
        } else {
            out("  $username " . ($enrolled ? "enrolled" : "NOT enrolled"));
        }
    }
}
$lti = $DB->get_record('modules', ['name' => 'lti']);
out('mod_lti (External tool) ' . ($lti && $lti->visible ? 'enabled' : 'DISABLED'));
