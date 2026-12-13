<?php
// @dottalk.file v1
// subsystem: labtalk.lms
// layer: helper
// owns: read-only Moodle web service for the local sandbox (LabTalk LMS lane probe, MOODLE command ruling M-k)
// project: project.labtalk.lms
// lane: AIF-194
// owner: member.derald
// status: candidate
//
// Runs INSIDE the moodle-docker webserver container (moodle_sandbox.sh ws-token).
// Idempotent. It:
//   1. turns on web services and the REST protocol,
//   2. creates the external service x64base_readonly holding ONLY the read
//      functions the LabTalk probe may call (restricted to authorised users),
//   3. authorises lti_student1 and lets authenticated users use REST,
//   4. adds one fake assignment to LTI101 and grades lti_student1 on it, so a
//      read has something to show,
//   5. issues (or reuses) a permanent token for lti_student1 on that service.
// The token is printed ONLY with --emit-token, on one line "WSTOKEN=...",
// which moodle_sandbox.sh strips from the screen and writes to a 0600 file
// outside the repo. --check reports and changes nothing.
define('CLI_SCRIPT', true);
require('/var/www/html/config.php');
require_once($CFG->dirroot . '/course/lib.php');
require_once($CFG->dirroot . '/course/modlib.php');
require_once($CFG->dirroot . '/mod/assign/locallib.php');
require_once($CFG->libdir . '/externallib.php');

$args = $argv ?? [];
$check = in_array('--check', $args, true);
$emit = in_array('--emit-token', $args, true);

const SVC_SHORT = 'x64base_readonly';
const SVC_NAME = 'x64base read-only (LabTalk probe)';
const STUDENT = 'lti_student1';
const ASSIGN_NAME = 'Lab 1 -- Database literacy (sandbox)';
$functions = [
    'core_webservice_get_site_info',
    'core_enrol_get_users_courses',
    'core_course_get_contents',
    'mod_assign_get_assignments',
    'mod_assign_get_submission_status',   // AIF-197 MOODLE SUBMISSION
    'gradereport_user_get_grade_items',
    'core_calendar_get_action_events_by_timesort',
];

function out($s) { echo "ws: $s\n"; }

// Act as the site admin: create_module() and grading check capabilities.
\core\session\manager::set_user(get_admin());

$sys = context_system::instance();
$course = $DB->get_record('course', ['shortname' => 'LTI101']);
$student = $DB->get_record('user', ['username' => STUDENT, 'deleted' => 0]);
if (!$course || !$student) {
    out('STOP: course LTI101 or user ' . STUDENT . ' missing; run moodle_sandbox.sh seed first');
    exit(1);
}

// 1. web services + REST
$protocols = array_filter(explode(',', (string)get_config('core', 'webserviceprotocols')));
if ($check) {
    out('enablewebservices=' . (int)get_config('core', 'enablewebservices') . ' protocols=' . implode(',', $protocols));
} else {
    set_config('enablewebservices', 1);
    if (!in_array('rest', $protocols, true)) {
        $protocols[] = 'rest';
        set_config('webserviceprotocols', implode(',', $protocols));
    }
    out('web services on, REST protocol on');
}

// 2. the read-only service and exactly its functions
$svc = $DB->get_record('external_services', ['shortname' => SVC_SHORT]);
if (!$svc && !$check) {
    $svc = (object)[
        'name' => SVC_NAME, 'shortname' => SVC_SHORT, 'enabled' => 1,
        'restrictedusers' => 1, 'downloadfiles' => 0, 'uploadfiles' => 0,
        'requiredcapability' => '', 'timecreated' => time(), 'timemodified' => time(),
    ];
    $svc->id = $DB->insert_record('external_services', $svc);
    out('service ' . SVC_SHORT . " created (id {$svc->id})");
} else {
    out($svc ? 'service ' . SVC_SHORT . " present (id {$svc->id})" : 'service ' . SVC_SHORT . ' MISSING');
}
if ($svc) {
    $have = $DB->get_fieldset_select('external_services_functions', 'functionname', 'externalserviceid = ?', [$svc->id]);
    foreach ($functions as $fn) {
        if (!in_array($fn, $have, true) && !$check) {
            $DB->insert_record('external_services_functions', (object)['externalserviceid' => $svc->id, 'functionname' => $fn]);
        }
    }
    $extra = array_diff($have, $functions);
    if ($extra && !$check) {
        // Keep the service read-only: anything not on the list comes off.
        list($in, $params) = $DB->get_in_or_equal($extra);
        $DB->delete_records_select('external_services_functions', "externalserviceid = ? AND functionname $in", array_merge([$svc->id], $params));
        out('removed non-read functions: ' . implode(',', $extra));
    }
    out('functions: ' . count($functions) . ' read-only');
}

