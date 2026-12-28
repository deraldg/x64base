// @dottalk.file v1
// subsystem: gui
// layer: host
// owns: the fields of one table, for the list beside the SQL box
// project: project.x64base.gui
// lane: AIF-215
// owner: member.derald
// status: experimental
import { fieldsOf } from '../../../../lib/query.js';

/** GET /sql/fields/<table> */
export async function GET(_, { params }) {
  return Response.json(await fieldsOf(decodeURIComponent((await params).table)));
}
