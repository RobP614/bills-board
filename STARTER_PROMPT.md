# Claude Code starter prompt

Open Terminal in this folder (`~/Documents/Bills`), run `claude`, and paste:

---

We're building the Bills Board: a 64×32 LED Buffalo Bills scoreboard I'm giving my mom. Read `CLAUDE.md`
and `docs/SPEC.md` first, then look at the mockups in `assets/mockups/raw/` and the code in `tools/mockups/`.

Today's goal is **setup + Phase 1 (the Cloudflare relay)** only:

1. Initialize git in this folder, add a sensible `.gitignore`, and make the first commit with what's here.
2. Create a **public** GitHub repo called `bills-board` with `gh` and push. (Public so firmware release
   files can be downloaded by the board without a token.) If `gh` isn't installed or logged in, tell me the
   exact commands to run.
3. Scaffold `relay/` as a Cloudflare Worker in TypeScript with wrangler and vitest.
4. Fetch the real ESPN endpoints from SPEC §3 right now and save them as fixtures. Note any field names
   that differ from the SPEC, and update the mapping (not the contract).
5. Implement `GET /bills` per SPEC §4 (stateless events from play IDs, poll schedule, 5 s cache,
   stale fallback, `?mock=` fixtures) plus a stub `GET /firmware/:channel.json`.
6. Write tests that cover every fixture, run them, then run `wrangler dev` and show me the live `/bills` output.
7. Walk me through `wrangler login` and the deploy, and give me the deployed URL.

Before you write code, give me a short plan and the list of fixtures you'll create. When Phase 1 works, stop,
summarize what was built and what you couldn't verify (e.g. live in-game fields if no game is on), and wait
for me before starting Phase 2 (firmware).
