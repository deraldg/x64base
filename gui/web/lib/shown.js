// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: how a value from the server reads on a page
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
//
// The same steps as the wx apps: native_text() in gui/uidef/uidef_data_server.cpp gives
// the text x64base itself holds, and shown_text() in uidef_grid.cpp dresses it.
import { applyForType } from './picture.js';
import { isMoment, momentText } from './zone.js';

/** The text x64base itself holds for a value from the server. */
export function nativeText(v) {
  if (v === null) return '';
  if (typeof v === 'boolean') return v ? 'T' : 'F';
  if (typeof v === 'number') return String(Number(v.toPrecision(15)));
  if (v instanceof Date) return v.toISOString().slice(0, 19).replace(/-/g, '').replace('T', ' ');
  if (v instanceof Uint8Array) return v.length ? '(binary)' : '';
  return String(v);   // text, DECIMAL text, BigInt
}

/** `type` is the x64 field type, `format` the picture stored with the field, or '', and `style` how the
 *  reader's region writes dates and numbers (region.js); without one a date is YYYY-MM-DD. `zone` is the
 *  time zone the reader sees a moment in (zone.js); without one it reads as it is stored, in UTC. */
export function shownText(v, type, format, jdbcDate = false, style = undefined, zone = '') {
  if (zone && v instanceof Date && isMoment(format)) return momentText(v, format, zone, style);
  const raw = nativeText(v), text = raw.trim();
  if (!text) return '';
  // DATE arrives as YYYY-MM-DD. A picture is written for the stored form, YYYYMMDD.
  if (jdbcDate) return applyForType(raw.replaceAll('-', ''), type, format || '@D', style);
  return format ? applyForType(raw, type, format, style) : applyForType(text, type, '', style);
}
