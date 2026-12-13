# Release 1.0.0 verification

Author: MadMike. Reviewed 2026-12-13 against PluginSDK 0.5.0 / ABI 5 and the documented D2R 3.4.95032 / Loader 1.4.1 capture.

## Automated checks

The Release build uses MSVC x64, C++20, `/O2 /DNDEBUG /MD`, warnings as errors, and generated defaults outside source. The 39 native-double regression groups cover configuration/IHT preservation, every configured integer percentage, unbiased sampling and bounded failure, nested/thread-local opening/pass scopes, native dynamic item levels, unchanged selector player/base/modifiers, foreign/offline admission, real capture contracts and all four transaction-stage failures. The synthetic image is nonexecutable; tests never execute captured game code or start the game.

FileVersion/ProductVersion and loader metadata are 1.0.0, author MadMike, ABI 5. Release inspection verifies the three loader exports, embedded default TOML, release flags and absence of temporary per-opening/item logging or observer code. The fifteen base witnesses and four functional interception targets retain their development-tested contracts. SHA-256 values accompany release assets.

Optimization review retained per-pass native level caching and the 0%/100% RNG bypass. Removing temporary observation eliminates per-item logging/MF snapshots, the TC wrapper and two mutation sites. No additional algorithm changes were warranted; they would add risk without an established benefit.

## User-run development validation

The final functional development candidate completed 63 offline LK openings, including both styles. All 234 individual selector calls used the native creation level 80 and followed a change in player Magic Find without a native override. Captured final items included Normal, Superior, Magic, Rare and Unique qualities; all opening captures were complete with no unknown items or warnings/errors. These observations establish the level/MF behavior, not long-run rarity or rune probabilities.

## Final Release smoke test

Status: **passed 2026-12-13**. The user confirmed a fresh D2RLoader restart, offline LK chest drops and leave/rejoin with the normal Release binary. The fresh log reports configured 50/50 styles and successful activation, with no temporary test messages, warnings or errors.

The developer must not launch D2RLoader or the game. The user launches the testing mod through D2RLoader, verifies successful plugin activation and configured percentages, and opens known offline LK super chests over several games. Confirm individual mixtures still occur, ordinary chests/racks/monster drops behave normally, and leaving/rejoining is stable. No per-opening or per-item test messages should appear in the Release log.

For isolated style checks, use 0/100 and 100/0 in the testing TOML with a restart between changes, then restore the desired split and synchronize the corresponding IHT saved copy. Absence of a Unique/Set in a short test is inconclusive. Failed native admission must be investigated without bypassing guards. Offline rejection is covered by regression tests; do not connect online solely to test it.

Public release preparation requires removing temporary diagnostics and their observer, then repeating a feature smoke test with the normal Release binary.
