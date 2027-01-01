# The audio engine

How Chimedes turns a graph into sound, and the rules to follow when changing that code.

## From graph to sound

```text
UI thread                                          audio thread
─────────                                          ────────────
Track ── buildSchedule() ──► Schedule ── atomic ──► Sequencer ──► synthesiser ──► mix + reverb ──► device
(graph)   Source/engine      (notes of   pointer    (cursor and    (voices)        AudioEngine
                              one cycle)             active notes)
```

1. Each edit changes the model (`Source/model`), which is plain data.
2. `engine::buildSchedule` turns a track into a `Schedule`: the notes of one cycle, sorted by beat. It allocates freely, because it runs on the UI thread. A schedule never changes after it is built.
3. `AudioEngine::publishSchedule` hands a pointer to the audio thread. Each of the 16 tracks has its own slot.
4. In every callback, a `Sequencer` per track emits the notes of that stretch of beats and the synthesiser renders them.
5. Each track is rendered on its own and then added to the mix with its volume and pan, both the dry sound and what goes to the reverb.

WAV export uses a second `AudioEngine`, so an export sounds like playback and does not disturb it.

## The rule of the audio thread

The sound card asks for a block of audio every few milliseconds: 512 samples at 48 kHz are 10.7 ms. If the callback is late, there is a click. So nothing in it can take an unpredictable time: no memory allocation or release, no files, no waiting for another thread.

| What | How it reaches the audio thread |
| --- | --- |
| Schedules | An atomic pointer per track. The callback announces the one it uses; the UI frees an old one only when it is not announced |
| Play, pause, stop, tempo | Atomics |
| Volume and pan | Atomics. The gain glides to a new value in 20 ms, so it does not click |
| Preview notes | A lock-free queue with one writer and one reader |
| Notes of a MIDI keyboard | Another queue, written by the MIDI thread (`LiveMidiInput`) |
| Notes for a MIDI device | The other way round: audio writes each one to a queue with the time it is due, and the thread of `MidiOutSender` sends it, because talking to a device can block |
| Samples | The list of sounds is built on the UI thread and swapped. Old sounds are freed on the UI thread once no voice holds them |

**There is one lock.** `juce::Synthesiser` locks a mutex in every render. The UI takes the same mutex only when a sample is loaded or removed, for the time it takes to exchange two pointers. In theory the system could pause the UI thread in that instant. Removing the lock means replacing `juce::Synthesiser`.

Two parts of JUCE need care:

- `Synthesiser::findVoiceToSteal` allocates. `InstrumentSynthesiser` overrides it with a version that makes the same choice without allocating.
- `MidiBuffer` grows when it is full. The engine reserves 64 KB, enough for more than 3000 notes in one block.

## Checking it

`ChimedesAudioTests` (see [Building from source](../README.md#building-from-source)) runs the callback directly:

- on Linux, it counts every allocation and release inside the callback during 32 seconds of 16 tracks, with samples, live edits, voice stealing and tempo changes. The count must be zero;
- it frees samples and schedules while notes hold them;
- it edits from one thread while another renders. CI runs this with ThreadSanitizer, which reports data races;
- it checks note timing at 44.1, 48 and 96 kHz with four block sizes;
- it checks volume, pan and solo, and the channel and time of the notes for MIDI devices.

These tests do not use a sound card. They do not open MIDI devices, measure latency or prove that a given computer plays without clicks.

## If you change this code

- Add no `new`, `std::vector::push_back`, `std::string`, logging or file access to `getNextAudioBlock` or anything it calls.
- To send something new to the audio thread, build it on the UI thread and pass it with an atomic or the queue.
- Do not use global or `static` variables in a voice: playback and export run at the same time.
- Run the audio tests.
