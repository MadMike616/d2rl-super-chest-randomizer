# Native contract

Release 1.0.0, audited 2026-12-13. Author: MadMike. Runtime byte/layout checks are mandatory; no build-name comparison is used.

## Evidence and admission

The read-only D2R 3.4.95032 / Loader 1.4.1 code capture has `.text` SHA-256 `7a7a887eb7f49d0731030a94963d27d6a8da2043232efeb9e584866cd7ce53ba`. `src/native_profile.hpp` records fifteen FNV-1a contracts. All required bodies/spans and the operation-slot predecessor must match before staging any mutation. The capture itself is not distributed.

Development validation covered 63 complete offline LK openings: 35 native and 28 individual. All 234 observed individual quality rolls used native creation level 80, tracked changes to the opening player's MF and reported no native MF override. Actual results included mixed qualities, Rare and Unique items. Temporary observation code and its two interception sites have been removed from release source. This evidence validates the functional development path; final Release smoke-test status is recorded in TESTING.md.

## Operation scope

The object dispatcher selects its handler from the operation table at RVA `0x23A51C0`. Selection spans `0x59386A` (45 bytes) and alternate `0x592C54` (47 bytes) are guarded. Operation 4's slot is `0x23A51E0`; its required predecessor is `exeBase + 0x58E2F0`.

The handler ABI is `int operation(void* operation)`. The operation fields are game +0, object +8, player +16 and class ID +32. Unit type/class are +0/+4, mode +0xC, special chest flags +0xC8 and unit game +0xD8. The game-mode reader uses game +0x101; the audited offline value is 3. Native operation/helper bodies, getters and identity reader validate these contracts.

The wrapper calls the native operation once with a stack-owned thread-local frame. Eligibility requires offline mode, neutral object mode, type 2, matching operation/object class, special flag bit 1, class other than 397, matching source/game and a type-zero player in that game. Nested handlers, including ineligible handlers, hide the parent opening/pass and restore it on return or stack unwinding. Nothing persists across openings or games.

## Private style choice and configuration

The chest helper at `0x5930B0` has ABI `void* drop(void* operation, int quality)`. Its full 699-byte body and first 18 complete instruction bytes are guarded. Initial super-chest calls return to `0x58E78E`; retry calls return to `0x58E7BE`. Runtime checks require those callers, the scoped operation/game/source/player, offline mode and native requested quality 4 or 6.

The first qualified helper call occurs after already-open/key checks. It chooses the style once using startup TOML percentages. Private BCrypt bytes 0..199 supply two equal samples of every percent bucket; 200..255 are rejected. A bucket below native_percent chooses native. Sampling is bounded at 32 attempts; entropy failure/exhaustion retains native style for the whole opening. Configured 0%/100% needs no draw. No game seed is read or written for this choice. Retries never choose again.

The SDK ensures embedded defaults only if absent, then reads existing TOML. Vendored MIT toml++ 3.4.0 validates integer percentages 0..100 totalling 100. Missing loot_styles means legacy 50/50; malformed settings or read failures decline loading before mutation. Unrelated sections and both IHT exclusion values are accepted. Runtime never rewrites an existing configuration. The resource and generated header derive from one source template; generated output stays outside source.

Native style forwards the requested quality. Individual style forwards zero. Every other chest-helper argument and result remains native.

## Per-item quality and level

The helper passes quality to DropTreasureClass at `0x4404F0`. The branch at `0x440F77` honors explicit Unique/Set entries; otherwise nonzero quality bypasses the selector and zero calls `0x4421B0`. Its ItemRatio/type constraints, treasure quality modifiers, native source RNG and creation/fallback handling remain in use.

The chest helper computes EBX as a TC tier 0..2 and passes it as TC argument six. TC forwards that argument as R9D at CALL `0x440FD9` (return `0x440FDE`). The selector uses it in level minus base qlvl at `0x442317`. Removing forced quality alone would therefore supply an incorrect quality-roll level.

The CALL replacement through an SDK image relay changes only selector argument four for qualified individual chest passes. It requires the exact return address, active eligible/decided individual opening, matching pass quality zero, same game/source/player and offline state. Native helper `0x43E8A0(source, 0)` supplies the item level once per pass. Ground-item creation calls that same helper at `0x4447F9`, storing EAX in its creation descriptor. The helper resolves object room/area, game difficulty and expansion state through native area-level lookup `0x508F80`; it has a lower clamp of one and no upper-99 clamp. No area level is hardcoded. An invalid result retains the incoming level with a warning.

All other selector arguments, including the actual player, base ID and treasure quality modifiers, pass through once; the selector result is unchanged. Unqualified calls are forwarded unchanged. The TC entry's argument six remains its original tier, preserving existing entry owners' separate bonus-item behavior. Three witnesses cover the 187-byte source-level helper, 123-byte creation argument/call/store window and 69-byte TC source/player forwarding span. Existing helper/branch witnesses include the tier setup and quality CALL.

## Magic Find

The opening player at operation +16 enters TC as R8, is saved at `[rbp-0x80]` at `0x44055B`, and is passed as selector R8 at `0x440FBC`. The selector validates type and consults native MF override getter `0x427AA0`; without an override it reads stat 80, layer zero, through `0x2F5C60`. Its optional minion-owner addition at `0x4A53C0` returns null for a type-zero player.

The native selector retains unique/set/rare diminishing-return constants 250/500/600 and direct Magic MF handling. Superior and Normal checks do not apply MF. Release code neither replaces this formula nor separately queries MF. Native restrictions/fallbacks can change a requested quality during creation.

## Native retry behavior

The super-chest flag, skip-gate exemption, locked initial-pass count and native retry logic remain intact. Each pass returns its first generated item; the handler tests that item for qualifying magic-or-better quality and can run up to ten extra passes. Lower individual qualities can increase retries and alter total item/rune outcomes. No claim of unchanged vanilla pattern balance is made.

## Mutation ownership and lifecycle

Four operations share one SDK Mutation Service transaction: operation pointer replacement, helper inline hook, selector CALL and 16-byte SDK image relay. Required service sizes/fields and all used functions are checked. Staging failures cancel; failed commits request cleanup. The original helper trampoline is obtained after commit and before Active is published. Loading runs before game initialization. Missing originals abort loading and ask the loader to restore owned mutations. Unload disables overrides; the loader restores the owned slot/hook/CALL. Relay storage remains SDK-managed and unreachable after restoration.

## Collision preflight

Rack Randomizer uses different armor/weapon selector slots. Random Treasure Drop owns TC entry `0x4404F0`; this plugin leaves that entry, its immediate caller and all ten TC inputs unchanged. Collector Statues owns separate dispatcher calls `0x5938D3` / `0x592CBF` and forwards the selected operation-4 handler. Drop Logger owns dispatcher `0x593630` and item helper `0x444680`; their guarded entry bytes and TC-to-item return `0x4410CC` remain unchanged.

No source-audited direct owner of CALL `0x440FD9` was identified. A foreign change within a guarded body, including a quality/MF patch, prevents admission. Binary-only/unavailable sources remain unknown. Other builds, multiplayer and Wine/Proton/CrossOver are unverified.
