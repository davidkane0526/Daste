# Alpha 107 — cancellable history search and 100k history scale

## Changes
- LatestQuery supplies an atomic cancellation flag to its single active job. A newer generation cancels active work and replaces the one pending request; stop cancels and joins. Stale completions remain suppressed.
- HistoryReader registers SQLite's progress handler every 1,000 VM instructions and checks cancellation between result rows and before thumbnail decoding. Its connection remains read-only and does not modify Ditto's schema.
- Empty/default browse short-circuits literal substring matching instead of evaluating instr(text, '') for every row. Non-empty literal substring and advanced-search behavior are retained.
- Both the integrated Daste history panel and standalone HistoryProbe use the cancellation-aware worker contract.
- A 100,000-row SQLite fixture checks browse, literal substring search, descending order, three pages, no-match behavior, SQLite interruption and reuse of the same reader after cancellation. It prints elapsed times without a machine-dependent pass threshold.

## CI findings
The first Windows attempt (run 47828196871) caught two call sites and the unit fixture still using the old one-argument worker callback. Those missed files were not included in the first aggregate commit tree. The follow-up restores the two call-site updates and cancellation-specific unit coverage. Do not treat the initial failed run as a successful validation.

## Validation
Windows Actions run 47829029684 completed successfully. Native CTest: 44/44 passed; `history_reader_scale` passed in 2.70 s total fixture time. Upstream and integrated Daste Release x64 builds passed. The integrated UI run passed startup, live literal/advanced search, Unicode and rich-text preview, actual Pinboards, hotkey/paste, and hidden capture/reopen checks. The scale timing includes all fixture operations and is not a single-query measurement.

## Limits
- Arbitrary substring search still scans candidate text; this is not a full-text index. The 100k fixture is a baseline for evaluating an optional sidecar FTS/trigram index without changing the user's Ditto database.
- Cancellation is cooperative. SQLite checks the progress handler during VM execution; thumbnail decode and OS icon lookup are checked between calls.
- No schema migration, database writes, new dependencies, workflow changes, branches or release tags.
- User's actual 10k/100k DB P95 and physical Windows performance remain to be verified.
