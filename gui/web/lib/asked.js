// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: the checks a POST from this page passes before anything is done with it
// project: project.x64base.gui
// lane: AIF-215
// owner: member.derald
// status: experimental
import { PUBLIC, visitorOf } from './public.js';

/** A refusal with this HTTP status. */
export const refused = (status, error, headers) => Response.json({ error }, { status, headers });

/**
 * The JSON of a POST that this page itself sent, as { asked, who }, or { no }, the answer to give.
 * A browser names the site a POST comes from, and proxy.js has already refused every other
 * host. `most` is how many bytes it may have; `wrong(asked)` says what is wrong with it, which
 * costs the visitor nothing; `pace` is how often one visitor may ask.
 */
export async function askedOf(request, { what, most, pace, wrong = () => '' }) {
  if (request.headers.get('origin') !== (PUBLIC?.origin ?? `http://${request.headers.get('host')}`)) return { no: refused(403, `Only the page itself can send ${what}.`) };
  // A body that does not say its length is not from the page, and could be endless.
  if (!(Number(request.headers.get('content-length') ?? NaN) <= most)) return { no: refused(413, `This is too long. The most is about ${most.toLocaleString('en-US')} characters.`) };
  let asked;
  try { asked = await request.json(); } catch { asked = null; }
  if (!asked || typeof asked !== 'object') return { no: refused(400, `This is not ${what}.`) };
  const why = wrong(asked);
  if (why) return { no: refused(400, why) };
  const who = visitorOf(request.headers.get('x-forwarded-for')), wait = pace.take(who);
  if (wait) return { no: refused(429, `That is a lot in one minute. Try again in ${wait} seconds.`, { 'Retry-After': `${wait}` }) };
  return { asked, who };
}
