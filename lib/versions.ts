import sitePackage from "@/package.json";
import engineRelease from "@/config/engine-release.json";

/**
 * The two versions the site header shows. Neither is typed into a page:
 *
 *   site   -> "version" in package.json. The owner decides when it moves; the
 *             footer's release number is separate and counts publishes.
 *   engine -> config/engine-release.json, the latest published engine release.
 *             Change it when a release is published. The freshness contracts
 *             then fail until the install pages name the same release.
 */

/**
 * The engine's own display rule (CMakeLists.txt, "THE MATURITY WORD"): before
 * release, the minor number is a letter, so 1.4.0-beta reads "beta 1.e". A
 * version with no maturity word reads as plain numbers.
 */
export function versionLabel(version: string): string {
  const match = /^(\d+)\.(\d+)\.(\d+)(?:-([a-z]+))?$/.exec(version);
  if (!match) throw new Error(`Unsupported version: ${version}`);
  const [, major, minor, patch, maturity] = match;
  if (!maturity) return `${major}.${minor}.${patch}`;
  if (Number(minor) > 25) throw new Error(`No letter for minor version: ${version}`);
  const letter = String.fromCharCode("a".charCodeAt(0) + Number(minor));
  return `${maturity} ${major}.${letter}${patch === "0" ? "" : `.${patch}`}`;
}

export const siteVersionLabel = versionLabel(sitePackage.version);
export const engineVersionLabel = versionLabel(engineRelease.version);
