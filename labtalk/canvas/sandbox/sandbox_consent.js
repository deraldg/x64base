// @dottalk.file v1
// subsystem: labtalk.lms
// layer: test
// owns: scripted browser consent for CANVAS LOGIN against a LOCAL Canvas sandbox (AIF-198 C4)
// project: project.x64base.runtime
// lane: canvas_command
// owner: member.derald
// status: candidate
// entry: node labtalk/canvas/sandbox/sandbox_consent.js <auth-url> <password-file> [login] [deny]
//
// Plays the person's part of CANVAS LOGIN on the sandbox only: opens the
// sign-in address CANVAS LOGIN printed, signs in as the FAKE student
// (cnv_student1; the password comes from the 0600 file `devkey` wrote, never
// the command line), then presses Authorize (or Cancel with "deny") on
// Canvas's consent page, which redirects to CANVAS's 127.0.0.1 listener.
// Needs Node with Playwright (require('playwright')). Refuses any site that is
// not localhost / 127.0.0.1: it is a test helper, never for a real school.
const { chromium } = require('playwright');
const fs = require('fs');

(async () => {
  const [url, passFile, login = 'cnv_student1', mode = 'allow'] = process.argv.slice(2);
  if (!url || !passFile) { console.error('usage: sandbox_consent.js <auth-url> <password-file> [login] [deny]'); process.exit(2); }
  const host = new URL(url).hostname;
  if (host !== 'localhost' && host !== '127.0.0.1') { console.error('sandbox_consent: refused -- not a local sandbox: ' + host); process.exit(2); }
  const pass = fs.readFileSync(passFile, 'utf8').trim();
  const browser = await chromium.launch();
  const page = await browser.newPage();
  try {
    await page.goto(url);
    if (await page.locator('input[name="pseudonym_session[unique_id]"]').count()) {
      await page.fill('input[name="pseudonym_session[unique_id]"]', login);
      await page.fill('input[name="pseudonym_session[password]"]', pass);
      await Promise.all([page.waitForNavigation(), page.locator('form#login_form button[type=submit], form#login_form input[type=submit]').first().click()]);
    }
    console.log('sandbox_consent: consent page: ' + (await page.title()));
    const button = mode === 'deny'
      ? page.locator('a:has-text("Cancel"), button:has-text("Cancel"), input[value="Cancel"]').first()
      : page.locator('button:has-text("Authorize"), input[value="Authorize"]').first();
    await Promise.all([page.waitForURL(/127\.0\.0\.1:\d+\/callback/, { timeout: 30000 }), button.click()]);
    console.log('sandbox_consent: listener answered: ' + (await page.locator('p').first().innerText()));
  } catch (e) {
    console.error('sandbox_consent: ' + e.message.split('\n')[0] + ' (at ' + page.url().split('?')[0] + ')');
    process.exitCode = 1;
  } finally {
    await browser.close();
  }
})();