// 3. authorise the student and allow REST for authenticated users
if ($svc) {
    $auth = $DB->record_exists('external_services_users', ['externalserviceid' => $svc->id, 'userid' => $student->id]);
    if (!$auth && !$check) {
        $DB->insert_record('external_services_users', (object)[
            'externalserviceid' => $svc->id, 'userid' => $student->id,
            'iprestriction' => null, 'validuntil' => null, 'timecreated' => time(),
        ]);
        $auth = true;
    }
    out(STUDENT . ($auth ? ' authorised' : ' NOT authorised'));
}
$userrole = $DB->get_record('role', ['shortname' => 'user']);
if ($userrole && !$check) {
    assign_capability('webservice/rest:use', CAP_ALLOW, $userrole->id, $sys->id, true);
    accesslib_clear_all_caches(true);
    out('webservice/rest:use allowed for authenticated users');
}

// 4. one fake assignment, graded for the student
$assignrec = $DB->get_record('assign', ['course' => $course->id, 'name' => ASSIGN_NAME]);
if (!$assignrec && !$check) {
    $mi = (object)[
        'modulename' => 'assign', 'course' => $course->id, 'section' => 1, 'visible' => 1,
        'name' => ASSIGN_NAME,
        'introeditor' => ['text' => 'Fake sandbox assignment for the read-only probe.', 'format' => FORMAT_HTML, 'itemid' => 0], 'grade' => 100, 'duedate' => time() + 7 * DAYSECS,
        'allowsubmissionsfromdate' => 0, 'cutoffdate' => 0, 'gradingduedate' => 0,
        'submissiondrafts' => 0, 'requiresubmissionstatement' => 0,
        'sendnotifications' => 0, 'sendlatenotifications' => 0, 'sendstudentnotifications' => 0,
        'teamsubmission' => 0, 'requireallteammemberssubmit' => 0, 'teamsubmissiongroupingid' => 0,
        'blindmarking' => 0, 'markingworkflow' => 0, 'markingallocation' => 0,
        'attemptreopenmethod' => 'untilpass', 'maxattempts' => -1, 'preventsubmissionnotingroup' => 0,
        'assignsubmission_onlinetext_enabled' => 1, 'cmidnumber' => '', 'completion' => 0,
    ];
    $created = create_module($mi);
    $assignrec = $DB->get_record('assign', ['id' => $created->instance]);
    out("assignment created (id {$assignrec->id})");
} else {
    out($assignrec ? "assignment present (id {$assignrec->id})" : 'assignment MISSING');
}
if ($assignrec) {
    $cm = get_coursemodule_from_instance('assign', $assignrec->id, $course->id, false, MUST_EXIST);
    $assign = new assign(context_module::instance($cm->id), $cm, $course);
    $grade = $assign->get_user_grade($student->id, !$check);
    if ($grade && !$check && ($grade->grade === null || (float)$grade->grade < 0)) {
        $admin = get_admin();
        $grade->grade = 87.0;
        $grade->grader = $admin->id;
        $assign->update_grade($grade);
        out(STUDENT . ' graded 87 / 100');
    } else {
        out(STUDENT . ' grade: ' . ($grade && $grade->grade !== null ? $grade->grade : 'none'));
    }
}

// 5. token
if ($svc) {
    $tok = $DB->get_record('external_tokens', [
        'userid' => $student->id, 'externalserviceid' => $svc->id, 'tokentype' => EXTERNAL_TOKEN_PERMANENT,
    ], '*', IGNORE_MULTIPLE);
    if (!$tok && !$check) {
        $value = \core_external\util::generate_token(
            EXTERNAL_TOKEN_PERMANENT, $svc, $student->id, $sys, 0, '', 'x64base sandbox read-only'
        );
        $tok = $DB->get_record('external_tokens', ['token' => $value]);
        out('token issued for ' . STUDENT);
    } else {
        out($tok ? 'token present for ' . STUDENT : 'token MISSING');
    }
    if ($tok && $emit && !$check) {
        echo 'WSTOKEN=' . $tok->token . "\n";
    }
}
