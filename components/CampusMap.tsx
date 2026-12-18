import Link from "@/components/StaticLink";
import type { ReactNode } from "react";

/*
 * Laboratory Campus map, "Learning Around Live Systems" -- the same drawing as
 * public/images/labtalk/laboratory-campus-live-systems.svg, inlined so each
 * building is a link to a real page.
 *
 * Building names and their grouping come from the ccode tree:
 * labtalk/registries/campus_buildings.yaml (added 2026-12-17). The website
 * never outranks that file; a rename or a new building starts there.
 */

type Building = {
  id: string; // campus_buildings.yaml id
  name: string;
  href: string;
  blurb: string;
  children: ReactNode;
};

function BuildingLink({ id, name, href, blurb, children }: Building) {
  return (
    <Link href={href} className="campus-bldg" aria-label={`${name}: ${blurb}`} data-building={id}>
      <title>{`${name} -- ${blurb}`}</title>
      <g className="campus-lift">{children}</g>
    </Link>
  );
}

export function CampusMap() {
  return (
    <figure className="not-prose my-6">
      <svg
        xmlns="http://www.w3.org/2000/svg"
        viewBox="0 0 1280 760"
        role="img"
        aria-labelledby="campus-title campus-desc"
        className="h-auto w-full rounded-xl"
      >
        <title id="campus-title">Learning Around Live Systems</title>
        <desc id="campus-desc">
          An isometric laboratory campus with a central x64base Systems Hall connected by paths to the Runtime,
          History, SelfDoc, Case, Dataset and Interface laboratories. Each building links to its page.
        </desc>
        <defs>
          <linearGradient id="campus-sky" x1="0" y1="0" x2="0" y2="1">
            <stop offset="0" stopColor="#f4fafc" />
            <stop offset="1" stopColor="#e7f1f3" />
          </linearGradient>
          <linearGradient id="campus-ground" x1="0" y1="0" x2="1" y2="1">
            <stop offset="0" stopColor="#dcece4" />
            <stop offset="0.55" stopColor="#e9eee1" />
            <stop offset="1" stopColor="#dde6ef" />
          </linearGradient>
          <linearGradient id="campus-tower-front" x1="0" y1="0" x2="1" y2="1">
            <stop offset="0" stopColor="#5ac8c4" />
            <stop offset="1" stopColor="#3d6fb4" />
          </linearGradient>
          <filter id="campus-shadow" x="-30%" y="-30%" width="160%" height="180%">
            <feDropShadow dx="0" dy="10" stdDeviation="9" floodColor="#17384a" floodOpacity="0.18" />
          </filter>
          <style>{`
            .campus-sans { font-family: Inter, "Segoe UI", Arial, sans-serif; }
            .campus-label { font: 700 14px Inter, "Segoe UI", Arial, sans-serif; fill: #183142; text-anchor: middle; }
            .campus-sub { font: 500 11px Inter, "Segoe UI", Arial, sans-serif; fill: #607681; text-anchor: middle; }
            .campus-path { fill: none; stroke: #aec2c5; stroke-width: 16; stroke-linecap: round; opacity: .72; }
            .campus-path-line { fill: none; stroke: #f7fbf9; stroke-width: 2; stroke-linecap: round; stroke-dasharray: 2 10; opacity: .95; }
            .campus-window { fill: #dff7f6; stroke: #7fb0ba; stroke-width: 1; }
            .campus-bldg { cursor: pointer; outline: none; }
            .campus-lift { transition: transform .18s ease-out, filter .18s ease-out; }
            .campus-bldg:hover .campus-lift, .campus-bldg:focus-visible .campus-lift { transform: translateY(-8px); filter: brightness(1.04); }
            .campus-bldg:hover .campus-label, .campus-bldg:focus-visible .campus-label { fill: #0f6b78; text-decoration: underline; }
            .campus-bldg:focus-visible .campus-ring { stroke: #0f6b78; stroke-width: 3; }
            @media (prefers-reduced-motion: reduce) { .campus-lift { transition: none; } .campus-bldg:hover .campus-lift { transform: none; } }
          `}</style>
        </defs>

        <rect width="1280" height="760" fill="url(#campus-sky)" />
        <path d="M0 536 C185 462 345 521 508 475 C680 427 798 538 966 494 C1095 461 1178 461 1280 430 L1280 760 L0 760Z" fill="url(#campus-ground)" />
        <path d="M48 176 C332 83 654 109 910 87 C1050 76 1148 72 1228 61" fill="none" stroke="#cddde2" strokeWidth="2" />

        <g className="campus-sans">
          <text x="72" y="86" fontSize="14" fontWeight="800" letterSpacing="2.2" fill="#266a78">LABORATORY CAMPUS</text>
          <text x="72" y="139" fontSize="44" fontWeight="750" fill="#17283a">Learning Around Live Systems</text>
          <text x="74" y="177" fontSize="17" fill="#566c79">Explore working systems, their evidence, their history, and the lessons built from them.</text>
          <text x="74" y="205" fontSize="14" fill="#266a78">Click a building to visit it.</text>
        </g>

        <g aria-hidden="true">
          {[
            "M640 520 C540 520 438 487 350 433",
            "M640 500 C583 425 544 384 500 338",
            "M676 497 C753 416 817 373 892 337",
            "M688 535 C830 535 962 505 1088 449",
            "M620 556 C560 593 500 629 444 655",
            "M694 555 C756 592 816 624 868 650"
          ].map((d) => (
            <g key={d}>
              <path className="campus-path" d={d} />
              <path className="campus-path-line" d={d} />
            </g>
          ))}
        </g>

        <BuildingLink id="building.runtime_systems_lab" name="Runtime Lab" href="/docs/labtalk/runtime-evidence" blurb="runtime evidence gallery">
          <g transform="translate(244 352)" filter="url(#campus-shadow)">
            <path className="campus-ring" d="M0 30 L108 0 L198 41 L91 72Z" fill="#d7efea" stroke="#a7cbd0" />
            <path d="M0 30 L91 72 L91 151 L0 109Z" fill="#d0e5e5" stroke="#a7cbd0" />
            <path d="M91 72 L198 41 L198 120 L91 151Z" fill="#ffffff" stroke="#a7cbd0" />
            <rect x="111" y="91" width="55" height="23" rx="4" fill="#62bdb3" />
            <path d="M120 99h16m-16 7h25" stroke="#fff" strokeWidth="3" strokeLinecap="round" />
            <rect className="campus-window" x="18" y="68" width="20" height="30" />
            <rect className="campus-window" x="48" y="82" width="20" height="30" />
          </g>
          <text className="campus-label" x="343" y="527">Runtime Lab</text>
          <text className="campus-sub" x="343" y="546">commands · state · proof</text>
        </BuildingLink>

        <BuildingLink id="building.history_lab" name="History Lab" href="/docs/labtalk/database-evolution" blurb="database evolution path">
          <g transform="translate(402 258)" filter="url(#campus-shadow)">
            <path className="campus-ring" d="M0 30 L108 0 L198 41 L91 72Z" fill="#fae7bd" stroke="#d6bf91" />
            <path d="M0 30 L91 72 L91 151 L0 109Z" fill="#ead9b6" stroke="#d6bf91" />
            <path d="M91 72 L198 41 L198 120 L91 151Z" fill="#fffdf8" stroke="#d6bf91" />
            <circle cx="143" cy="100" r="23" fill="#f39a67" />
            <path d="M143 87v14l10 7M125 100h4m28 0h4" fill="none" stroke="#fff" strokeWidth="3" strokeLinecap="round" />
            <rect x="17" y="66" width="52" height="10" rx="2" fill="#b87b54" opacity=".75" />
            <rect x="22" y="84" width="42" height="10" rx="2" fill="#b87b54" opacity=".55" />
          </g>
          <text className="campus-label" x="501" y="433">History Lab</text>
          <text className="campus-sub" x="501" y="452">lineage · cases · context</text>
        </BuildingLink>

        <BuildingLink id="building.selfdoc_lab" name="SelfDoc Lab" href="/docs/labtalk/selfdoc-lane" blurb="SelfDoc lane: comments, contracts, HELP">
          <g transform="translate(794 256)" filter="url(#campus-shadow)">
            <path className="campus-ring" d="M0 30 L108 0 L198 41 L91 72Z" fill="#e8e3fb" stroke="#c2badf" />
            <path d="M0 30 L91 72 L91 151 L0 109Z" fill="#ddd9ef" stroke="#c2badf" />
            <path d="M91 72 L198 41 L198 120 L91 151Z" fill="#fff" stroke="#c2badf" />
            <rect x="115" y="82" width="56" height="43" rx="6" fill="#817fe2" />
            <path d="M125 94h36M125 103h29M125 112h33" stroke="#fff" strokeWidth="3" strokeLinecap="round" />
            <path d="M17 67l25 11 25-4v35l-25 4-25-11Z" fill="#f7f5ff" stroke="#8f89bd" />
          </g>
          <text className="campus-label" x="893" y="431">SelfDoc Lab</text>
          <text className="campus-sub" x="893" y="450">contracts · HELP · validation</text>
        </BuildingLink>

        <BuildingLink id="building.case_library" name="Case Library" href="/docs/labtalk/cases-storyboard" blurb="cases and storyboard">
          <g transform="translate(990 367)" filter="url(#campus-shadow)">
            <path className="campus-ring" d="M0 30 L108 0 L198 41 L91 72Z" fill="#f7dde6" stroke="#d9afbd" />
            <path d="M0 30 L91 72 L91 151 L0 109Z" fill="#ead1da" stroke="#d9afbd" />
            <path d="M91 72 L198 41 L198 120 L91 151Z" fill="#fff" stroke="#d9afbd" />
            <path d="M116 88h46v34h-46zM122 81h19l5 7h16" fill="#df7898" stroke="#c86786" strokeWidth="2" strokeLinejoin="round" />
            <rect x="19" y="68" width="48" height="8" rx="2" fill="#ba748a" opacity=".7" />
            <rect x="24" y="84" width="43" height="8" rx="2" fill="#ba748a" opacity=".5" />
          </g>
          <text className="campus-label" x="1089" y="542">Case Library</text>
          <text className="campus-sub" x="1089" y="561">stories · decisions · review</text>
        </BuildingLink>

        <BuildingLink id="building.dataset_library" name="Dataset Library" href="/products/labtalk#two-college-workspaces-distinct-but-linked" blurb="the house college dataset">
          <g transform="translate(346 574)" filter="url(#campus-shadow)">
            <path className="campus-ring" d="M0 30 L108 0 L198 41 L91 72Z" fill="#e8f0cf" stroke="#b9c99b" />
            <path d="M0 30 L91 72 L91 151 L0 109Z" fill="#dce7c5" stroke="#b9c99b" />
            <path d="M91 72 L198 41 L198 120 L91 151Z" fill="#fff" stroke="#b9c99b" />
            <ellipse cx="143" cy="89" rx="26" ry="8" fill="#a9c86b" />
            <path d="M117 89v27c0 5 12 9 26 9s26-4 26-9V89M117 102c0 5 12 9 26 9s26-4 26-9" fill="#b9d57c" stroke="#8fad58" strokeWidth="2" />
            <path d="M18 69h51M18 83h51M18 97h51M35 63v48M52 63v55" stroke="#8ba667" strokeWidth="2" opacity=".8" />
          </g>
          <text className="campus-label" x="445" y="742">Dataset Library</text>
        </BuildingLink>

        <BuildingLink id="building.interface_lab" name="Interface Lab" href="/products/parallel-gui-tui" blurb="Parallel GUI/TUI workbench">
          <g transform="translate(770 570)" filter="url(#campus-shadow)">
            <path className="campus-ring" d="M0 30 L108 0 L198 41 L91 72Z" fill="#dceafb" stroke="#aec5dc" />
            <path d="M0 30 L91 72 L91 151 L0 109Z" fill="#d0dfef" stroke="#aec5dc" />
            <path d="M91 72 L198 41 L198 120 L91 151Z" fill="#fff" stroke="#aec5dc" />
            <rect x="114" y="82" width="58" height="38" rx="4" fill="#76acd8" />
            <path d="M143 120v9m-14 0h28" stroke="#5b7e9c" strokeWidth="3" strokeLinecap="round" />
            <rect x="18" y="67" width="52" height="39" rx="3" fill="#f5fbff" stroke="#7fa6c6" />
            <path d="M24 76h39M24 84h18M24 93h31" stroke="#7fa6c6" strokeWidth="2" />
          </g>
          <text className="campus-label" x="869" y="738">Interface Lab</text>
        </BuildingLink>

        <BuildingLink id="building.campus_map" name="x64base Systems Hall" href="/docs/labtalk/overview" blurb="Laboratory Campus overview">
          <g transform="translate(548 422)" filter="url(#campus-shadow)">
            <path className="campus-ring" d="M0 47 L112 0 L224 47 L112 95Z" fill="#cfe8ea" stroke="#8fbac2" strokeWidth="2" />
            <path d="M0 47 L112 95 L112 205 L0 157Z" fill="#d8e8eb" stroke="#8fbac2" strokeWidth="2" />
            <path d="M112 95 L224 47 L224 157 L112 205Z" fill="#f9fdfd" stroke="#8fbac2" strokeWidth="2" />
            <path d="M67 73 L112 50 L157 73 L112 97Z" fill="#61d2cb" />
            <path d="M67 73 L112 97 L112 146 L67 122Z" fill="#4ca1bd" />
            <path d="M112 97 L157 73 L157 122 L112 146Z" fill="url(#campus-tower-front)" />
            <path d="M124 108h21M124 118h21M124 128h14" stroke="#fff" strokeWidth="4" strokeLinecap="round" />
            <rect x="143" y="144" width="42" height="43" rx="4" fill="#244c64" />
            <circle cx="164" cy="163" r="3" fill="#60d2cc" />
            <rect className="campus-window" x="21" y="94" width="20" height="27" />
            <rect className="campus-window" x="51" y="107" width="20" height="27" />
          </g>
          <rect x="542" y="662" width="238" height="50" rx="25" fill="#17384a" />
          <circle cx="570" cy="687" r="10" fill="#5dd4cc" />
          <text className="campus-sans" x="594" y="682" fontSize="10" fontWeight="800" letterSpacing="1.25" fill="#a6c0c9">x64base SYSTEMS HALL</text>
          <text className="campus-sans" x="594" y="699" fontSize="9.5" fill="#d9e6e9">source → runtime → evidence → lesson</text>
        </BuildingLink>
      </svg>
      <figcaption className="mt-2 text-sm text-muted">
        Each building opens its page. Educators and researchers: start with{" "}
        <Link href="/docs/labtalk/academic-start" className="text-brand">Academic Start Here</Link>.
      </figcaption>
    </figure>
  );
}
