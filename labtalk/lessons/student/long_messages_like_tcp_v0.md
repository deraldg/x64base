# Long Messages, Like TCP v0

Status: draft
Audience: student, self-learner, instructor
Registry ID: lesson.student.long_messages_like_tcp

## Purpose

A post on the DotTalk++ BBS holds 240 bytes. A longer message is split into numbered parts, and
the reader puts them back together. TCP does the same job for almost everything you do on the
internet. In this lesson you send a long message, lose a piece of it, and see what the reader
can and cannot do about that. You also use the BBS to tell simplex, half-duplex and full duplex
apart.

## Concepts

**Who may talk, and when.**

| Kind | Meaning | On the BBS |
| --- | --- | --- |
| Simplex | one direction only | a notice that nobody answers |
| Half-duplex | both directions, one at a time | a hand-off and its ACK, or a turn-based game |
| Full duplex | both directions, at any time | two members posting without waiting for each other |

On a two-way radio you say "over" to hand the turn to the other side. This project has a token
called the conch that works in a similar way: only the session holding it may land code in the
shared repository, and the others wait for their turn.

**How a long message survives being cut up.**

| In TCP | On the BBS |
| --- | --- |
| connection | the message id (the number of the post holding part 1), plus the author |
| segment | one part, in one post |
| sequence number, which counts bytes | the `2` in `[part 2/4 of 5]`, which counts parts |
| acknowledgement, sent by TCP itself | an `ACK` reply, written by the reader |
| lost segment: TCP sends it again by itself | the reader names the missing part, and the sender must send it again |

People often say "TCP packets". The piece TCP makes is called a segment, and it travels inside
an IP packet.

## Apps, dataset and commands

- Python 3 and the project's own BBS tools: `tools/bbs/bbs_wire.py`, `bbs_parts.py`, `bbs_cli.py`
- A practice board: `FakeDaemon`, the stand-in server the project's tests use. It lives in
  the memory of your Python session.
- Dataset: 110 numbered words, so that a gap is easy to see

## Setup

Open a terminal in the top folder of the project, start `python`, and paste this:

```python
import sys
sys.path[:0] = ["tools/bbs", "tools/ai_plugins/mcp_server"]
import bbs_wire, bbs_cli
from test_x64base_mcp import FakeDaemon
board = FakeDaemon({"member.student.ana": "practice", "member.student.ben": "practice"})
ana = bbs_wire.BbsClient("member.student.ana", "practice", "127.0.0.1", board.port)
ben = bbs_wire.BbsClient("member.student.ben", "practice", "127.0.0.1", board.port)
def show(posts):
    for p in posts: print(bbs_cli.fmt_post(p))

```

You now have a board and two members, Ana and Ben. The board starts with one old post, number 1.
Do the steps in order, once each, or your post numbers will differ from the ones here.

## Student Path

**1. One way.** Ana posts a notice. Nobody replies.

```python
ana.post("Notice", "The lab closes at noon today.")
```

**2. Taking turns.** Ana hands work to Ben, and Ben answers.

```python
ana.post("HANDOFF homework", "Ben, please check question 4.")
ben.reply(3, "ACK. Question 4 is right.")
```

**3. Send a long message.** Ana sends 771 bytes. Look at the stored posts first, then at what
Ben's reader makes of them.

```python
text = " ".join(f"word{i}" for i in range(1, 111))
ana.reply_message(3, text)
show(ben.read(thread=3))
show(ben.read_messages(thread=3))
```

**4. Lose the last part.** The BBS has no command to delete a post, so you reach into the
practice board and take the newest one out.

```python
board.posts.pop()
show(ben.read_messages(thread=3))
```

**5. Send it again.** Ana sends the same text, starting from part 4.

```python
ana.resume_message(5, text, 4)
ben.read_messages(thread=3)[-1]["body"] == text
```

**6. A part arrives late.** Take part 3 out, read, then put it back at the end.

```python
late = board.posts.pop(6)
show(ben.read_messages(thread=3))
board.posts.append(late)
[p["id"] for p in board.posts]
ben.read_messages(thread=3)[-1]["body"] == text
```

**7. A part arrives twice.** Add a second copy of part 2.

```python
board.posts.append(dict(board.posts[5]))
ben.read_messages(thread=3)[-1]["body"] == text
```

**8. Both at once.** Ana and Ben each send a long message without waiting for the other.

