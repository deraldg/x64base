/**
 * Carry the storyboard's lessons from the ENGINE TREE to the site, one page for
 * each stop of labtalk/registries/storyboard_chain_v1.json, in its order.
 *
 *   node scripts/sync-cases-storyboard.mjs --engine <path-to-engine-tree>
 *   node scripts/sync-cases-storyboard.mjs --engine <path> --check
 *
 * Run derive-storyboard-authority.mjs after it. The page above these lessons,
 * content/docs/labtalk/cases-storyboard.mdx, is written by hand.
 */
import path from "node:path";
import { resolveEngine } from "./lib/engine-facts.mjs";
import { syncSampleCompany } from "./lib/sample-company.mjs";
import { readChain } from "./lib/storyboard-chain.mjs";

const chain = readChain(resolveEngine(process.argv.slice(2), "sync-cases-storyboard"));
const HOME = "labtalk/labs";

syncSampleCompany({
  slug: "cases-storyboard",
  name: "Cases and Storyboard",
  home: HOME,
  bundle: chain.stops.flatMap((s) => (s.try ? [path.posix.relative(HOME, s.try.file)] : [])),
  pages: chain.stops.map((s, i) => ({
    src: s.src,
    slug: s.slug,
    title: s.title,
    description: s.scene,
    intro:
      `Stop ${i + 1} of ${chain.stops.length} in [One Pay Run, Through History]` +
      `(/docs/labtalk/cases-storyboard/#one-pay-run-through-history). A draft lesson with made-up soldiers and made-up money.`
  }))
});
