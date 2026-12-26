// @dottalk.file v1
// subsystem: gui
// layer: gui
// owns: what shows while a table is being read
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
export default function Loading() {
  return <p className="wait" role="status">Opening the table...</p>;
}
