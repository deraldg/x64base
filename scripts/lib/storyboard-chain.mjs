/** Read the engine tree's list of storyboard stops and find each stop's lesson and site page. */
import fs from "node:fs";
import path from "node:path";
import { LESSONS } from "./sample-company.mjs";

export const SOURCE = "labtalk/registries/storyboard_chain_v1.json";

export function readChain(engine) {
  const doc = JSON.parse(fs.readFileSync(path.join(engine, SOURCE), "utf8"));
  if (doc.schema !== "labtalk.storyboard_chain.v1" || !Array.isArray(doc.stops)) {
    throw new Error(`${SOURCE} is not a labtalk.storyboard_chain.v1 file`);
  }
  // The engine tree's own test holds each title against the lesson registry.
  const stops = doc.stops.map((s) => {
    const name = s.lesson.split(".").pop();
    const slug = name.replaceAll("_", "-");
    return { ...s, slug, src: `${LESSONS}/${name}_v0.md` };
  });
  return { ...doc, stops };
}
