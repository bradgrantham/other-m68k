# Brief: audio input ("tape in")

Received from Brad on 2026-11-26 and kept here as written. It was drafted outside this
repository; its last section lists what its author did not verify. What has been checked
against the board, the glue logic and a numerical model since then is in
`docs/rev2-plan.md` ("Audio input"), which is also where the decision will be recorded.

```text
Brief: a few-component audio input ("tape in") for Griffin Jr.

Goal
Add an on-board mono 3.5 mm audio input that lets a program digitize
line-level audio using only passive parts (optionally one comparator),
and a capture/playback path in the SDK. Design and prove it in the
emulator first; no board change is committed until that works.

Background
This comes from analysing 1980s Apple II recordings made through the
cassette input: one comparator bit read in a timed loop. Those keep only
zero crossings, sampled unevenly at about 8 kHz. Griffin Jr. can do much
better with the same idea, because it has evenly timed sampling and an
output stage that can serve as the feedback half of a converter.

What the spec already provides (spec/board.json)
- DUART input port IP0..IP5 reads live pin levels. IP0..IP4 are the
  joystick; IP5 is listed as spare (joystick.ip_spare = 5).
- AUDIO register: an 8-bit rotating PDM shifter, 8 bits per video line,
  about 126 kHz, resynchronised at each HSYNC, stepping every 96 CPU
  clocks. Followed by 1 k / 33 nF (4.8 kHz corner), then a 10 k : 2.2 k
  divider and a 10 uF blocking capacitor to the output jack.
- set_audio_cb (syscall 29): a function called once per line (15.7 kHz
  NTSC) from the HSYNC interrupt, which owns the AUDIO register.
- audio_start / audio_next / audio_last: stream raw pattern bytes, one
  per line.
- 1 MB RAM. The SD card is bit-banged by the CPU, so capture must go to
  RAM and be saved afterwards.

Proposed design: delta modulation using the existing output filter
- Input jack -> series capacitor -> input resistor -> summing node.
- Feedback: the node between the 1 k and the 33 nF of the audio output
  filter -> feedback resistor -> the same summing node.
- Summing node -> bias network setting it at the input threshold ->
  IP5 (or a comparator whose output drives IP5).
- Software loop: read IP5; write AUDIO = 0xFF or 0x00 (or a denser
  pattern scheme) so the filtered output moves the summing node back
  toward the threshold. The bit stream is the recording.
- If capture takes 8 decisions per line in step with the PDM shifter,
  each stored byte is exactly a playback pattern, so playback is the
  existing audio stream with the captured bytes, unchanged (the output
  is the inverse of the input, which is inaudible).
- Storage is 15.7 KB per second at 8 bits per line.

Simpler fallbacks, same jack and pin
1. Comparator only: no feedback, zero crossings only (what the Apple
   did), sampled per line from set_audio_cb or faster in a masked loop.
2. Dither: mix a triangle wave from the AUDIO output into the summing
   node open-loop; bit density then carries amplitude.

Questions to settle, roughly in order
1. Is IP5 really free and reachable on the current board revision?
   What is on that pin now (pull-up, series resistor, header)?
2. The DUART input threshold and whether it is stable enough to bias
   against with a divider or trimmer. If not, add one comparator
   (single-supply, rail-to-rail output) with a fixed reference. Note any
   spare gate already on the board, but a Schmitt input's hysteresis is
   wrong for the feedback loop.
3. Resistor values: input and feedback resistors against the 1 k source
   impedance of the filter, so the loop does not load the output filter
   noticeably and line level (about 1 V rms) does not overload it.
4. Can a capture loop make 8 read-decide-write steps per line locked to
   the shifter (96 CPU clocks each), given the video time-slicing and
   DTACK waits on RAM and DUART cycles? If not, what rate is achievable
   and does a per-line (15.7 kHz) or 4-per-line loop still give useful
   quality? A write to AUDIO replaces the whole shifter, so decide
   whether the loop writes whole patterns or times single-bit changes.
5. Slew limit and noise of a first-order loop with a 4.8 kHz leaky
   integrator at the achievable rate: estimate the usable bandwidth and
   signal-to-noise, then confirm by simulation.
6. Interaction with paddle measuring (it uses the DUART counter and
   input-change interrupts) and with audio playback (the output is in
   use during capture, so there is no monitoring).
7. Whether recording should mute the output jack, since the feedback
   signal appears there.

Suggested steps
1. Emulator: model the input jack (a WAV file as the source), the
   summing node, the threshold and the existing RC. Expose the result on
   IP5.
2. SDK: a capture routine to RAM and a playback routine, plus a small
   test program that records N seconds and plays them back.
3. Measure in the emulator: sine sweeps and a speech sample; report
   bandwidth, distortion and noise against the fallbacks.
4. Only then: schematic change, values, and a spec/board.json update
   (new "audio_in" section, IP5 assignment, any syscalls).
5. Later, optional: a Griffin BASIC statement for record/play.

Deliverables
- A short design note answering the questions above with the measured
  numbers.
- Emulator and SDK changes with the test program.
- The proposed schematic fragment and parts list.

Things not verified by the author of this brief
- All circuit values and quality expectations are estimates.
- Loop timing was not counted against the bus slot structure.
- The DUART input threshold is from memory (TTL-level, near 1.4 V).
```
