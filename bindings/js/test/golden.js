// @dottalk.file v1
// subsystem: bindings
// layer: test
// owns: the golden frames of X64BASE_XWP_V1_VECTORS.txt, read for the JavaScript tests
// project: project.x64base.jdbc
// lane: AIF-201
// owner: member.derald
// status: experimental
import { readFileSync } from 'node:fs';

const FILE = new URL('../../../docs/contracts/X64BASE_XWP_V1_VECTORS.txt', import.meta.url);

/** Every frame, in file order: { section, name, fromClient, bytes }. */
export function goldenFrames() {
  const frames = [];
  let section = 0;
  for (const line of readFileSync(FILE, 'utf8').split(/\r?\n/)) {
    const head = /^-- (.+?)  \[(C->S|S->C)\]  (\d+) bytes$/.exec(line);
    const title = /^(\d+)\. /.exec(line);
    if (title) section = Number(title[1]);
    else if (head) frames.push({ section, name: head[1], fromClient: head[2] === 'C->S', size: Number(head[3]), hex: '' });
    else if (/^ {4}[0-9a-f]{2}( [0-9a-f]{2})*$/.test(line)) frames.at(-1).hex += line.replaceAll(' ', '');
  }
  return frames.map(({ hex, size, ...f }) => {
    const bytes = Buffer.from(hex, 'hex');
    if (bytes.length !== size) throw new Error(`${f.name}: the file says ${size} bytes and holds ${bytes.length}`);
    return { ...f, bytes };
  });
}
