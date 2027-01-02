import artifact from "@/public/artifacts/storyboard-chain-v1.json";

/**
 * The stops of the storyboard's chain through history.
 *
 * DERIVED, NOT TYPED. To add or change one, edit
 * labtalk/registries/storyboard_chain_v1.json in the engine tree, then run
 * scripts/sync-cases-storyboard.mjs and scripts/derive-storyboard-authority.mjs.
 */
export type StoryboardStop = {
  title: string;
  stage: string;
  scene: string;
  trap: string;
  href: string;
  shows: { caption: string; lines: string[] };
  try?: { label: string; href: string };
};

if (artifact.schema !== "x64base.storyboard-chain-site.v1") {
  throw new Error("public/artifacts/storyboard-chain-v1.json is not an x64base.storyboard-chain-site.v1 artifact");
}

export const storyboardChain = artifact as {
  question: string;
  answer: string;
  simulation: string;
  stops: StoryboardStop[];
};

/** A line of its own in the page's MDX; the docs route draws the chain there. */
export const STORYBOARD_MARKER = "<p>{{STORYBOARD}}</p>";
