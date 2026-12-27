// The last experiment of the lesson Two Clerks, One Soldier: programs instead of people.
//
//   node race.mjs
//
// One program adds 1.00 to a soldier's pay forty times. Then two programs do it at the same time. Each line prints how
// many changes the server accepted, and how far the pay really grew. They should be the same number.
import { openCounter } from './counter.mjs';

const TIMES = 40;
const counter = await openCounter();
try {
  const clerks = [await counter.clerk(), await counter.clerk()];
  const pay = async () => Number((await clerks[0].query('SELECT NEW_PAY FROM SOLDIERS WHERE ID = 6')).rows[0][0]);
  for (const [who, working] of [['one program', clerks.slice(0, 1)], ['two programs', clerks]]) {
    const before = await pay();
    let accepted = 0, refused = 0;
    await Promise.all(working.map(async (clerk) => {
      for (let i = 0; i < TIMES; ++i) {
        try {
          const { affected } = await clerk.query('UPDATE SOLDIERS SET NEW_PAY = NEW_PAY + 1.00 WHERE ID = 6');
          accepted += Number(affected);   // `accepted += Number((await ...).affected)` would lose counts of its own
        } catch (e) {
          if (!e.state) throw e;
          ++refused;
        }
      }
    }));
    console.log(`${who}: accepted ${accepted}, refused ${refused}, the pay grew by ${(await pay() - before).toFixed(2)}`);
  }
} finally {
  await counter.close();
}
