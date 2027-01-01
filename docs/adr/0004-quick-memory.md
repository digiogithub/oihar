# 0004: Quick memory and routines

Date: 2027-01-01. Status: accepted. The product owner asked for three things on top of the
proposal: nothing may be lost when the computer goes off, the notes go to Pando's knowledge base from
time to time, and the folder where Pando works can be chosen.

## Problem

Oihar kept a plain list, `facts`, and only added to it when told to "remember". The whole list was read
at the start of each conversation. In a test without that word ("I no longer use Helix, now I use Zed")
it answered "understood, I remind you that you use Zed now" and saved nothing. Conversations were lost
after ten idle minutes.

Pando's knowledge base stays as the long-term store of documents. This is about a small, fast memory of
the person, inside the binary, that works without Pando.

## Measurements

50 invented memories and 50 questions, many of them in the other language or in other words
(`spikes/memory/recall.py`; `nomic-embed-text` and `bge-m3` ran in a local server instead, so their
times do not compare well). Processor only. Small and written by us: good to compare, not to promise.

| Technique | Right one first | In the first 3 | In the first 5 | Per question |
|---|---|---|---|---|
| Words (BM25) | 14 | 16 | 16 | under 1 ms |
| `nomic-embed-text` | 15 | 16 | 16 | 31 ms |
| `multilingual-e5-small`, 118 M | 29 | 37 | 39 | 7 ms |
| `granite-embedding-107m-multilingual` | 44 | 48 | 49 | 3 ms |
| `embeddinggemma-300m` | 47 | 49 | 50 | 24 ms |
| `bge-m3`, 1.2 GB | 47 | 50 | 50 | 71 ms |

- Mixing words and vectors by rank made the first place worse with the good models (44 to 35).
- Scores of right and unrelated memories overlap, so no threshold says "nothing is known about this".
- 10,000 vectors of 384 numbers take 15 MB; comparing them all takes about 6 ms.

The whole list in the conversation, with the real model and 20 questions (one run):

| Memories | Right answers | First sentence of the conversation |
|---|---|---|
| 0 | does not apply | 2.7 s |
| 50 | 19 | 4.2 s |
| 300 | 18 | 10.5 s |

The model as a writer, one conversation: of four things worth keeping it extracted three, left out
jokes, questions and doubts, missed a routine, and got one date wrong ("until Sunday").
Given a saved routine with three steps, it called them in order.

## Decision

### Storage: one plain file, and the vectors in RAM

`~/.local/share/oihar/memory/`, private like the voiceprint:

- `notes.jsonl`: the truth. One note on each line: `kind` (fact, preference, event, talk), `subject`,
  `text`, the day it was `said`, `until`, `asked` or heard, `pinned`, the last day it was `used`, what it
  said `before`, and `old` when it is only in the long-term memory.
- `talk`: what the person said and has not been read again yet.
- `routines/<name>/SKILL.md`: one folder for each routine, in the format that Pando also uses.
- `sent.jsonl`: which documents the knowledge base has, and where.

Every change is written at once, to a new file that is flushed and renamed, and each phrase goes to
`talk` before it is answered. So there is nothing to save when the computer goes off: killed in the
middle of a conversation, Oihar took its notes the next time it started. Lines that cannot be read are
copied to `notes.jsonl.damaged`.

The vectors come from `granite-embedding-107m-multilingual` (Apache 2.0, 121 MB, `memory.gguf`), on the
processor and through the llama.cpp that the binary already has (`native/embed.c`). They are made again
at each start, and compared one by one. Up to 1,000 notes stay at hand; the oldest go to the long-term
memory.

Left out:

- **A graph.** The questions are of one step, and the model joins two notes when it has both.
- **A database.** SQLite or a vector index pays off with far more notes.
- **Word search.** See the table.

### Three layers

1. **Conversation.** When it ends, one line about its subjects is kept until the next day.
2. **Quick memory.** A conversation starts with the pinned notes (20 at most) and that line. Each phrase
   brings its 5 nearest notes that were not told yet, with the day they were said.
3. **Pando's knowledge base.** One document for each subject under `oihar/`, and one a month for the
   conversations. They are always made from the notes, so what is forgotten goes away there too. They are
   brought up to date after reading a conversation again, every half an hour without talk, and at once
   when something is forgotten by voice. `search_memory` looks there and in the notes.

Pando works by default in `~/.local/share/oihar/pando`, so the knowledge base is private. The Memory view,
or `pando_folder` in the settings, makes it work in another folder and use that one's knowledge base. Then:

- The notes are written there. If that folder is a repository or is shared, so are they.
- The documents are first deleted from the base that is left.
- The result of `search_memory` counts as text from outside, because others may have written it.

### Writing

- **Asked** ("remember that..."): at once.
- **Heard**: ten minutes after the last phrase, or at the next start, the model reads the phrases of the
  person again, and only those, and proposes notes. It takes 5 to 12 s and stops if somebody speaks.
- The model says which saved note is no longer true; the new one takes its place and remembers the old text.
- Code checks each proposal: at least 60 % of its words come from the person, it is no doubt
  ("maybe I will..."), and it has no password.
- Code works out the dates, from the phrase and not from the note: the model left "on Thursday" out of
  "on Thursday I leave until Sunday", which moved the end by a week.
- Notes with a date expire. Heard notes that are not used for 90 days leave the quick memory.

### Routines

"When I say cinema mode, do this and that" saves a list of up to eight calls to the existing tools, never
code or shell. The card shows the steps and it is saved with the number. Running it skips no question:
each step goes through the gate. Only a search or a page written in the routine goes without asking,
because the person approved that text.

### Safety

- Heard notes need a voiceprint and come only from the enrolled voice, never from what a tool returned.
- A note is data for the model and never approves an action.
- The Memory view lists, pins and deletes everything, and turns heard notes off.

## Consequences

- The model finds most of what is worth keeping, not all: in repeated runs of the same conversation it
  missed one of five now and then. "Remember that..." is the way to be sure.
- Instructions far from the phrase were not followed: it did not search the knowledge base, nor always
  save what it was asked to. The reminder goes next to the phrase, and only when code sees the need.
- How well `search_memory` finds depends on Pando's embedding model. `nomic-embed-text`, which Pando
  suggests, did badly in Spanish above.
- Not built: offering a routine after seeing the same actions repeated, and editing the text of a note in
  the window.
