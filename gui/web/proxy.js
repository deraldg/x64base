// @dottalk.file v1
// subsystem: gui
// layer: host
// owns: who may ask: only a browser that came here by this computer's own name
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
//
// The page listens on 127.0.0.1 and has no login of its own. A web site can still point
// a name of its own at 127.0.0.1 and have a visitor's browser read the answers (DNS
// rebinding), so a request that names any other host is refused.
import { NextResponse } from 'next/server';

const LOCAL = /^(127\.0\.0\.1|localhost|\[::1\])(:\d+)?$/i;

export function proxy(request) {
  if (LOCAL.test(request.headers.get('host') ?? '')) return NextResponse.next();
  return new NextResponse('This page answers only on this computer. Open it as http://127.0.0.1.\n', { status: 403 });
}