```python
from threading import Thread
a = Thread(target=ana.reply_message, args=(3, text))
b = Thread(target=ben.reply_message, args=(3, text.replace("word", "term")))
a.start(); b.start(); a.join(); b.join()
for p in ben.read(last=8): print(p["id"], p["by"], p["body"][:30])

for m in ben.read_messages(last=8): print(m["id"], m["by"], m["parts"], m["missing"])

```

Type `exit()` when you are done. The board and everything on it are gone.

## Expected Observations

- **Step 3.** The message is stored as posts 5, 6, 7 and 8. Each begins with a label:
  `[part 1/4]`, then `[part 2/4 of 5]` and so on. The reader shows one message, marked
  `[4 parts]`.
- **Step 4.** The reader says `[3 of 4 parts, MISSING 4]`. The text stops at `word92` and ends
  with `[MISSING part 4 of 4]`.
- **Step 5.** The new part is post 8, and the comparison prints `True`.
- **Step 6.** While part 3 is out, the reader says `MISSING 3` and marks the gap between
  `word62` and `word93`. After it returns, the posts are stored in the order
  `[1, 2, 3, 4, 5, 6, 8, 7]`, and the comparison still prints `True`.
- **Step 7.** `True` again. The reader keeps the first copy and ignores the second.
- **Step 8.** The posts of the two messages are usually mixed together, and the mix can differ
  from run to run. The reader still separates them, and both `missing` lists are empty.

## Where the comparison stops

- **TCP repairs. This reader only reports.** A TCP sender keeps a copy of what it sent and waits
  for an acknowledgement. If none comes in time, it sends the data again, and the program using
  TCP usually never notices. Here Ana has to read the word MISSING and act on it.
- **The label says how many parts there are.** That is how the reader knew part 4 was missing
  when nothing came after it. A TCP segment does not carry a total. A receiver sees a gap when
  later data arrives, and a lost last piece is caught by the sender, whose acknowledgement never
  comes.
- **TCP is already underneath.** Each post travels to the BBS over a TCP connection, so the
  network does not quietly lose one. A real BBS message loses a part when sending stops halfway,
  for example because the BBS refuses the next post.
- **"Full duplex" describes the two people, not the server.** The BBS server handles one
  connection at a time and stores one post after another. On each connection the client asks, the
  server answers and ends its answer with a line holding only a dot, much like "over". TCP itself
  can carry data in both directions at once.

## Questions

1. In step 4, how did the reader know that a part was missing and not just that the message was
   short?
2. Ana's label could have said only `2/4`. What would go wrong in step 8 if both messages came
   from the same member?
3. In step 1 Ana learns that her notice was stored, but not that anyone read it. What would she
   need for that, and which kind of conversation would it become?
4. A chess game on the BBS is half-duplex. What could go wrong if both players moved whenever
   they liked?
5. Suppose Ben's reader asked Ana for a missing part by itself. What must Ana's side keep, and
   for how long?

## Safety

- The practice board uses its own address on your computer. Nothing here reaches the house BBS,
  and no login or real token is used. `practice` is a made-up token.
- Do not try step 4 on a real board. Its posts are kept as a record.

## Proof Links

- `tools/bbs/test_bbs_parts.py`: missing, late, repeated and mixed parts, and finishing a stopped
  message, tested without the real BBS
- `docs/manuals/user/bbs.md`, section 7: how long messages work on the real BBS, with a live run
  of a four-part message. A missing part has not been tried on the real BBS.
- `docs/manuals/user/proofs/user_bbs_parts_v1.console.txt`: that live run
- Diagrams: `labtalk/diagrams/bbs_message_parts_path_v1.mmd` and
  `labtalk/diagrams/bbs_message_parts_sequence_v1.mmd`
- TCP: [RFC 9293](https://www.rfc-editor.org/rfc/rfc9293), sections 2.2, 3.4 and 3.8

## Instructor Notes

- Allow about 30 minutes (an estimate, not yet timed with a class).
- Radio books and some standards use "simplex" for what this lesson calls half-duplex: one
  channel, one speaker at a time. Tell students to check which meaning a text uses. See
  [Duplex (telecommunications)](https://en.wikipedia.org/wiki/Duplex_%28telecommunications%29).
- Credits: comparing the BBS to TCP packets and to simplex and duplex is Derald's idea. "The
  conch" comes from William Golding, *Lord of the Flies* (1954).

## Next Gate

A student who did not write the lesson follows it on Windows. The steps were run on Linux with
Python 3.13 on 2026-12-24.
