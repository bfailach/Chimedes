# Engineering review

December 2026. Scope: audio engine, sequencer, model, file format, export, interface, build, tests and documentation.

## Findings and changes

| # | Severity | Finding | Change |
| --- | --- | --- | --- |
| 1 | High | A `.chimedes` file with more than 16 tracks was accepted, and publishing track 17 wrote outside the engine's fixed array | Such a file is refused with a message. The engine also ignores a slot out of range |
| 2 | High | The audio callback allocated and freed memory when all the voices of a track were in use, although a comment said it never did. The cause is `juce::Synthesiser::findVoiceToSteal` | Same choice of voice, without allocating |
| 3 | High | Loading a sample while playing added and removed sounds one by one under the audio thread's lock, and the last reference could be released, and its memory freed, on the audio thread | The list is built apart and swapped. Old sounds are freed on the UI thread |
| 4 | High | On macOS toolchains without `std::from_chars` for decimals, the project reader does not compile. Reproduced with LLVM's libc++ 18 | A locale-independent alternative is used there |
| 5 | Medium | Playback and WAV export shared a global counter without synchronisation: a data race, and the same project gave a different file if the app was playing | A counter per synthesiser. The same project always gives the same bytes |
| 6 | Medium | Between reading a new schedule and announcing it, the UI could consider it free | The callback announces it and reads again |
| 7 | Medium | A WAV export deleted the previous file before writing, so a full disk lost both | Temporary file, then replace |
| 8 | Medium | The undo history could keep 3000 copies of the whole project | Limited to about 64 MB, and never fewer than 30 changes |
| 9 | Medium | With more than 15 instruments, MIDI channels were shared and every track announced its program at the start: all but the last sounded with the wrong instrument | Shared channels get a program change before each note |
| 10 | Low | Pause, stop and play before the next callback cut the first notes | Both requests are handled together |
| 11 | Low | A short note repeated within one block ended when it repeated, not on its beat | It ends on its beat |
| 12 | Low | Repeated track ids and unlimited coordinates were accepted. Escaped characters such as emoji were read wrongly | New ids, limits, and surrogate pairs |
| 13 | Low | Opening a project below 40 or above 240 BPM changed its tempo; the file and the engine allow 20 to 400 | The slider covers 20 to 400, and a tempo with decimals is kept |
| 14 | Low | A new project could keep a sample's id as its instrument, without the sample. Unreadable samples loaded as silence | Piano instead; an error message |
| 15 | Low | The window could be shrunk until the panels overlapped, and opened larger than a small screen | Minimum of 1000 × 640, and it opens at a size that fits |
| 16 | Low | Nodes could only be selected and moved with the mouse | Arrows, Ctrl+Left and Ctrl+Right. Also Home, Ctrl+E and Ctrl+0 |

The graph-based design, the sounds and the look are the same.

## Checks run

On Ubuntu 24.04 with GCC 13, unless noted.

| Check | Result |
| --- | --- |
| Engine tests | 79 of 79 (before: 73). Six of the new or extended ones fail on the previous code |
| Same tests with Clang 18 and libc++, and with AddressSanitizer and UBSan | 79 of 79 |
| Audio tests (new) | 9 of 9. Four fail on the previous code: allocation in the callback, sample release, pause and stop, repeatable export |
| Audio tests with ThreadSanitizer, and with AddressSanitizer and UBSan | 9 of 9, no reports |
| Application build and start on a virtual display | Builds; checked at 1600 × 1000 and 1280 × 720 with selection, movement, undo, export menu, dice and the save dialog |

Time per 512-sample block with 16 tracks, on this review's 2-core machine without a sound card: median 0.64 ms and maximum 1.3 ms, of the 10.7 ms available. The previous code gave 0.70 and 2.0 ms; with a single run of each, that difference is not a measured improvement. Building the schedule of a 2000-node chain went from 6.9 to 1.7 ms.

## Not verified

- **Real audio devices.** The review machine has none. Clicks, latency and changing the device while playing need testing by ear.
- **Windows and macOS.** Nothing was built there. The CI workflow now also builds the app on Linux and runs the audio tests on Linux and Windows, but it has not run yet.
- **Opening the exported WAV and MIDI in a DAW.** The tests read them back; no other program did.

## Remaining limits

- `juce::Synthesiser` keeps one lock: see [the audio engine](audio-engine.md#the-rule-of-the-audio-thread).
- Two tracks with the same instrument share a MIDI channel on export. In a player that merges tracks, the same note on both can be cut short.
- The WAV is rendered in memory: a 20-minute export, the maximum, needs about 460 MB.
- Samples are transposed with linear interpolation, which adds some high-frequency noise far from the original note.
- Tab hides the panel, so buttons and lists cannot be reached with the keyboard alone. Changing that affects a documented shortcut.
- The tempo is not part of undo.

## AI tool references

None in the project's files. The `JUCE` submodule includes its own `AGENTS.md` and `CLAUDE.md`; they belong to JUCE and were not changed.
