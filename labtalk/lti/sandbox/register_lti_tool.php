<?php
// @dottalk.file v1
// subsystem: labtalk.lti
// layer: helper
// owns: registering the x64base LTI 1.3 tool in the local Moodle sandbox (slices L1-L4)
// project: project.labtalk.lms
// lane: AIF-194
// owner: member.derald
// status: candidate
//
// Runs INSIDE the moodle-docker webserver container (moodle_sandbox.sh lti-register).
//   php register_lti_tool.php <tool_base_url> <public_key_pem_file>
// Idempotent: an existing tool type named "x64base LabTalk (LTI 1.3)" is
// updated in place (same client id and deployment id), and the LTI101 activity
// "LabTalk hello (LTI L1)" is created once.
//
// Key type is RSA_KEY (the tool's public key pasted into Moodle), not a keyset
// URL: Moodle then never has to reach the tool, which matters because the
// tool's localhost is not the container's localhost. Privacy defaults per
// ruling L-g: Moodle sends no name and no email.
// Prints one line: LTIREG {json} for the tool side to store.
define('CLI_SCRIPT', true);
require('/var/www/html/config.php');
require_once($CFG->dirroot . '/mod/lti/locallib.php');
require_once($CFG->dirroot . '/course/modlib.php');

if ($argc < 3) {
    fwrite(STDERR, "usage: php register_lti_tool.php <tool_base_url> <public_key_pem_file>\n");
    exit(2);
}
$base = rtrim($argv[1], '/');
$pem = trim(file_get_contents($argv[2]));
if (strpos($pem, 'BEGIN PUBLIC KEY') === false) {
    fwrite(STDERR, "not a PEM public key: {$argv[2]}\n");
    exit(2);
}
\core\session\manager::set_user(get_admin());

$typename = 'x64base LabTalk (LTI 1.3)';
$config = new stdClass();
$config->lti_typename = $typename;
$config->lti_toolurl = $base . '/lti/launch';
$config->lti_description = 'x64base LabTalk LTI 1.3 tool, local sandbox (AIF-194)';
$config->lti_ltiversion = LTI_VERSION_1P3;
$config->lti_keytype = LTI_RSA_KEY;
$config->lti_publickey = $pem;
$config->lti_initiatelogin = $base . '/lti/login';
$config->lti_redirectionuris = $base . '/lti/launch';
$config->lti_coursevisible = LTI_COURSEVISIBLE_ACTIVITYCHOOSER;
$config->lti_launchcontainer = LTI_LAUNCH_CONTAINER_WINDOW;
$config->lti_sendname = LTI_SETTING_NEVER;
$config->lti_sendemailaddr = LTI_SETTING_NEVER;
// Slice L3: grades. DELEGATE lets each activity decide; a deep-linked item
// whose content item carries a lineItem gets a grade column (Moodle sets the
// activity's "accept grades" from it). The hello activity stays ungraded.
// Grade sync READ (1) grants only lineitem.readonly, result.readonly and
// score: enough to post scores, no column management (least privilege).
$config->lti_acceptgrades = LTI_SETTING_DELEGATE;
$config->ltiservice_gradesynchronization = 1;
// Slice L4: Names and Role Provisioning (course roster) for the instructor's
// "Class progress" page (owner approval 2026-12-13, ruling L-g). Names and
// email stay off (lti_sendname / lti_sendemailaddr NEVER above), so Moodle
// sends opaque user ids and roles only; the tool drops anything else anyway.
$config->ltiservice_memberships = 1;
// Slice L2: Deep Linking ("Select content" in the add-activity form). The
// request goes to the same launch endpoint; the tool routes by message type.
$config->lti_contentitem = 1;
$config->lti_toolurl_ContentItemSelectionRequest = $base . '/lti/launch';

$existing = $DB->get_record('lti_types', ['name' => $typename]);
if ($existing) {
    $type = new stdClass();
    $type->id = $existing->id;
    $type->state = LTI_TOOL_STATE_CONFIGURED;
    $config->lti_clientid = $existing->clientid;
    lti_update_type($type, $config);
    $typeid = $existing->id;
    $how = 'updated';
} else {
    $type = new stdClass();
    $type->state = LTI_TOOL_STATE_CONFIGURED;
    $typeid = lti_add_type($type, $config);
    $how = 'created';
}
$type = $DB->get_record('lti_types', ['id' => $typeid], '*', MUST_EXIST);

$course = $DB->get_record('course', ['shortname' => 'LTI101'], '*', MUST_EXIST);
$actname = 'LabTalk hello (LTI L1)';
$lti = $DB->get_record('lti', ['course' => $course->id, 'name' => $actname]);
if ($lti) {
    $cm = get_coursemodule_from_instance('lti', $lti->id, $course->id, false, MUST_EXIST);
    $acthow = 'present';
} else {
    $mi = new stdClass();
    $mi->modulename = 'lti';
    $mi->module = $DB->get_field('modules', 'id', ['name' => 'lti'], MUST_EXIST);
    $mi->course = $course->id;
    $mi->section = 0;
    $mi->visible = 1;
    $mi->name = $actname;
    $mi->intro = 'Launches the x64base LabTalk LTI 1.3 tool (slice L1 hello page).';
    $mi->introformat = FORMAT_HTML;
    $mi->typeid = $typeid;
    $mi->toolurl = '';
    $mi->securetoolurl = '';
    $mi->launchcontainer = LTI_LAUNCH_CONTAINER_WINDOW;
    $mi->instructorchoicesendname = 0;
    $mi->instructorchoicesendemailaddr = 0;
    $mi->instructorchoiceacceptgrades = 0;
    $mi->instructorchoiceallowroster = 0;
    $mi->grade = 0;
    $mi->cmidnumber = '';
    $mi = add_moduleinfo($mi, $course);
    $cm = get_coursemodule_from_id('lti', $mi->coursemodule, $course->id, false, MUST_EXIST);
    $acthow = 'created';
}

$www = $CFG->wwwroot;
echo "register: tool type {$how} (id {$typeid}), activity {$acthow} (cmid {$cm->id})\n";
echo 'LTIREG ' . json_encode([
    'issuer' => $www,
    'client_id' => $type->clientid,
    'deployment_id' => (string)$typeid,
    'auth_login_url' => $www . '/mod/lti/auth.php',
    'auth_token_url' => $www . '/mod/lti/token.php',
    'key_set_url' => $www . '/mod/lti/certs.php',
    'course_id' => (int)$course->id,
    'cmid' => (int)$cm->id,
    'launch_page' => $www . '/mod/lti/launch.php?id=' . $cm->id,
], JSON_UNESCAPED_SLASHES) . "\n";
// Test-harness helper: ids of the fake sandbox users (for admin "log in as").
$ids = [];
foreach (['lti_teacher', 'lti_owner', 'lti_student1', 'lti_student2'] as $u) {
    $ids[$u] = (int)$DB->get_field('user', 'id', ['username' => $u, 'deleted' => 0]);
}
echo 'LTIUSERS ' . json_encode($ids) . "\n";
