// @dottalk.file v1
// subsystem: gui
// layer: host
// owns: the rows of one list on a designed screen, for the page that is already open
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
import { loadList } from '../../../lib/app.js';

/** GET /lists/<list>?value=<the shared field of the row selected above>&rows=<how many> */
export async function GET(request, { params }) {
  const asked = request.nextUrl.searchParams;
  return Response.json(await loadList(decodeURIComponent((await params).list), asked.get('value') ?? '', Number(asked.get('rows'))));
}
