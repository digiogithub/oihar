# 0003: Text mind, tools and safety gate

Date: 2026-12-31. Status: accepted. The product owner chose the transcript as the default and asked for
the sound as an option in the settings.

## MiniCPM-o reads what the recogniser wrote

The same weights and the same engine run inside the binary, through `llama.h` instead of the duplex
audio interface (`native/think.c`).

| | Duplex audio (0002) | Text |
|---|---|---|
| Spanish accents | some are lost | kept in every answer read |
| Tool calls | off in the C interface | the model's own format works |
| Graphics memory, 40 layers of experts in RAM | 5.6 GB | 2.3 GB |
| First words of an answer | paced at a few per second of audio | 0.2 to 0.4 s |
| Tone, language and technical words from the sound | yes | no: only what Parakeet wrote |

The list of words that restored accents (`mend`, `lexicon.c`) and the patch to the audio engine are
gone. Screen understanding (M5) will need the vision part again.

### Hearing the sound, as an option

"Hear your voice, not just read it", in the look view, is off by default. When it is on:

- Only the audio encoder is taken from llama.cpp-omni (`audition.cpp`, behind
  `native/engines/hearing.cc`). Its vectors go into the same conversation, before the context and the
  words, so tools and accents work as before.
- The sound comes **besides** the transcript, never instead of it. The gate, the name and the
  confirmations look only at the text, so nothing in the sound can approve an action.
- Placed next to the words, the sound made the model copy orders whole ("tell the agent to stop") as
  the message. Before the context, it did so only with a misheard phrase.
- It takes 0.9 GB more of graphics memory and answers about half a second later. Turning it off frees
  that memory. The sound of a phrase stays in memory only.

The instructions stay in one sequence and the conversation in another, so a new conversation does
not read them again. It starts over after ten idle minutes or when the context runs short.

## The model asks, code decides

`acts` holds the list of tools and the rules; `hands` does the work. The model can only name one of
13 tools. The gate answers go, ask or never:

- **Ask always**: press a control, write text, message an agent, answer an agent, forget a fact.
- **Go**: open an application, list or read windows, list agents, read messages.
- **Go only while nothing from outside was read in this conversation**, or when the words are the
  person's own: search the web, open a page, remember. Otherwise ask. This stops a page or a message
  from sending data out through an address.
- What comes back from a tool is cut to 1800 characters, stripped of markup, and never tokenised as
  control tokens.

Pando runs as a child (`pando mcp-server --no-http`) and does not ask by itself in the version tried
(1.26.0), so this gate is the only one. Its tools are called by name from code; the model does not
see them.

## Confirmation

- The target is resolved before asking, so the card shows the exact agent, control and text, and it
  is looked for again just before acting.
- The card shows a random number of two digits, which is never spoken. Saying it proves that somebody
  read the card; "yes" is not enough, and neither is a recording made before.
- Only the enrolled voice counts. Without a voiceprint, actions that ask are refused.
- 40 seconds, a Cancel button, and any other subject cancels.
- Refusals and failures are fixed sentences. In a test the model, told that a number was wrong,
  said that it had sent the message.

## Consequences

- By default a misheard phrase reaches the model misheard. The card is what protects the person: it shows what
  will be sent, which the model sometimes words differently.
- Programs are started in their own session without our pipes. Waiting for them made a successful
  start look like a failure after ten seconds.
- Oihar knows that a start was accepted, not that a window appeared, and says so.
