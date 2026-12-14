> **Historical plan.** The [current controls](../README.md) cover walking, punching and grappling. The milestones below describe the earlier design.

# Wrestling Game development roadmap

## Starting point and release scope

The current Nintendo 64 ROM opens into a three-wrestler roster or an entrance showcase. Volt Mercer, Atlas Cinder, and Relampago have their own entrances and bios. Breakwater Arena supports local two-player matches with movement, strikes, a grapple, pins, and rematches. Relampago's imported rig and animations are already part of the game. The match loop samples brief controller presses independently of rendering.

The release target is an original 3D wrestling game with local and CPU matches, two-tier grappling, timing-based counters, momentum and body damage, backstage brawls, ladder matches, guest referees, breakable tables, seven original championship paths, and Create-a-Wrestler. Each phase ends with a playable ROM and a check that determines whether to move on. Move timings, content counts beyond the seven belts, and hardware requirements are settled by playtesting and profiling.

## Player flow

| Where the player starts | What they do | Where it leads |
| --- | --- | --- |
| **Exhibition** | Choose a CPU or local opponent, pick the match rules and venue, and select wrestlers. Watch or skip their entrances. | Play through the match and its victory condition. Rematch, change the lineup, or return to the title. |
| **Championship** | Start or resume a run for one belt. Follow the next event and its match objective. | A win, loss, or specified match condition determines the next event. The game saves the new route and lets the player continue or return later. |
| **Create-a-Wrestler** | Build a wrestler or edit an existing wrestler's attire and moves. Preview the entrance and try the moves in the ring. | Save the wrestler or variant, then select it in eligible matches. |
| **Entrance showcase** | Pick a wrestler and watch their entrance or read their bio. | Return to the roster or title. |

In the ring, the loop is to create an opening, land a move, and decide whether to follow up, work a body part, or go for the win. The opponent can use the timing window to reverse and take control. A ladder match or backstage brawl changes how the player closes the match.

## Build order and dependencies

```mermaid
flowchart TD
    Baseline["0 · Baseline and budgets"] --> Singles["1 · Complete singles match"]
    Singles --> Rules["2 · Match rules and objects"]
    Rules --> Campaign["3 · Pilot championship and saves"]
    Rules --> Backstage["4 · Backstage routes"]
    Campaign --> Creator["5 · Create-a-Wrestler"]
    Baseline --> Creator
    Campaign --> Content["6 · Seven titles and content polish"]
    Backstage --> Content
    Creator --> Content
    Content --> Release["7 · Release validation"]
```

### Phase 0 · Establish the baseline

Keep a versioned copy of the current ROM and record how it boots, handles short presses, and performs during entrances and live matches. Measure frame time, memory use, and loading on Reality for Windows and the physical N64 when available. Use those readings to set budgets for meshes, textures, animation, crowds, and sound. Choose the supported memory configuration and save medium using the measurements and the eventual save requirements.

Define the shared data early. A wrestler definition holds appearance, presentation, move set, and CPU tendencies. A move definition defines legal positions, strength, body target, animation, contact, recovery, reversal window, and momentum effect. Match rules define the legal arena actions and victory conditions. The recorded match result carries the winner, finish type, and any objectives met. These definitions feed the CPU, campaign, and editor.

**Milestone.** Build the versioned ROM from the existing libdragon workflow, boot it through Arcadia and Reality, and record a full local match with both controller ports. Capture the baseline performance and input checks so later builds can repeat them.

### Phase 1 · Make one complete singles match

1. **Controls and grapples.** Move with the D-pad or stick and strike with A. Give immediate feedback when the player presses B in range. Release B for a quick grapple or hold through a readable cue for a strong grapple. In the grapple, use direction plus a face button to select a move. Start with a small move set that covers both tiers and their counters before expanding it.
2. **Timing and reversals.** Give strikes and grapples distinct anticipation, contact, and recovery. Use a dedicated counter button, with L as the first mapping to test. Each move has a readable reversal window tied to its animation. A well-timed counter transfers the advantage, and a missed counter leaves an opening. Check taps, held inputs, and queued moves at busy points in the match.
3. **Momentum, damage, and the finish.** Replace the energy bars with Momentum as the main match meter. Clean offense and successful counters build it. Targeted wear shows up in play, such as a limp after leg damage or weaker grip after arm damage. Give each wrestler one signature finisher with its own animation, setup, and momentum requirement. Follow knockdowns with pin attempts and test a timed kickout.
4. **CPU and presentation.** Have the CPU use the same move, timing, and recovery rules as a human player. Tune difficulty through choices and reaction timing. Synchronize the contact frame, opponent reaction, sound, and camera so players can read hits and reversals. Use Relampago's authored animations where they match the move and give each wrestler a distinct set of cues.

