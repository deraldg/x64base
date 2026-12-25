// @dottalk.file v1
// subsystem: gui
// layer: gui
// owns: one trouble, told in the page: what, why, and a way to try again
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
'use client';

export function Trouble({ what, why }) {
  return (
    <section className="trouble" role="alert">
      <h1>{what}</h1>
      <p>{why}</p>
      <button type="button" onClick={() => location.reload()}>Try again</button>
    </section>
  );
}
