# x64base CANVAS sandbox seed (AIF-198 C2b), run inside the canvas-lms web
# container with `rails runner` by canvas_sandbox.sh. FAKE people and courses
# only: CNV101 (two labs, two modules, a graded submission, an office-hours
# event) and CNV103 (twelve quizzes, for Link-header paging). Idempotent:
# re-running finds what exists. With SEED_PRINT_TOKEN=1 it also mints a 60-day
# access token for the fake student and prints TOKEN= and EXPIRES= lines; the
# shell script writes the token to 0600 files and never echoes it.
account = Account.default
def user_with_login(name, login)
  p = Pseudonym.active.where(unique_id: login).first
  return p.user if p
  u = User.create!(name: name, sortable_name: name.split.reverse.join(", "), short_name: name.split.first)
  u.register!
  pw = SecureRandom.hex(16)   # nobody signs in as these fake users; the API uses a token
  u.pseudonyms.create!(unique_id: login, password: pw, password_confirmation: pw, account: Account.default)
  u.communication_channels.create!(path: "#{login}@example.invalid", path_type: "email") { |cc| cc.workflow_state = "active" }
  u
end
teacher = user_with_login("Taylor Teacher (fake)", "cnv_teacher")
student = user_with_login("Casey Student (fake)", "cnv_student1")
user_with_login("Riley Student (fake)", "cnv_student2")

def course_for(account, code, name)
  c = Course.where(course_code: code, root_account_id: account.id).first
  c ||= account.courses.create!(name: name, course_code: code, start_at: Time.utc(2026, 9, 1, 7), conclude_at: Time.utc(2027, 6, 20, 8))
  c.offer! unless c.available?
  c
end
c1 = course_for(account, "CNV101", "CNV101 -- x64base Canvas sandbox (fake)")
c3 = course_for(account, "CNV103", "CNV103 -- many quizzes (fake)")
[c1, c3].each do |c|
  c.enroll_teacher(teacher, enrollment_state: "active") unless c.teachers.include?(teacher)
  c.enroll_student(student, enrollment_state: "active") unless c.students.include?(student)
end

a1 = c1.assignments.where(title: "Lab 1 -- Database literacy").first ||
     c1.assignments.create!(title: "Lab 1 -- Database literacy", points_possible: 100, due_at: Time.now.utc + 20.days,
                            submission_types: "online_text_entry", grading_type: "points", workflow_state: "published")
a2 = c1.assignments.where(title: "Lab 2 -- Joins & keys").first ||
     c1.assignments.create!(title: "Lab 2 -- Joins & keys", points_possible: 50, description: "<p>Use <b>JOIN</b>.</p>",
                            submission_types: "online_text_entry,online_url", grading_type: "points", workflow_state: "published")
(1..12).each do |i|
  t = "Quiz #{i} (fake)"
  c3.assignments.where(title: t).first || c3.assignments.create!(title: t, points_possible: 10, submission_types: "none", workflow_state: "published")
end

(c1.assignments.to_a + c3.assignments.to_a).each { |a| a.publish! unless a.published? }

if c1.context_modules.count == 0
  m1 = c1.context_modules.create!(name: "Week 1", position: 1)
  m1.add_item(type: "assignment", id: a1.id)
  m1.publish
  m2 = c1.context_modules.create!(name: "Week 2", position: 2)
  m2.add_item(type: "assignment", id: a2.id)
  m2.publish
end

sub = a1.submit_homework(student, submission_type: "online_text_entry", body: "My lab answer (fake).") if a1.submissions.where(user_id: student.id).first&.submitted_at.nil?
a1.grade_student(student, grade: "87.5", grader: teacher) if a1.submissions.where(user_id: student.id).first&.score.nil?

unless c1.calendar_events.where(title: "Office hours (fake)").exists?
  c1.calendar_events.create!(title: "Office hours (fake)", start_at: Time.now.utc + 2.days, end_at: Time.now.utc + 2.days + 1.hour)
end

puts "SEED: courses #{c1.id} (CNV101), #{c3.id} (CNV103); student #{student.id}; assignments #{a1.id}, #{a2.id}"
if ENV["SEED_PRINT_TOKEN"] == "1"
  tok = student.access_tokens.create!(purpose: "x64base CANVAS sandbox (fake)", expires_at: Time.now.utc + 60.days)
  puts "TOKEN=#{tok.full_token}"
  puts "EXPIRES=#{tok.expires_at.utc.strftime('%Y-%m-%d')}"
end
