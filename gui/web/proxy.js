// @dottalk.file v1
// subsystem: gui
// layer: host
// owns: who may ask: only a browser that came here by this computer's own name, or by the page's one public name
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
//
// The page listens on 127.0.0.1 and has no login of its own. A web site can still point
// a name of its own at 127.0.0.1 and have a visitor's browser read the answers (DNS
// rebinding), so a request that names any other host is refused. With a public address
// (lib/public.js) that name is the only one, and each visitor has a pace to keep.
//
// It also says which app an address is in (lib/apps.js). next.config.mjs then takes the app
// off, /chinook/tables to /tables, so every page is written once.
import { NextResponse } from 'next/server';
import { APP_HEADER, APPS, appAt } from './lib/apps.js';
import { LIMITS, PUBLIC, Pace, visitorOf } from './lib/public.js';

const LOCAL = /^(127\.0\.0\.1|localhost|\[::1\])(:\d+)?$/i;
const pace = new Pace(LIMITS.requestsPerMinute);

/** The request, passed on with the app its address is in. */
function toApp(request) {
  const app = appAt(request.nextUrl.pathname);
  if (!app) return new NextResponse('There is no such page here.\n', { status: 404 });
  const headers = new Headers(request.headers);
  headers.set(APP_HEADER, app.id);   // whatever the browser sent in it is gone
  return NextResponse.next({ request: { headers } });
}

export function proxy(request) {
  const host = request.headers.get('host') ?? '';
  if (PUBLIC) {
    if (host.toLowerCase() !== PUBLIC.host) return new NextResponse(`This page is at ${PUBLIC.origin}\n`, { status: 403 });
    const wait = pace.take(visitorOf(request.headers.get('x-forwarded-for')));
    if (wait) return new NextResponse(`That is a lot of pages in one minute. Try again in ${wait} seconds.\n`, { status: 429, headers: { 'Retry-After': `${wait}` } });
    return toApp(request);
  }
  if (LOCAL.test(host)) return toApp(request);
  return new NextResponse('This page answers only on this computer. Open it as http://127.0.0.1.\n', { status: 403 });
}
