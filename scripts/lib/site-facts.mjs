/**
 * Facts: a number or a date that several pages quote, written once.
 *
 * config/site-facts.json says where each fact's value is: always a file a tool
 * wrote, never a typed number. A page writes {{FACT:specs.registered}} and the
 * build puts the value in (lib/mdx.ts). The freshness check reads pages through
 * the same function, so a contract sees the sentence a visitor sees.
 *
 * Everything here stops the build when it cannot answer. A page that prints
 * "undefined specs", or keeps the marker, is worse than no page.
 *
 *   node scripts/lib/site-facts.mjs     print every fact and its value
 */
import fs from "node:fs";
import path from "node:path";
import { pathToFileURL } from "node:url";

const CONFIG = "config/site-facts.json";
const MARKER = /\{\{FACT:([a-z0-9_.]+)(?::([a-z]+))?\}\}/g;
const root = process.cwd();
const files = new Map();
const values = new Map();
let config;

function load(file, encoding = "utf8") {
  if (!files.has(file)) files.set(file, fs.readFileSync(path.join(root, file), encoding));
  return files.get(file);
}

function facts() {
  if (!config) {
    config = JSON.parse(load(CONFIG));
    if (config.schema !== "x64base.site-facts.v1") throw new Error(`${CONFIG} is not an x64base.site-facts.v1 file`);
  }
  return config.facts;
}

function measure(id, spec) {
  if (spec.path) {
    return spec.path.split(".").reduce((at, key) => at?.[key], JSON.parse(load(spec.from)));
  }
  if (spec.match) {
    const found = load(spec.from).match(new RegExp(spec.match))?.[1];
    return found !== undefined && /^\d+$/.test(found) ? Number(found) : found;
  }
  if (spec.kind === "pdfPages") {
    // The root of a PDF's page tree carries the total; every branch has less.
    const counts = [...load(spec.from, "latin1").matchAll(/<<[^<>]*\/Type\s*\/Pages\b[^<>]*>>/g)]
      .map((m) => Number(m[0].match(/\/Count (\d+)/)?.[1] ?? 0));
    return Math.max(0, ...counts) || undefined;
  }
  throw new Error(`${CONFIG}: fact ${id} says neither path, match nor kind`);
}

export function fact(id, format) {
  const spec = facts()[id];
  if (!spec) throw new Error(`no fact named ${id} in ${CONFIG}`);
  if (!values.has(id)) values.set(id, measure(id, spec));
  const value = values.get(id);
  if (value === undefined || value === null || value === "") throw new Error(`fact ${id}: no value found in ${spec.from}`);
  if (format === "comma") {
    if (typeof value !== "number") throw new Error(`fact ${id} is not a number, so :comma cannot format it`);
    return value.toLocaleString("en-US");
  }
  if (format) throw new Error(`fact ${id}: unknown format ${format}`);
  return String(value);
}

/** Put the values in. A marker that is misspelled stops the build. */
export function fillFacts(text, where = "text") {
  const filled = text.replace(MARKER, (_, id, format) => {
    try {
      return fact(id, format);
    } catch (error) {
      throw new Error(`${where}: ${error.message}`);
    }
  });
  const left = filled.match(/\{\{FACT:[^}]*\}\}/);
  if (left) throw new Error(`${where}: ${left[0]} is not a fact marker`);
  return filled;
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  for (const [id, spec] of Object.entries(facts())) {
    console.log(`${id.padEnd(22)} ${fact(id).padEnd(12)} ${spec.means}  <- ${spec.from}`);
  }
}
