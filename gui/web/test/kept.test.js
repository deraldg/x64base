// @dottalk.file v1
// subsystem: gui
// layer: test
// owns: which answers the page keeps, and for how many readers a slow query runs
// project: project.x64base.gui
// lane: AIF-215
// owner: member.derald
// status: experimental
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { KEPT, Kept } from '../lib/kept.js';

/** A Kept with a clock of its own, and a query that takes `ms` on it. */
function start(options) {
  let at = 0, runs = 0;
  const kept = new Kept({ now: () => at, ...options });
  const query = (ms, rows = 1) => async () => { ++runs; await null; at += ms; return { columns: ['A'], rows: Array(rows).fill(['x']) }; };
  return { kept, query, runs: () => runs };
}

test('without the setting nothing is kept', () => assert.equal(KEPT, null));

test('a slow query runs once, for those who wait and those who come later', async () => {
  const { kept, query, runs } = start();
  const [a, b, c] = await Promise.all([1, 2, 3].map(() => kept.ask('slow', query(3000))));
  assert.ok(a === b && b === c);
  assert.equal(await kept.ask('slow', query(3000)), a);
  assert.equal(runs(), 1);
});

test('a quick one is asked again', async () => {
  const { kept, query, runs } = start();
  await kept.ask('quick', query(99));
  await kept.ask('quick', query(99));
  assert.equal(runs(), 2);
});

test('a failure is told to everyone who waits, and not kept', async () => {
  const { kept, query, runs } = start();
  const fail = async () => { throw new Error('too long'); };
  const all = await Promise.allSettled([kept.ask('k', fail), kept.ask('k', fail)]);
  assert.ok(all.every((r) => r.reason?.message === 'too long'));
  await kept.ask('k', query(3000));
  assert.equal(runs(), 1);
});

test('queries run one at a time, also after a failure, and the wait does not count as slow', async () => {
  const { kept, query, runs } = start();
  let inside = 0, most = 0;
  const one = (run) => async () => { most = Math.max(most, ++inside); try { return await run(); } finally { --inside; } };
  const fail = async () => { await null; throw new Error('too long'); };
  await Promise.allSettled([kept.ask('a', one(query(3000))), kept.ask('b', one(fail)), kept.ask('c', one(query(10))), kept.ask('d', one(query(3000)))]);
  assert.equal(most, 1);
  await kept.ask('c', query(10));
  assert.equal(runs(), 4, 'c was quick, so it is asked again');
});

test('when it is full, the answer unused longest goes', async () => {
  const { kept, query, runs } = start({ mostCells: 22 });   // two answers of ten rows
  await kept.ask('a', query(3000, 10));
  await kept.ask('b', query(3000, 10));
  await kept.ask('a', query(3000, 10));
  await kept.ask('c', query(3000, 10));
  assert.equal(runs(), 3);
  await kept.ask('a', query(3000, 10));
  assert.equal(runs(), 3, 'a was used last');
  await kept.ask('b', query(3000, 10));
  assert.equal(runs(), 4, 'b had gone');
  await kept.ask('big', query(3000, 100));
  await kept.ask('big', query(3000, 100));
  assert.equal(runs(), 6, 'larger than everything it may keep');
});
