# Chimedes user guide

Everything Chimedes can do, in detail. For a quick overview, see the [README](../README.md).

## Contents

- [The workspace](#the-workspace)
- [Look: a star atlas](#look-a-star-atlas)
- [Several tracks](#several-tracks)
- [Mixer](#mixer)
- [Scale and key lock](#scale-and-key-lock)
- [MIDI devices](#midi-devices)
- [Projects](#projects)
- [Instruments](#instruments)
- [Random](#random)
- [Export](#export)
- [How a graph sounds](#how-a-graph-sounds)
- [Rendering without a sound card](#rendering-without-a-sound-card)

## The workspace

The app opens with *Carousel*, an original 16-bar waltz in D minor for kalimba: each beat is a star on a ring, played clockwise in algorithm mode, and the stars sit further out the higher their melody note, like carousel horses. The **New** button (sheet icon) starts an empty one. The canvas fills the whole window, with floating panels: tracks on the left, file actions at the top, properties on the right and the transport at the bottom, with play, stop and pause in the middle of the bar.

| Action | How |
| --- | --- |
| Create a node | Double-click on empty space (it inherits the notes of the last selected node) |
| Move a node | Drag from its centre |
| Connect | Drag from the edge of a node to another |
| Select | Click a node or an edge |
| Select several nodes | **Shift+click** adds a node or takes it out, **Shift+drag** on empty space selects the ones inside the rectangle, and **Ctrl+A** selects all. Dragging one of them, the arrows and Delete act on all of them |
| Copy, cut, paste | **Ctrl+C**, **Ctrl+X**, **Ctrl+V**, or right-click a node or empty space. The edges between the copied nodes come along. They are pasted under the mouse, also in another track; connect them to the rest of the graph to hear them |
| Duplicate | **Ctrl+D**: a copy next to the original, without touching what was copied before |
| Delete | Delete or Backspace, with something selected |
| Move a node with the keyboard | Arrows (0.05 beats, or 0.25 with Shift). **Ctrl+Left** and **Ctrl+Right** select the previous or next node from left to right |
| Start and end | Right-click a node, or the buttons in the right panel |
| Node notes | Keyboard in the right panel: a click proposes a note and plays it, Shift+click builds chords; `<` `>` change octave. The proposal gets a white outline and is saved with Enter |
| Instrument | Right panel: the track's in an always-open list with an icon per instrument (it uses the panel's free space and scrolls; it shrinks while a node is being edited), and, if you like, another for each node in its drop-down |
| Try notes | Click the panel's keyboard or press **A W S E D F T G Y H U J K O L P** (from C to the D♯ of the next octave, starting at the first visible C). They sound right away. Several letters at once, or Shift, make a chord; **Z / X** change octave |
| Save the note or chord | **Enter** (Esc discards the proposal) |
| New, open, save | Sheet, folder and floppy-disk icons in the top bar (next to the project name), or **Ctrl+N**, **Ctrl+O**, **Ctrl+S** (**Ctrl+Shift+S**: save as). Before closing, opening another project or starting a new one, the app asks if there are unsaved changes |
| Tracks | Left panel: a click makes a track active (the one shown and edited on the canvas; the others keep playing but are not drawn, so graphs never overlap), a double-click renames it, the speaker mutes it, **S** solos it, **+** adds one (up to 16) and a right-click duplicates or deletes. Everything can be undone |
| New track window | **+** opens the new track in a floating window inside the app (like Zen Browser's Glance), over the dimmed canvas, which keeps showing the previous track. Edit it there with the right panel and the transport as usual. Buttons beside it: **close** (Esc or a click outside; the track stays and you go back), **expand** (it becomes the active track on the main canvas) and **discard** (deletes it; can be undone) |
| Random | **Dice** (or **R**): randomizes the active track right away. **Options** (sliders icon): choose what the dice randomizes (graph, notes, rhythm, instruments, algorithm, everything, or everything on every track); the choice is applied at once and the dice remembers it. Can be undone |
| Mixer | Faders icon in the bottom bar, or **M**: see [Mixer](#mixer) |
| Scale and key | The key button in the bottom bar: see [Scale and key lock](#scale-and-key-lock) |
| MIDI devices | Round socket icon in the bottom bar: see [MIDI devices](#midi-devices) |
| Export | Tray icon in the top bar, or **Ctrl+E**: **WAV** (audio, 48 kHz, 24-bit) or **MIDI**, choosing the length |
| Hide the right panel | **Tab**, or the panel icon in the top bar (next to export): the panel slides out and the canvas gets the whole width. Press it again to bring the panel back. While it is hidden the letter keys do not play the piano |
| Zoom | Mouse wheel; **Ctrl+0** fits the whole graph |
| Pan | Drag on empty space, or with the middle button |
| Play / pause | Space bar |
| Stop | Stop button, or **Home** |
| Undo / redo | Arrow icons in the bottom bar, Ctrl+Z / Ctrl+Y or Ctrl+Shift+Z |

The first two nodes of an empty track become the start and the end automatically. Node rings: green = start, violet = end, orange = unreachable. Note names show faintly next to each node and brighten on hover or selection; the time ruler only appears in timeline mode. Nodes that cannot be reached from the start are marked in orange, and the track stays silent until that is fixed.

## Look: a star atlas

The canvas is drawn as a star map on soft black (the *Starlight* theme). Each node is a star whose size follows its velocity. During playback:

- a spark travels along the edge towards the next note;
- the star flashes in its note's colour and sends out ripples in neighbouring colours (in a chord, the last ripple takes its other note's colour);
- the path played stays as a pastel trail that fades when the next cycle starts.

Colours follow the colour wheel by pitch class: C red, D orange, E green, G blue, A violet, B magenta. A C is the same colour in any octave, and the selected keys on the panel's keyboard use the same colours. The rest of the UI is almost monochrome, with starlight white as the only accent.

Fonts: [Sora](https://github.com/sora-xor/sora-font) for the UI and [DM Mono](https://github.com/googlefonts/dm-mono) for figures, both under the SIL Open Font License (see [`Resources/Fonts`](../Resources/Fonts)). They are bundled in the executable.

## Several tracks

Each track is an independent graph with its own options (mode, tree, traversal, instrument) and its own cycle: a 3-beat track against a 4-beat one gives a polyrhythm that repeats every 12 beats. All tracks share the BPM; the canvas only shows the active track, so graphs never overlap, while the others keep playing. New tracks get a different instrument so they can be told apart by ear.

## Mixer

The mixer has a strip per track, with volume (from silence to +6 dB), pan, mute and solo. Double-click a fader to put it back to 0 dB or to the centre. While any track is soloed, only the soloed ones play; a muted track stays silent even if it is soloed. The volume and pan also apply to what the track sends to the reverb. Everything can be undone and is saved with the project.

Exports follow the mixer. A MIDI file carries volume and pan as controllers 7 and 10, where 0 dB is the value 100; the most it can add is 4 dB.

## Scale and key lock

The key button opens a menu with the key (C to B) and the scale: major, natural, harmonic and melodic minor, dorian, phrygian, lydian, mixolydian, locrian, major and minor pentatonic, blues and whole tone. Choosing either turns the lock on, for the whole project.

With the lock on, every note plays as the closest one in the key (the lower one when two are equally close), on every track, in exports and when you try notes. The canvas and the panel show the notes you hear, and the piano dims the keys outside the key. Nodes keep the notes they were given: change the key while it plays to hear the piece in another mode, or turn the lock off to get the original back.

Random notes come from the locked key. In the dice's options, **Key and scale** picks a new one.

The lock also moves the notes of samples. For percussion, give the nodes notes that are in the key.

## MIDI devices

The socket button opens a menu with two parts. The choice is kept on this computer, not in the project, and a device that was unplugged is used again when it is back.

**Send the tracks to** a synth or another app: the first track goes out on channel 1, the second on channel 2, and so on. On macOS and Linux, *A "Chimedes" port for other apps* creates a port that a DAW can listen to; on Windows that takes a virtual MIDI cable such as loopMIDI. Turn **Also play the tracks here** off to hear only the device. Mute, solo and the key lock apply; the mixer's volume and pan do not, and no program changes are sent, so the sound is the one chosen on the device. Track 10 goes out on channel 10, which many synths keep for drums.

**Play notes from** a MIDI keyboard, or several. It plays the active track's instrument (or the selected node's), following the key lock. With a node selected and the right panel open, what you play is also proposed for the node, as with the computer keys: Enter saves it. Pedals and wheels are ignored.

## Projects

A project is saved as `.chimedes`: a readable JSON file with the BPM, the key, the track options and mix and every node and edge on its own line. The file name appears in the top bar and in the window title, with a dot (•) when there are unsaved changes. On Windows a project can be opened by dragging it onto `Chimedes.exe` or passing it as an argument.

When opening, missing fields take their default value, out-of-range values are clamped and edges to nodes that do not exist are dropped, so a hand-edited file does not leave the app in an impossible state. If the file is damaged, the message says on which line. A file with more than 16 tracks is not opened, because the audio engine has 16. When saving, a temporary file is written first: if anything fails, the previous file stays intact.

## Instruments

22 synthesized instruments, with no audio files, grouped by family in the track's list and the node's drop-down:

| Family | Instruments | How they are made |
|---|---|---|
| Keys | Piano, Electric piano, Organ, Harpsichord, Music box | Piano: stretched partials on two slightly detuned strings (the beating gives its two-stage decay) and a hammer thump. Electric piano: FM whose bark follows velocity, with stereo tremolo. Organ: seven drawbars, key click and a slow rotating-speaker shimmer. Harpsichord: bright plucked string. Music box: clamped steel tine |
| Mallets | Bell, Marimba, Vibraphone, Kalimba, Steel drum | Modal synthesis: each partial is a decaying sinusoid at the ratios of the real object (church-bell partials, bars tuned 1:4:10, tines, the octave and twelfth of a steel pan). The vibraphone has its motor tremolo |
| Strings | Plucked string, Harp, Strings | Karplus-Strong strings with a fractional delay (in tune up to the top notes), plucked at a point along the string. Strings: an ensemble of detuned sawtooths with delayed vibrato |
| Winds | Flute, Brass, Choir | Flute: breathy tone with a chiff and vibrato. Brass: sawtooths whose filter opens with the attack, with a small pitch scoop. Choir: six voices through the formants of an "ah" |
| Synth | Pad, Lead, Synth pluck | Band-limited oscillators (PolyBLEP) through a state-variable filter |
| Bass | Bass, Sub bass, Acid bass | Round filtered saw, pure sub, and a resonant filter that snaps shut |

Everything is in stereo, louder and brighter with velocity, and balanced so every instrument sounds about as loud as the others. Each instrument sends some of its sound to a shared room reverb (more for bells, pads and choir, almost none for basses). Several instruments can live in the same track, even holding the same note at once.

Projects made before keep their instruments: ids 1 to 6 are the original six and ids 17 to 32 the new ones (7 to 16 are samples). New tracks start on the piano.

### Your own samples

At the top of the track's instrument list (the loaded samples are listed right below it), or in a node's drop-down, **Load sample…** opens a WAV, AIFF, FLAC or OGG file (up to 30 seconds) and uses it as an instrument: the sample is taken as recorded at middle C (C4) and transposed for each note. A project holds up to ten samples; when there is no room, the ones nobody uses are removed. Loading the same file again reuses the sample.

The project stores the file's path, not the audio. If the sample is inside the project folder, the path is saved as relative, so the whole folder can be moved or shared. If a file is missing when opening, a warning appears and that sample stays silent; the rest of the project plays normally.

## Random

The dice randomizes right away; the options button next to it chooses what the dice does (by default, a new graph). Choosing an option also applies it. After randomizing, playback starts again from the beginning (if it was paused, it goes back to the start). Everything applies to the active track, except the key and the last option, and can be undone:

- **New graph**: see below.
- **Notes**: same shape, new scale and key (or the locked one); the melody follows the edges from the start and the end goes back to the tonic.
- **Rhythm**: new durations and velocities, with one character for the whole track (shorter or longer, more even or more accented). The end node keeps its duration, so the cycle stays the same length.
- **Instruments**: the track's and, sometimes, a few nodes with another one, from the built-ins and the loaded samples.
- **Algorithm** (in algorithm mode): tree (Prim only on undirected graphs), traversal, siblings and beat snapping.
- **Key and scale**: a new key for the whole project, with the lock on.
- **Everything**, and **Everything, on every track** (each with its own roll, in a single undo step).

The new graph is random: 5 to 14 nodes; a chain, branches, fan or web shape; nodes spread evenly or bunched; variable vertical spread; and an overall length of 4 to 16 beats. Notes land on a grid of beats or half beats and the last one ends exactly when the cycle does, so the cycle lasts a whole number of beats and the music follows the BPM. Notes come from a random scale and key, or from the locked one, with the odd chord, and the last note goes back to the tonic. The graph can always be played and the view adjusts to show all of it.

## Export

From the tray icon in the top bar. Before choosing the file you choose the length, with how long it lasts at the current BPM:

- **Full loop**: until every track lines up again (the least common multiple of their cycles; a 3-beat track and a 4-beat one give 12). If that goes over 4096 beats, as many loops of the longest track as fit.
- **1, 2, 4 or 8 loops** of the longest track.

Only the tracks that sound in the mixer play, with their volume and pan.

- **WAV**: rendered with the same engine, instruments and samples as playback, faster than real time with a progress bar and a cancel button. Stereo, 48 kHz, 24-bit, with a 2-second tail at the end so notes can die out. If the mix goes over 0 dB, the whole thing is turned down so it does not clip.
- **MIDI**: a standard file (format 1) with a tempo track and one MIDI track per track, with its name. Each instrument goes on its own channel, or several if tracks with a different volume or pan use it (channel 10, General MIDI percussion, is never used; with more than 15, channels are shared again, and each note on a shared channel says which program it uses; a program change there can affect a note that is still sounding) and the built-ins get a similar General MIDI program (piano, marimba, string ensemble, choir aahs, synth bass…). Samples get no program: assign whatever sound you like in the destination app.

## How a graph sounds

The engine turns each track into a **schedule**: the list of notes in one cycle with their starting beat. Audio only plays that schedule.

- **Timeline mode:** each node sounds at beat `x / 100` (100 px = 1 beat). The cycle runs from the start node until the end node finishes sounding.
- **Algorithm mode:** the graph is turned into a tree rooted at the start node (BFS, DFS, Dijkstra or Prim) and walked with BFS or DFS. The wait between nodes is the length of the edge joining them. The siblings of a branch can sound in sequence or together.

## Rendering without a sound card

`ChimedesRender` is built along with the app and renders to WAV with the same audio engine: the demo graph, or a project using the same export as the app (`ChimedesRender output.wav project.chimedes [loops, 0 = full]`):

```sh
./build/ChimedesRender_artefacts/Debug/ChimedesRender demo.wav timeline 2 3
```

Modes: `timeline`, `seq-bfs`, `seq-dfs`, `sim-bfs` (the small demo graph) and `carousel` (the waltz the app opens with). Then come the number of cycles and, optionally, the instrument id (see [`Source/model/Instruments.h`](../Source/model/Instruments.h): 1 organ, 6 bass, 17 piano, 25 strings, 28 choir…). The tool prints the expected time of each note next to the onsets it detects in the audio.
