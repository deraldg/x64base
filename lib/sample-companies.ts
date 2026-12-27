import artifact from "@/public/artifacts/sample-companies-v1.json";

/**
 * The company cards on /products/labtalk and their side menu entries.
 *
 * DERIVED, NOT TYPED. To add or change one, edit
 * labtalk/registries/sample_companies_v1.json in the engine tree and run
 * scripts/derive-sample-companies-authority.mjs.
 */
export type SampleCompany = {
  id: string;
  name: string;
  makes: string;
  hook: string;
  href: string;
  open: string;
  menu?: string;
  links: { label: string; href: string }[];
  picture: string;
};

if (artifact.schema !== "x64base.sample-companies-site.v1") {
  throw new Error("public/artifacts/sample-companies-v1.json is not an x64base.sample-companies-site.v1 artifact");
}

export const sampleCompanies = artifact.cards as SampleCompany[];

export const sampleCompanyMenu = sampleCompanies.flatMap((c) => (c.menu ? [{ label: c.menu, href: c.href }] : []));
