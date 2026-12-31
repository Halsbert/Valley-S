# Mutation

Insert Mutation on a track or as an ORIGIN insert. New instances start on Triode.
Existing state without muModel selects Classic and keeps the original parameter IDs,
ranges and order. The wet and dry paths report a fixed 24 samples of latency,
including Classic, to keep automation of the circuit selector aligned.

Select the circuit name or Evolve to open a page. Click the same tab to close it.
Drag values horizontally or vertically, holding Shift for precision. Circuit and
Evolve are menus. Use a modern circuit for the extended controls. Downsample
deliberately adds digital artifacts. Leave it at 1 for clean saturation.

Evolve uses a deterministic sequence per seed, with BPM divisions or a free
rate. The sequence starts at reset or a seed/style change, not at an absolute
beat on the timeline. Freeze holds the modulation offsets during playback.
Mutate generates a new base patch. In Tree, set the parent, audition its eight
variations and set a favourite as the next parent. The five locks protect Fold,
Cutoff, Feedback, Resonance and Grains. History remembers up to 32 manual
variations. Morph XY interpolates those five continuous controls between four
stored corners. History, corners, parent and live modulation offsets belong to
the current session. Save the active patch in the project or capture the audio.

Capture saves up to 30 seconds of processed stereo to Music/Valley S/Mutation.
Click the first row to save, then drag from the second row to an arrangement.
The buffer records processed frames only, skips host sleep and is recreated at
prepare. It uses approximately 12 MB per instance at 48 kHz. Disk I/O occurs on
the UI thread. The soft ceiling on the wet path is not a true-peak limiter.

## Standalone regression test

From the repository root with a C++20 compiler:

    g++ -std=c++20 -O3 Tests/Mutation/test.cpp -o mutation-test
    ./mutation-test

Checks stereo bounds, sample rates, block partition invariance, dry alignment
and ring wrap. Also run the host face tests and check project reload, host
compensation, drag/drop, tempo changes and automation on Windows.
