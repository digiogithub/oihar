# 0005. Names are corrected in code, from a list that the person teaches

Date: 2027-01-02. Status: accepted.

## Context

The recogniser does not know the names that the person uses, and what it writes reaches other agents, the
web and the notes. Measured with 18 phrases in two languages and five synthetic voices:

| Said | Written |
|---|---|
| initials of five letters, one by one | right in 9 of 10 in Spanish, once with another letter |
| agentd, in English | "agent D" |
| agentd, in Spanish | "Allen de", "Allende", "AGD", "A Gen D", "Agente", "vayan TD" |
| Kubernetes, Coolify | "cubernetes", "Qualify" |

## Options

- **Word list inside the recogniser** (sherpa-onnx, beam search). It fixed the names that it almost had
  right (the initials, a name of two English words) and no "agentd" in Spanish. With more weight it repeated a name three times at
  the end of other phrases. It also has to load again for each change. Left out.
- **The list in the instructions of the model.** It ignored it. Left out.
- **Correcting the text in code.** Chosen.

## Decision

`~/.config/oihar/words.txt` has one name on each line and, after `=`, what the recogniser writes instead.
It is read for each phrase. Before anything else sees the phrase, `vocab.fix` replaces:

1. what is the name without capitals, accents or spaces ("agent D"), and what the person taught;
2. what sounds the same read in Spanish or English ("cubernetes");
3. what is one letter away, or two in a long name, only from eight sounds up, or in initials.

A word that is less near is not changed. The model is told beside the phrase that it may be that name, and
decides with the context: "Pandolo" became Pando, and "the agent of Pando" stayed.

The person teaches a name by voice (`learn_word`), always with card and number, because it changes what
later phrases say; or with `oihar word`. The Memory view lists and deletes them.

Numbers and the words that answer a confirmation are never changed nor accepted as a way to hear a name.
Neither is a phrase of common words only.

## Consequences

- With 19 names, 1,500 sentences of ordinary documents had no wrong change.
- "Agente" for agentd stays wrong: it is a common word in this application, and the model did not dare.
  Saying it in English, or teaching another way to say it, avoids it. The card shows the message before
  it is sent.
- Names that are also common words ("Velero") get their capital letter.
- How Oihar says these names aloud is not changed.
