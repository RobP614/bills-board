# ESPN field notes (captured 2026-12-03, week 13)

Real captures in this folder (`*-raw.json`, unmodified):

| File | What |
|---|---|
| `espn-scoreboard-raw.json` | Week 13 scoreboard. KC @ LAR **live** (start of Q4) — real `situation` shape. BUF @ NE `pre` (Sun 12/6 4:25 PM, CBS). |
| `espn-summary-live-401873096-raw.json` | Summary for the live KC @ LAR game (scoringPlays, drives). |
| `espn-team-buf-raw.json` | `/teams/buf` incl. `nextEvent` (BUF @ NE). |
| `espn-schedule-buf-raw.json` | `/teams/buf/schedule` (season 2026, `byeWeek: 5`). |
| `espn-summary-buf-hou-401872660-raw.json` | Past BUF win @ HOU: real Bills TD, FG, sack-fumble takeaway plays. |
| `espn-summary-ne-buf-401872971-raw.json` | Past BUF loss vs NE. |
| `espn-scoreboard-20261004-loss-raw.json` | Scoreboard in `post` state, NE 29 @ BUF 26. |
| `espn-scoreboard-20261126-win-raw.json` | Scoreboard in `post` state, KC 10 @ BUF 13. |

## Differences from SPEC §3 (mapping changes, contract unchanged)

1. **Scores have two shapes.** Scoreboard: `competitors[].score` is a string (`"14"`).
   Team/schedule: `score` is `{value, displayValue}` or absent before kickoff. Parse both.
2. **Records:** `records[]` holds overall/home/road. Pick `type == "total"` (or `name == "overall"`),
   fall back to `records[0].summary`, then `team.record.items[0].summary` from `/teams/buf`.
   Post-game, the record is the *current* record (includes that game).
3. **Spot** is `situation.possessionText` (e.g. `"LAR 42"`). `downDistanceText` is the long form.
4. **Possession** `situation.possession` is a team **id** string (`"12"`). BUF id = `"2"`.
   Compare to the BUF competitor's `id`, never hard-code only the abbreviation.
5. **`situation` is absent/null** when not live (pre, post, and possibly halftime/breaks).
6. **`lastPlay` has no wallclock** in the scoreboard, but has `team.id`, `start.team.id`, `end.team.id`,
   `type.text`, `scoreValue`.
7. **The summary endpoint is needed for reliable events**:
   `.../summary?event=<id>` → `scoringPlays[]` (`id`, `type.text`, `team.id` = scoring team,
   `scoringType.name` = `touchdown|field-goal|…`) and `drives.current/previous[].plays[]`
   (`id`, `sequenceNumber`, `type.text`, `scoringPlay`, `start.team.id` = offense, `end.team.id` =
   team with the ball after, **`wallclock`** ISO time). `situation` is NOT in the summary.
8. **Play ids** = game id + sequence (`"401872660449"`, `"4018726601885"`); lengths vary, so order by
   `sequenceNumber` (or the numeric suffix after the game id), never by string compare.
9. **PAT is inside the TD play text** ("…TOUCHDOWN. T.Bass extra point is GOOD…"), not a separate play.
10. **Real play type texts seen:** `Passing Touchdown`, `Rushing Touchdown`, `Field Goal Good`,
    `Field Goal Missed`, `Blocked Field Goal`, `Pass Interception Return`,
    `Fumble Recovery (Opponent)`, `Sack Opp Fumble Recovery`, `Fumble Recovery (Own)`, `Kickoff`,
    `Punt`, `End Period`, `End of Half`, `End of Game`, `Timeout`, `Two-minute warning`.
    No safety seen this season: match `/safety/i`.
11. **TV**: scoreboard `competitions[0].broadcasts[].names[]` (`["CBS"]`, `["Prime Video"]`);
    team `nextEvent` uses `broadcasts[].media.shortName`. Shorten `Prime Video` → `PRIME`.
12. **Colors** are hex without `#`. NE: `color 002a5c` (dark), `alternateColor c60c30` → matches the
    SPEC example `C60C30`.
13. **Halftime**: check `status.type.name == "STATUS_HALFTIME"` or `shortDetail` matching `/half/i`.
    Not observed live yet.
14. **Bye week**: the scoreboard simply has no BUF event (teams on bye are in `week.teamsOnBye`).
15. **Stale red zone:** `situation.isRedZone` / `possession` stay as they were until the next possession is logged,
    so they are still "BUF in the red zone" right after a Bills TD / FG. An `Official Timeout` play (start/end team =
    the scoring team) follows nearly every score before the kickoff. Turnover on downs has no play type: it is a
    normal play (`Rush`, `Pass Incompletion`) whose `start.team.id` (offense) differs from `end.team.id`.
