<?php
// @dottalk.file v1
// subsystem: labtalk.lti
// layer: helper
// owns: house-schema Moodle sandbox seed helper (categories, one-time passwords, readback check)
// project: project.labtalk.campus
// lane: AIF-200
// owner: member.derald
// status: candidate
//
// Runs INSIDE the moodle-docker webserver container (moodle_sandbox.sh house-seed).
// The CSVs come from labtalk/house_schema/scripts/house_bundle.py moodle; all people in them
// are fictional. Courses and users are loaded by Moodle's own tools (tool_uploadcourse,
// tool_uploaduser); this helper only does what those tools cannot:
//   --prep DIR    create the category tree from DIR/categories.csv (idempotent, by idnumber;
//                 tool_uploadcourse resolves categories but never creates them), and write
//                 DIR/users_pw.csv = users.csv plus a random password per row. The shell
//                 deletes that file right after the upload; passwords are never printed.
//   --check DIR   compare what Moodle holds with DIR/expect.json; changes nothing.
// LTI101 and its users (seed_lti_sandbox.php) are never touched (ruling H-g).
define('CLI_SCRIPT', true);
require('/var/www/html/config.php');
require_once($CFG->libdir . '/clilib.php');

$mode = $argv[1] ?? '';
$dir = rtrim($argv[2] ?? '', '/');
if (!in_array($mode, ['--prep', '--check'], true) || $dir === '' || !is_dir($dir)) {
    cli_error("usage: seed_house_sandbox.php --prep|--check DIR");
}

function out($s) { echo "house-seed: $s\n"; }

function read_csv($path) {
    $fh = fopen($path, 'r');
    if (!$fh) { cli_error("cannot read $path"); }
    $head = fgetcsv($fh, 0, ',', '"', '');
    $rows = [];
    while (($r = fgetcsv($fh, 0, ',', '"', '')) !== false) {
        if ($r === [null]) { continue; }
        $rows[] = array_combine($head, $r);
    }
    fclose($fh);
    return [$head, $rows];
}

if ($mode === '--prep') {
    [, $cats] = read_csv("$dir/categories.csv");
    $made = 0; $kept = 0;
    foreach ($cats as $c) {   // parents come first in the file
        if ($DB->record_exists('course_categories', ['idnumber' => $c['idnumber']])) { $kept++; continue; }
        $parent = 0;
        if ($c['parent_idnumber'] !== '') {
            $parent = $DB->get_field('course_categories', 'id', ['idnumber' => $c['parent_idnumber']], MUST_EXIST);
        }
        core_course_category::create((object)[
            'name' => $c['name'], 'idnumber' => $c['idnumber'], 'parent' => $parent,
            'description' => 'LabTalk house schema (AIF-200 S4). Fictional data.',
        ]);
        $made++;
    }
    out("categories: $made created, $kept already present");

    [$head, $users] = read_csv("$dir/users.csv");
    $fh = fopen("$dir/users_pw.csv", 'w');
    chmod("$dir/users_pw.csv", 0600);
    fputcsv($fh, array_merge($head, ['password']), ',', '"', '');
    foreach ($users as $u) {
        fputcsv($fh, array_merge(array_values($u), [bin2hex(random_bytes(12)) . 'Aa1#']), ',', '"', '');
    }
    fclose($fh);
    out("users_pw.csv written for " . count($users) . " users (random passwords, not printed)");
    exit(0);
}

// --check
$e = json_decode(file_get_contents("$dir/expect.json"), true);
$inst = $e['instance'];
$catroot = 'org.labtalk';
$like = $DB->sql_like('idnumber', ':p');
$cats = $DB->count_records_select('course_categories', "idnumber = :r OR idnumber = :i OR $like",
                                  ['r' => $catroot, 'i' => "$catroot.$inst",
                                   'p' => $DB->sql_like_escape("$catroot.$inst.") . '%']);
$courses = $DB->get_records_select('course', $DB->sql_like('idnumber', ':p'),
                                   ['p' => $DB->sql_like_escape($e['course_idnumber_prefix']) . '%'], '', 'id');
$users = $DB->count_records_select('user', $DB->sql_like('username', ':p') . ' AND deleted = 0',
                                   ['p' => $DB->sql_like_escape($e['username_prefix']) . '%']);
$n = ['student' => 0, 'editingteacher' => 0];
foreach ($courses as $c) {
    $ctx = context_course::instance($c->id);
    foreach (array_keys($n) as $role) {
        $rid = $DB->get_field('role', 'id', ['shortname' => $role]);
        $n[$role] += $DB->count_records('role_assignments', ['contextid' => $ctx->id, 'roleid' => $rid]);
    }
}
$rows = [
    ['categories', $cats, $e['categories']],
    ['courses', count($courses), $e['courses']],
    ['users', $users, $e['users']],
    ['student enrolments', $n['student'], $e['student_enrolments']],
    ['teacher enrolments', $n['editingteacher'], $e['teacher_enrolments']],
];
$bad = 0;
foreach ($rows as [$what, $got, $want]) {
    $ok = ((int)$got === (int)$want);
    $bad += $ok ? 0 : 1;
    out(sprintf("%-19s %5d of %5d %s", $what, $got, $want, $ok ? 'OK' : 'MISMATCH'));
}
$lti = $DB->get_record('course', ['shortname' => 'LTI101']);
out('LTI101 ' . ($lti ? "present (id {$lti->id}), untouched by house-seed" : 'not seeded (run: moodle_sandbox.sh seed)'));
out($bad ? "CHECK FAIL ($bad mismatch)" : "CHECK OK (instance $inst)");
exit($bad ? 1 : 0);
