> **Historical record.** These results and commands apply to older revisions. See the [current build and code checks](../README.md#build-and-code-checks).

# Phase 0 and 1 verification

## Baseline and budgets

The baseline comes from `95761d0`. The original playable ROM is preserved locally at `build/baselines/wrestling-95761d0.z64.snapshot`. Its SHA-256 is `D39B532C2861BF36FA7293F1E2AD3D1CF1A6A591746622ED919AEB130AA7B3FE`. In Reality 0.1.34 on Windows, the original ROM went from roster selection and entrances to an in-ring pinfall using both emulated controller ports. The memory readings use a separate rebuild from that source revision with matching ELF symbols.

The first singles build targets 4 MiB. Reality ran its two-player and CPU matches in that configuration and also played Atlas's finish and rematch at 8 MiB. Measure arena transitions and loaded assets again before adding new rooms. The chosen format for Championship and Create-a-Wrestler persistence is 32 KiB cartridge SRAM. Validate save format, capacity, and persistence in Reality and on the intended hardware during the Championship pilot.

| Resource | Measured or allocated in Phase 1 |
| --- | --- |
| Video buffers | Three 320 × 240 color surfaces and one depth surface use 600 KiB at 16 bits per pixel. |
| Audio | Eight packaged PCM clips total about 1.72 MiB. The current sound loader loads them at startup. |
| Sprites | The 24 sprite files in the clean ROM build total about 235 KiB. |
| Geometry | The scene queues up to 4,096 triangles. Indexed meshes reuse projected vertices within a part of up to 512 vertices. |
| RDRAM margin | 420 KiB between the top of the reserved heap and its measured peak in the 4 MiB build. The reconstructed baseline had 464 KiB. Track that margin when adding assets. |

## Controller and frame timing

Replay inputs were injected through Reality's N64 controller interface. Each strike pulse lasted two vertical interrupts, or about 33 ms at the nominal 60 Hz rate. The same Volt versus Relampago matchup and eight strike inputs ran on both builds. The timing baseline used the original match logic with the match variable moved to static storage in a probe build so its state could be observed.

| Windows replay measurement | Baseline | Phase 1 |
| --- | ---: | ---: |
| Two-VI strike presses recognized | 8 of 8 | 8 of 8 |
| Median press to simulated move start | 7 VIs | 5 VIs |
| Median press to the first framebuffer change after move start | 8 VIs | 6 VIs |
| Median entrance frame interval in the sampled shot | 6 VIs | 6 VIs |
| Median match frame interval in the sampled local sequence | 9 VIs | 9 VIs |
| Longest frame interval in that local sequence | 10 VIs | 9 VIs |

Framebuffer changes track when a new frame becomes available. Timing a specific pose on a physical display requires a separate capture. The local sample still presents a new frame about every 150 ms, so rendering remains the main limit on visual responsiveness. The simulation advances in 60 Hz steps. Indexed geometry reuse reduces the repeated projection work per frame.

## Playable singles checks

- **Local play.** Volt versus Relampago reached a pinfall and rematch. Both ports moved and attacked. The replay landed a reversal, used quick and strong clinches, damaged arms and legs, and escaped a pin with a timed B press.
- **CPU play.** Standard Atlas finished a match by pinfall and repeated the end-to-end flow after Start. Host tests also finished CPU matches across all three wrestlers and difficulty levels.
- **Signatures.** Circuit Breaker, Furnace Drop, and Lightning Jab each spent Momentum, landed, and led to a three-count and rematch in Reality.
- **Regression tests.** `make test` covers contact timing, both grapple strengths and directions, early and late reversal timing, queued presses, limb effects, kickout attempts, all three finishers, CPU finishes, and resetting the result after a rematch.
- **Launch path.** Arcadia opened the ROM in Reality and reached the entrance showcase and updated roster. The repeatable match runs used the released Reality 0.1.34 plugins and two virtual controller ports. Physical controllers and physical N64 hardware need their own timing pass.

To repeat the host checks from an MSYS2 UCRT64 shell, run `make test HOST_CC=gcc`. For a CPU smoke test, launch the ROM in Reality with its diagnostic options `--headless --frames 480 --input 52:S:2,115:S:2` and a separate settings directory. The first Start opens the roster and the second starts the default CPU match.
