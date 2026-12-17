import homeCardsArtifact from "@/public/artifacts/home-cards-v1.json";

/**
 * The home page's "New in x64base" cards and their menu entries.
 *
 * DERIVED, NOT TYPED (owner, 2026-12-17, full-stack run 3). The engine tree picks
 * the cards (docs/manuals/anchors/home_cards_v1.csv) and derives each card's
 * title, text and link from its developer-manual chapter
 * (tools/fullstack_docs/home_cards.py); scripts/derive-home-cards-authority.mjs
 * copies the export to public/artifacts/home-cards-v1.json. To add or change a
 * card, change the engine tree and re-derive; never edit this file's data.
 *
 * A static JSON import, not fs: config/nav.ts renders in a client component.
 */

export type HomeCard = {
  anchor_id: string;
  order: number;
  menu_label: string;
  title: string;
  summary: string;
  chapter: string;
  href: string;
  kicker: string;
  state: string;
};

type Artifact = { schema: string; cards: HomeCard[]; engine?: { commit_short?: string } };

const doc = homeCardsArtifact as Artifact;
if (doc.schema !== "x64base.home-cards-site.v1" || !Array.isArray(doc.cards)) {
  throw new Error("public/artifacts/home-cards-v1.json is not an x64base.home-cards-site.v1 artifact");
}

export const homeCards: HomeCard[] = [...doc.cards].sort((a, b) => a.order - b.order);
export const homeCardsEngine: string = doc.engine?.commit_short ?? "";
