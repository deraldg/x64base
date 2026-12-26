// @dottalk.file v1
// subsystem: gui
// layer: gui
// owns: what shows when a page fails for a reason nobody planned for
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
'use client';
import { Trouble } from '../components/Trouble.jsx';

export default function Failed() {
  return <Trouble what="This page failed" why="The reason is in the window the web page was started from." />;
}
