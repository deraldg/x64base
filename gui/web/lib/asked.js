// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: the checks a POST from this page passes before anything is done with it
// project: project.x64base.gui
// lane: AIF-215
// owner: member.derald
// status: experimental
import { speech } from './app.js';
import { PUBLIC, visitorOf } from './public.js';

/** A refusal with this HTTP status. */
export const refused = (status, error, headers) => Response.json({ error }, { status, headers });

/**
 * The JSON of a POST that this page itself sent, as { asked, who }, or { no }, the answer to give.
 * A browser names the site a POST comes from, and proxy.js has already refused every other
 * host. `most` is how many bytes it may have; `wrong(asked)` says what is wrong with it, which
 * costs the visitor nothing; `pace` is how often one visitor may ask.
 */
export async function askedOf(request, { most, pace, wrong = () => '' }) {
  const t = await speech();
  if (request.headers.get('origin') !== (PUBLIC?.origin ?? `http://${request.headers.get('host')}`)) return { no: refused(403, t('Only the page itself can send this.')) };
  // A body that does not say its length is not from the page, and could be endless.
  if (!(Number(request.headers.get('content-length') ?? NaN) <= most)) return { no: refused(413, t('This is too long. The most is about {n} characters.', { n: most.toLocaleString(t.code) })) };
  let asked;
  try { asked = await request.json(); } catch { asked = null; }
  if (!asked || typeof asked !== 'object') return { no: refused(400, t('This is not a request this page sends.')) };
  const why = wrong(asked, t);
  if (why) return { no: refused(400, why) };
  const who = visitorOf(request.headers.get('x-forwarded-for')), wait = pace.take(who);
  if (wait) return { no: refused(429, t('That is a lot in one minute. Try again in {n} seconds.', { n: wait }), { 'Retry-After': `${wait}` }) };
  return { asked, who };
}
