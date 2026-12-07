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
| `espn-summary-kc-buf-401873082-raw.json` | Summary for that KC @ BUF win (fetched 2026-12-06, post): walk-off FG 04:26:07Z, then `End of Game`. |
| `espn-live-401873105-<hhmmss>-scoreboard.json` / `-summary.json` | **Live** BUF @ NE, 2026-12-06 (local time in the name, EST): 183104 Bills TD just on the scoreboard, 183137 Official Timeout (summary has the TD, no try yet), 183445 try appended + Kickoff, 184604 End Period (scoreboard only). Trimmed: scoreboard = the BUF event only; summary = `header`, `drives`, `scoringPlays`. |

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
9. **PAT is inside the TD play**, never a separate play. Live, ESPN first logs "…TOUCHDOWN." and about 3-4 min later
   (after the Official Timeout) rewrites the same play id's text to "…TOUCHDOWN. T.Bass extra point is GOOD, Center-…"
   (TD wallclock 23:30:22Z, try first seen 23:34:45Z). The play's `pointAfterAttempt` goes from
   `{id 0, "Not Available", value 0}` to `{id 61, "Extra Point Good", value 1}`; two-point tries are
   `{id 15, "Two Point Pass", value 2}` (good) / `value 0` (failed, text "…ATTEMPT FAILS."), good text
   "TWO-POINT CONVERSION ATTEMPT. D.Maye pass to R.Stevenson is complete. ATTEMPT SUCCEEDS.". `scoringPlays[].text`
   uses another format ("Dalton Kincaid 7 Yd pass from Josh Allen (Tyler Bass Kick)"). The play's `wallclock` stays the
   TD's; `modified` (minute precision) moves to the try.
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
16. **Timeout caller:** a `Timeout` play has `team: null` and `start/end.team.id` = the team **with the ball**, not the
    caller ("Timeout #1 by NE at 09:05." carried BUF's id). The caller is only in the text, with ESPN's play-text
    abbreviations (`BUF`, `NE`, but `HST` for HOU, `LA` for LAR). `Official Timeout` = TV timeout ("Official Timeout at 05:16.").
17. **Summary lags the scoreboard** by about a play (~30 s): at 23:31:04Z `situation.lastPlay` was the TD while the
    summary still ended with the play before; at 23:31:37Z lastPlay was the Official Timeout and the summary ended with
    the TD. Compare by sequence (play id suffix) and take the newer.
18. **End of quarter:** when `End Period` ("END QUARTER 3") is lastPlay the status already reads the next quarter at
    15:00 (`period` 4). Summary plays carry `period.number`; the scoreboard lastPlay has no period (use the text).
19. **Between possessions:** right after a TD the scoreboard had `possession` null (then BUF again), `isRedZone` true
    and no `possessionText` / `shortDownDistanceText` until the kickoff was logged.
20. **Game end time (post-game window):** the scoreboard has **no end time** for a finished game (`status` = `STATUS_FINAL`,
    `completed`, clock 0:00; `startDate` = kickoff, no `endDate`; `situation` absent). The summary has it: the last play is
    `End of Game` (period 4, clock 0:00) with the **same wallclock as the final snap** (NE @ BUF 401872971: Rush and End of
    Game both 20:11:48Z; KC @ BUF 401873082: FG and End of Game both 04:26:07Z), and `meta.lastPlayWallClock` /
    `meta.lastUpdatedAt` carry the same time (`meta.firstPlayWallClock` is the opening kickoff). Plays' `modified` is
    unrelated (days later, minute precision). Real game lengths, kickoff to End of Game: 3 h 12 m (401872971), 3 h 06 m (401873082),
    3 h 18 m (BUF @ HOU 401872660, 17:00Z -> 20:18:13Z), so kickoff + 3 h 15 m is a sane last resort (only a few minutes
    off; an overtime game without a summary would lose part of its window).