**Milestone.** Finish matches to a pin in Windows with a CPU opponent and with two controllers. Exercise both grapple strengths, early and late counters, visible limb wear, finishers, kickouts, and rematches across the three wrestlers. Compare input-to-move and input-to-screen timing with the baseline.

### Phase 2 · Add match objects and stipulations

- **Breakable tables.** Give tables rules for setup, collision, impacts, and breakage. Trigger the damage and visual break together when a valid move connects.
- **Ladder matches.** Let players position a ladder, climb, fight over it, fall, and retrieve the object above the ring. Use retrieval as the finish and test CPU behavior at every step.
- **Guest referee.** Give the referee a controllable role for counting falls and enforcing the selected rules. Define how player-controlled and CPU referees finish a match, including handoff if a controller disconnects.

**Milestone.** Complete each stipulation from setup to results and rematch. Verify the correct winner, object reset, camera behavior around the objects, and that regular singles matches still complete.

### Phase 3 · Prove the branching Championship Mode

Build one original title route first. A qualifier win can advance straight to a contender match, a loss can open a second-chance bout, and a specified win condition can send the player to a different challenger. Define which branch takes precedence when a special objective and a regular result both apply. Show the player the current objective and save the wrestler, belt, route, and next event when a result advances the campaign.

**Milestone.** Play every win, loss, and special-condition route in the pilot. Verify that each route reaches a next event or a clear ending. Close and relaunch the game at a saved event, then finish the run on the same route.

### Phase 4 · Connect backstage areas

Start with ringside and one backstage room. Carry the wrestlers, momentum, injuries, and any permitted held object through the transition. Build camera and collision rules for doorways and tight spaces, and define how a backstage match ends. Extend the route to original spaces such as a locker room, concessions bar, parking area, and service room once the first connection works.

**Milestone.** Fight through every connected doorway in both directions, finish a match backstage, and verify that a return to ringside or a rematch places both wrestlers correctly. Profile transitions and the busiest room against the memory and frame-time budgets.

### Phase 5 · Build Create-a-Wrestler

Use the same character definitions and move library as the built-in roster. The editor covers body and gear, colors and attire, move assignments, entrance motion and presentation, and CPU tendencies. Allow edits to existing wrestlers' attire and moves. Preview the wrestler and entrance and test the move set with the normal match controls. Save custom wrestlers and edited roster variants in the game's own save data.

**Milestone.** Create a wrestler and edit a roster variant, test both in matches, then close and reopen the ROM to verify appearance, moves, entrances, and CPU settings persist. Validate move and animation compatibility at the extremes supported by the editor.

### Phase 6 · Finish the seven-title lineup and polish

Expand the pilot into seven original championships with distinct rivals, objectives, stipulations, and endings. Use the existing match rules to support meaningful branches. Finish the roster's move sets, entrances, and bios in parallel with route authoring. Give new animation and art the same import and performance checks as the existing Relampago assets. Tune the camera, crowd, ring audio, impact reactions, and interface in live matches.

**Milestone.** Produce a content-complete ROM. Every title reaches its intended endings, every wrestler has a working move set and entrance, and each mode can be completed using a controller from title screen to results.

### Phase 7 · Validate and release

Run deterministic checks for short input edges, grapple timing, reversal windows, limb effects, finishers, pin counts, match rules, campaign branches, and save loading. Run full matches on Windows in Reality with a physical controller and test two-controller and CPU play. Check action cues under load, repeated room transitions, and saved progress and wrestlers across relaunches. Play the release candidate on the supported physical N64 configuration and save medium before signing off on hardware support.

**Milestone.** Package the tested, versioned `.z64` with controls and release notes. Verify it launches from Arcadia, completes a match, and resumes progress after relaunch. Keep the verification results with the release so later changes can rerun the checks that cover the affected systems.
