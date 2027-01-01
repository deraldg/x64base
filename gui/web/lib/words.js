// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: the shared words of the web page in the reader's language: which language, and how a text is looked up
// project: project.x64base.gui
// lane: AIF-120, AIF-201
// owner: member.derald
// status: experimental
//
// The words are the rows of dottalkpp/data/messaging/app_messages.csv, which the desktop
// apps use too; tools/gui/generate_gui_messages.py writes generated_words.js from it. The
// English text is the key, so a text with no row shows in English. The rules are those of
// gui/uidef/uidef_words.hpp. All the words stay on the server; lib/app.js sends the page the ones
// of its own language. No Next.js and no React here.

/** The reader's choice: a cookie, because the server writes words too. */
export const LANGUAGE_COOKIE = 'x64base-web.language';
export const ENGLISH = 'en-US';

/** The language of `codes` ('de', 'pt-BR', ...) that a code such as 'de-AT' asks for, as the engine's SET LANGUAGE reads it, else ''. */
export function languageOf(code, codes) {
  const asked = (code ?? '').trim().toLowerCase().replaceAll('_', '-').split(/[.@-]/)[0];
  return codes.find((c) => c.toLowerCase().split('-')[0] === asked) ?? '';
}

/** What decides, the first that says something: the reader's pick, the app's own Language ('auto' = the
 *  first language the browser asks for that there are words in), English. */
export function chosenLanguage(codes, { app, browser = '', person = '' }) {
  const own = app.toLowerCase() === 'auto' ? browser.split(',').map((part) => languageOf(part.split(';')[0], codes)).find(Boolean) : languageOf(app, codes);
  const picked = languageOf(person, codes);
  return { own: own || ENGLISH, person: picked, now: picked || own || ENGLISH };
}

const own = (words, text) => (words && Object.hasOwn(words, text) ? words[text] : text);

/**
 * t(english, values): the text in the language of `words` ({ english: text }), with {name} replaced by
 * values.name; t.code is that language. t.parts(english, values) is the same as a list, so that a value can be a link.
 */
export function speaker(words, code = ENGLISH) {
  const split = (english, values = {}) => own(words, english).split(/(\{\w+\})/).filter(Boolean)
    .map((part) => (/^\{\w+\}$/.test(part) && Object.hasOwn(values, part.slice(1, -1)) ? values[part.slice(1, -1)] : part));
  const t = (english, values) => split(english, values).join('');
  t.parts = split;
  t.code = code;
  return t;
}
/** Marks a text that t() says later, for tools/gui/check_app_words.py. */
export const word = (english) => english;
/** English, for what runs without a reader. */
export const plain = speaker(null);
