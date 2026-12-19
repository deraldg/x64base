# x64base CANVAS sandbox developer key (AIF-198 C4), run inside the canvas-lms
# web container with `rails runner` by canvas_sandbox.sh / canvas_current.sh
# `devkey`. On the sandbox WE are the admin, so we can issue the key a school
# would issue: redirect URI http://127.0.0.1 (any port), turned on for the
# default account. DEVKEY_KIND=confidential (default) or public (no secret,
# PKCE only; needs a canvas-lms with client_type, i.e. 2024 or later).
# Idempotent: one key per kind, found by name. Also gives the fake student
# cnv_student1 a fresh random password, so a browser (a person or a script)
# can sign in to consent. Prints CLIENT_ID=, SECRET= and STUDENT_PASS= lines;
# the shell writes them to 0600 files and never echoes them.
kind = (ENV["DEVKEY_KIND"] || "confidential").downcase
abort "DEVKEY: kind must be confidential or public" unless %w[confidential public].include?(kind)
has_client_type = DeveloperKey.column_names.include?("client_type")
abort "DEVKEY: this canvas-lms has no public developer keys (client_type); use confidential" if kind == "public" && !has_client_type

name = "x64base CANVAS (sandbox, #{kind})"
key = DeveloperKey.where(name: name).first
unless key
  attrs = { name: name, email: "admin@example.invalid", redirect_uri: "http://127.0.0.1",
            redirect_uris: ["http://127.0.0.1"], auto_expire_tokens: true }
  attrs[:client_type] = (kind == "public" ? "public" : "confidential") if has_client_type
  key = DeveloperKey.create!(attrs)
end
key.update!(redirect_uri: "http://127.0.0.1", redirect_uris: ["http://127.0.0.1"])
key.update!(auto_expire_tokens: true) if key.respond_to?(:auto_expire_tokens) && !key.auto_expire_tokens
key.update!(workflow_state: "active") if key.respond_to?(:workflow_state) && key.workflow_state != "active"
[key.account || Account.site_admin, Account.default].uniq.each do |acct|
  b = DeveloperKeyAccountBinding.where(account_id: acct.id, developer_key_id: key.id).first_or_initialize
  b.workflow_state = "on"
  b.save!
end

p = Pseudonym.active.where(unique_id: "cnv_student1").first
abort "DEVKEY: run seed first (no cnv_student1)" unless p
pw = SecureRandom.hex(12)
p.password = pw
p.password_confirmation = pw
p.save!

puts "SEED: developer key '#{name}' on (redirect http://127.0.0.1)"
puts "CLIENT_ID=#{key.global_id}"
puts "SECRET=#{key.api_key}" if kind == "confidential"
puts "STUDENT_PASS=#{pw}"
