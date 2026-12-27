/**
 * Carry the Oregon Rain Forest teaching company from the ENGINE TREE to the site.
 *
 *   node scripts/sync-oregon-rain-forest.mjs --engine <path-to-engine-tree>
 *   node scripts/sync-oregon-rain-forest.mjs --engine <path> --check
 *
 * What it writes, and what it leaves alone: scripts/lib/sample-company.mjs.
 */
import { LESSONS, syncSampleCompany } from "./lib/sample-company.mjs";

const ORF = "dottalkpp/data/systems/oregon_rain_forest";

const BUNDLE = [
  "screens/index.html", "screens/screens.css", "screens/app.js",
  "screens/data.js", "screens/models.js", "screens/scene.js",
  "catalog/index.html", "catalog/catalog.css", "catalog/fonts/", "catalog/images/",
  "diagrams/index.html"
];

const PAGES = [
  { src: `${LESSONS}/build_boats_run_a_company_v0.md`, slug: "build-boats-run-a-company",
    title: "Build Boats, Run a Company",
    description: "A draft learning module: ten stops through one small fictional boat company, from its story to its books." },
  { src: `${LESSONS}/what_should_we_charge_v0.md`, slug: "what-should-we-charge",
    title: "What Should We Charge?",
    description: "A draft lesson on price, cost and margin: set the price of a boat trailer, then see what a year does with it." },
  { src: `${LESSONS}/who_holds_up_the_boats_v0.md`, slug: "who-holds-up-the-boats",
    title: "Who Holds Up the Boats?",
    description: "A draft lesson on cause and coincidence: some boats left late, and the obvious explanation was wrong." },
  { src: `${ORF}/BUILD_SHEETS.md`, slug: "build-sheets",
    title: "Oregon Rain Forest: Build Sheets",
    description: "Each boat's parts, stock and build steps, and the places in the shop that do the work." },
  { src: `${ORF}/PEOPLE.md`, slug: "people-and-pay",
    title: "Oregon Rain Forest: People and Pay",
    description: "Who works at the fictional boat company, and how an hour of work becomes pay." },
  { src: `${ORF}/BOOKS.md`, slug: "books",
    title: "Oregon Rain Forest: The Books for 2025",
    description: "Profit and loss, balance sheet, cash by month and trial balance for one invented business year." },
  { src: `${ORF}/SAP_NAMES.md`, slug: "names",
    title: "Oregon Rain Forest: Our Names and SAP's",
    description: "What each of the company's plainly named tables is called in SAP S/4HANA." }
];

syncSampleCompany({
  slug: "oregon-rain-forest",
  name: "Oregon Rain Forest",
  home: ORF,
  bundle: BUNDLE,
  pages: PAGES
});
