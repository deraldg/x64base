// @dottalk.file v1
// subsystem: gui
// layer: gui
// owns: one trouble, told in the page: what, why, and a way to try again
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
'use client';
import { useShell } from './context.js';

/** `what` and `why` come in English. */
export function Trouble({ what, why }) {
  const { t } = useShell();
  return (
    <section className="trouble" role="alert">
      <h1>{t(what)}</h1>
      <p>{t(why)}</p>
      <button type="button" onClick={() => location.reload()}>{t('Try again')}</button>
    </section>
  );
}
