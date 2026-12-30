// @dottalk.file v1
// subsystem: gui
// layer: host
// owns: how the web page is built and what every answer carries
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
import path from 'node:path';
import { WITHOUT_APP } from './lib/apps.js';

const repo = path.resolve(import.meta.dirname, '../..');   // the XWP client is in bindings/js

export default {
  turbopack: { root: repo },
  outputFileTracingRoot: repo,
  output: process.env.UIDEF_WEB_STANDALONE ? 'standalone' : undefined,   // tools/sqld/public_page/bundle.sh: a copy that needs no npm
  // The page shows no pictures, so the copy leaves out Next.js's picture program (45 MB, LGPL).
  images: { unoptimized: true },
  outputFileTracingExcludes: { '*': ['**/node_modules/sharp/**', '**/node_modules/@img/**', '**/node_modules/@emnapi/**', '**/node_modules/detect-libc/**', '**/node_modules/semver/**'] },
  poweredByHeader: false,
  devIndicators: false,
  rewrites: async () => ({ beforeFiles: WITHOUT_APP }),
  headers: async () => [{
    source: '/((?!_next/static).*)',
    headers: [
      { key: 'X-Frame-Options', value: 'DENY' },
      { key: 'X-Content-Type-Options', value: 'nosniff' },
      { key: 'Referrer-Policy', value: 'no-referrer' },
      { key: 'Cache-Control', value: 'no-store' },
    ],
  }],
};
