# JavaScript client for the x64base SQL server

Speaks XWP (`docs/contracts/X64BASE_XWP_V1.md`) to `x64base_sqld` from Node.js 20.9 or
later. No dependencies. It is the JavaScript twin of `include/xwp/xwp_client.hpp`; the
web page in `gui/web` is its first user (AIF-201, DQ-0318).

    import { connect, MetaKind } from '../../bindings/js/src/index.js';

    const db = await connect({ host: '127.0.0.1', port: 8766, database: 'cascade',
                               member: 'member.ai.cascadeapp', token });
    const { columns, rows, more } = await db.query('SELECT * FROM CASCADE_Items', { maxRows: 200 });
    const tables = await db.meta(MetaKind.Tables);
    await db.close();

- One request at a time. Calls made meanwhile wait their turn, so callers may share a client.
- A refused statement rejects with `ServerError`; grade its `state` (SQLSTATE), not its
  text. The connection stays usable. After a lost connection, `connected` is false.
- `N(n,0)` is a BigInt, other `N` and `F` are exact text, a date is `'2026-12-25'`, a
  date with time is a `Date`, binary is a `Buffer`, and NULL is `null`.
- `query(sql, { signal })` takes an AbortSignal. Aborting it stops the running statement:
  the query rejects with `ServerError` 57014 and the connection stays usable. A stop can
  take a moment, because the server looks for it between steps of its work.
- `query(sql, { maxBytes })` gives up on an answer whose rows take more: it rejects with
  `TooLarge` and the connection is closed.
- Reads only so far: no transactions. Their frames are encoded.
- The server has no encryption, so use it on this computer only. Read the token from its
  file and never put it on a command line.

Tests: `node --test` in this folder. They check every frame of
`docs/contracts/X64BASE_XWP_V1_VECTORS.txt` and replay its conversations.
