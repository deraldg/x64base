// @dottalk.file v1
// subsystem: gui
// layer: host
// owns: getting a practice copy, putting its first data back, and giving it up
// project: project.x64base.gui
// lane: AIF-215
// owner: member.derald
// status: experimental
import { cookies } from 'next/headers';
import { answer, speech, thisApp } from '../../lib/app.js';
import { askedOf, refused } from '../../lib/asked.js';
import { PRACTICE_COOKIE } from '../../lib/practice.js';
import { LIMITS, PUBLIC, Pace } from '../../lib/public.js';

const pace = new Pace(LIMITS.copiesPerMinute);

/** POST /practice { todo: 'begin' | 'refresh' | 'end' } */
export async function POST(request) {
  const { no, asked, who } = await askedOf(request, { most: 100, pace });
  if (no) return no;
  const { copies, slot } = await thisApp(), jar = await cookies(), t = await speech();
  if (!copies) return refused(404, t('This database has no practice copies.'));
  if (asked.todo === 'end') {
    if (slot) await copies.end(slot);
    jar.delete(PRACTICE_COOKIE);
    return Response.json({ done: true });
  }
  if (asked.todo === 'refresh') {
    if (!slot) return refused(409, t('Your practice copy has been put away. Press Try editing to get a new one.'));
    return Response.json(await answer(async () => { await copies.refresh(slot); return { done: true }; }));
  }
  if (asked.todo !== 'begin') return refused(400, t('This is not a request this page sends.'));
  if (slot) return Response.json({ done: true });
  const { word, full, error } = await answer(() => copies.begin(who, t));
  if (!word) return Response.json({ error: full ?? error });
  jar.set(PRACTICE_COOKIE, word, { httpOnly: true, sameSite: 'lax', secure: !!PUBLIC?.origin.startsWith('https:'), path: '/' });
  return Response.json({ done: true });
}
