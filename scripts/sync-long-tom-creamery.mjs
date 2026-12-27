/**
 * Carry the Long Tom Creamery teaching company from the ENGINE TREE to the site.
 *
 *   node scripts/sync-long-tom-creamery.mjs --engine <path-to-engine-tree>
 *   node scripts/sync-long-tom-creamery.mjs --engine <path> --check
 *
 * What it writes, and what it leaves alone: scripts/lib/sample-company.mjs.
 */
import { LESSONS, syncSampleCompany } from "./lib/sample-company.mjs";

const LTC = "dottalkpp/data/systems/long_tom_creamery";

const BUNDLE = [
  "screens/index.html", "screens/screens.css", "screens/app.js", "screens/data.js",
  "catalog/index.html", "catalog/catalog.css", "catalog/fonts/", "catalog/images/",
  "diagrams/index.html"
];

const PAGES = [
  { src: `${LESSONS}/who_got_the_bad_batch_v0.md`, slug: "who-got-the-bad-batch",
    title: "Who Got the Bad Batch?",
    description: "A draft lesson on a recall: follow one cup of yogurt back to its milk and forward to every store." },
  { src: `${LESSONS}/what_does_whey_cost_v0.md`, slug: "what-does-whey-cost",
    title: "What Does Whey Cost?",
    description: "A draft lesson on splitting the cost of one vat between two things." },
  { src: `${LESSONS}/how_much_should_we_make_v0.md`, slug: "how-much-should-we-make",
    title: "How Much Should We Make?",
    description: "A draft lesson on making too much, making too little, and luck." },
  { src: `${LESSONS}/what_do_we_pay_the_farmers_v0.md`, slug: "what-do-we-pay-the-farmers",
    title: "What Do We Pay the Farmers?",
    description: "A draft lesson on who pays for a fair price for milk." },
  { src: `${LTC}/RECALL.md`, slug: "one-bad-tub",
    title: "Long Tom Creamery: One Bad Tub",
    description: "One recall at the fictional creamery: the milk in the tub, the sister batches, and everyone to call." },
  { src: `${LTC}/PEOPLE.md`, slug: "people-and-pay",
    title: "Long Tom Creamery: People and Pay",
    description: "Who works at the fictional creamery, and how an hour of work becomes pay." },
  { src: `${LTC}/BOOKS.md`, slug: "books",
    title: "Long Tom Creamery: The Books for 2025",
    description: "Profit and loss, what was wasted, balance sheet and cash by month for one invented business year." },
  { src: `${LTC}/GUESSES.md`, slug: "guesses",
    title: "Long Tom Creamery: What We Guessed",
    description: "Every guess behind the fictional creamery on one page, for someone who knows the work and can correct it." }
];

syncSampleCompany({
  slug: "long-tom-creamery",
  name: "Long Tom Creamery",
  home: LTC,
  bundle: BUNDLE,
  pages: PAGES
});
