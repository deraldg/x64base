// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: cli::picture (TRANSFORM pictures) in JavaScript, so a page shows a number as every other x64base program does
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
//
// A port of include/cli/picture.hpp, which is the authority and says what each code
// means. test/picture_cases.txt holds that header's own answers and test/picture.test.js
// compares; change the header, regenerate the cases, then change this.

const CODES = '!ZBJIR$D';
/** How dates and numbers are written when nobody says: `style`, below, as cli::picture::Style. */
export const PLAIN_STYLE = { order: 'YMD', mark: '-', decimal: '.', thousands: ',' };
const isSlot = (c) => c === '9' || c === '#' || c === '*';
const upper = (s) => s.replace(/[a-z]/g, (c) => c.toUpperCase());

/** { codes, tmpl }, or null when the picture is outside the subset the engine takes. */
function parse(pic) {
  let codes = '', tmpl = pic;
  if (pic.startsWith('@')) {
    const space = pic.indexOf(' ');
    codes = upper(space < 0 ? pic.slice(1) : pic.slice(1, space));
    tmpl = space < 0 ? '' : pic.slice(space + 1);
    if (!codes || [...codes].some((c) => !CODES.includes(c))) return null;
  }
  if (codes.includes('D') && tmpl) return null;   // @D takes no template
  return /[$Yy]/.test(tmpl) ? null : { codes, tmpl };
}

function justify(s, { codes }) {
  const left = codes.includes('B'), right = codes.includes('J');
  if (!left && !right && !codes.includes('I')) return s;
  const core = s.replace(/^ +| +$/g, ''), pad = s.length - core.length;
  const before = left ? 0 : right ? pad : Math.floor(pad / 2);
  return ' '.repeat(before) + core + ' '.repeat(pad - before);
}

function currency(s) {
  const first = s.search(/[^ ]/);
  if (first < 0) return s;
  return first > 0 ? s.slice(0, first - 1) + '$' + s.slice(first) : '$' + s;
}

// |v| rounded half away from zero to `dec` places: [integer digits, fraction digits].
function splitRounded(v, dec) {
  const a = Math.abs(v) * 10 ** dec;
  const all = BigInt(Math.floor(a + 0.5 + a * 1e-12)).toString().padStart(dec + 1, '0');
  return [all.slice(0, all.length - dec).replace(/^0+/, ''), all.slice(all.length - dec)];
}

function numberWithTemplate(v, t) {
  const dot = t.indexOf('.'), end = dot < 0 ? t.length : dot;
  const slots = [...t.slice(0, end)].filter(isSlot).length;
  let [ip, fp] = splitRounded(v, [...t.slice(end)].filter(isSlot).length);
  const negative = v < 0 && /[1-9]/.test(ip + fp);
  if (!ip && slots) ip = '0';
  if (ip.length + (negative ? 1 : 0) > slots) return '*'.repeat(t.length);
  const fill = t.includes('*') ? '*' : ' ', out = [...t];
  let next = ip.length - 1, sign = negative, passed = 0;
  for (let k = end - 1; k >= 0; --k) {
    if (isSlot(t[k])) {
      if (next >= 0) out[k] = ip[next--];
      else if (sign) { out[k] = '-'; sign = false; }
      else out[k] = fill;
      ++passed;
    } else if (t[k] === ',') out[k] = ip.length > passed ? ',' : fill;
  }
  for (let k = end + 1, f = 0; k < t.length; ++k) if (isSlot(t[k])) out[k] = fp[f++];
  return out.join('');
}

function textWithTemplate(s, t, insert) {
  const data = [...s];
  let out = '', i = 0;
  for (const c of t) {
    if (/[Xx!9#AaNnLl]/.test(c)) {
      const d = data[i++] ?? ' ';
      out += c === '!' ? upper(d) : d;
    } else {
      out += c;
      if (!insert) ++i;
    }
  }
  return out;
}

// "20261231" or "2026-12-31", maybe with a time after it, to the style's date; undefined when it is no date.
function dateText(value, { order, mark }) {
  const [, y, , m, d] = /^ *(\d{4})(-?)(\d\d)\2(\d\d)(?![^ T])/.exec(value) ?? [];
  return y && [...order].map((part) => ({ Y: y, M: m, D: d }[part])).join(mark);
}

/**
 * `value` shown through `pic` for a field of x64 type `type`. A picture the engine
 * would refuse shows the value as it is; the engine never stores one. `style` says which
 * characters are shown for the marks of a number and how @D writes a date.
 */
export function applyForType(value, type, pic, style = PLAIN_STYLE) {
  const p = parse(pic);
  if (!p) return value;
  const day = p.codes.includes('D') && dateText(value, style);
  if (day) return justify(day, p);
  if ('NFIBY'.includes(type) && /^\s*[-+]?(\d+\.?\d*|\.\d+)\s*$/.test(value)) {
    const v = Number(value);
    let s = p.tmpl ? numberWithTemplate(v, p.tmpl) : value;
    if (p.codes.includes('Z') && v === 0) return ' '.repeat(s.length);
    if (p.codes.includes('$') && /[^*]/.test(s)) s = currency(s);
    return justify(s, p).replace(/[.,]/g, (c) => (c === '.' ? style.decimal : style.thousands));
  }
  let s = p.tmpl ? textWithTemplate(value, p.tmpl, p.codes.includes('R')) : value;
  if (p.codes.includes('!')) s = upper(s);
  return justify(s, p);
}
