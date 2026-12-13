# Hook Inventory — Super Chest Randomizer

## Plugin metadata

| Field | Value |
|---|---|
| Plugin name | Super Chest Randomizer |
| Plugin ID | super-chest-randomizer |
| Release version | 1.0.0 |
| Inventory updated | 2026-12-13 |
| Source revision | v1.0.0 release source |
| D2R build(s) audited | 3.4.95032 / Loader 1.4.1; functional development path live-validated; final Release smoke test pending |
| D2RLoader SDK / Plugin ABI | SDK 0.5.0 at 8d6bf3633554800f0f870d9ae84fc1935ce223a3 / ABI 5 |
| Audit status | Complete |

## Scope and method

Reviewed all source, configuration/build metadata and fifteen native spans in src/native_profile.hpp. Four discrete sites share one SDK Mutation Service transaction. The 39 Release regression groups cover configuration/RNG/native-level behavior, exact caller and scope gates, real-profile admission and transaction failures. Source-owned interception is completely inventoried; final Release smoke testing is tracked separately in TESTING.md. Temporary observation code and its CALL/relay have been removed from release source.

## Hook sites

| Site ID | Type | Target | Address / identifier | Operation | Guard / validation | Source reference | Notes |
|---|---|---|---|---|---|---|---|
| H-01 | shared slot | Object operation-4 handler pointer | RVA 0x23A51E0 | Wraps one native opening with a stack-owned thread-local decision scope | Exact predecessor exeBase + 0x58E2F0; complete handler/helper hashes, dispatch windows, layout getters and offline mode reader; runtime special flag, class, neutral mode, source/player/game checks | src/plugin.cpp — OperateChest, Eligible, D2RLoaderLoadPlugin; src/native_profile.hpp | Native operation runs once; nested scopes restore parent; original handler/dispatcher bytes unchanged |
| H-02 | Inline | Chest treasure-class pass helper | RVA 0x5930B0 | Uses one private configured-percentage choice per opening; forwards native quality or zero and scopes native level substitution | Full 699-byte body plus 18 complete entry bytes; exact initial/retry callers, scoped operation/game/source/player, native quality 4/6; original trampoline required | src/plugin.cpp — DropChest, DropForCaller, ChooseIndividual, D2RLoaderLoadPlugin; src/native_profile.hpp | Retains locked passes/retries and result; no loot seed writes |
| H-05 | CALL | TC per-item quality selector call | RVA 0x440FD9 | Substitutes the native creation level only for scoped individual chest quality rolls; forwards selector once | Exact five CALL bytes and guarded quality branch/selector/source-level helper/creation window/player forwarding; return 0x440FDE, eligible individual opening/pass with quality zero, same source/player/game and offline state | src/plugin.cpp — RollChestQuality, QualityForCaller, D2RLoaderLoadPlugin; src/native_profile.hpp | Other callers unchanged; no TC entry argument, MF, quality-modifier or RNG changes |
| H-06 | other | SDK image relay for quality CALL | Dynamic: MutationService::stageRelay for RollChestQuality | Allocates a 16-byte in-image jump relay to the quality wrapper | SDK validates relay ownership/range and executable target; same transaction as H-05 | src/plugin.cpp — D2RLoaderLoadPlugin | SDK owns relay lifecycle; no OS/input hook |

## Known collision overlaps

None identified in the current inventory; this is not a compatibility guarantee.

| Other plugin | Shared target | Relationship | Evidence / notes |
|---|---|---|---|
| Collector Statues | Object dispatch and chest opening | Distinct interception sites | Its current src/statue_drops.cpp forwards the selected operation-4 handler; owns dispatcher call spans 0x5938D3 / 0x592CBF, unchanged here |
| Drop Logger | Object dispatch and treasure-class call chain | Distinct interception sites | Its source owns 0x593630 and 0x444680; entry witnesses and TC-to-item return 0x4410CC remain unchanged |
| Random Treasure Drop | DropTreasureClass RVA 0x4404F0 | Existing entry hook; distinct bytes | TC entry, immediate caller and all ten inputs remain unchanged, including tier argument six used by bonus creation; only downstream quality-selector argument four is substituted |
| Rack Randomizer | Native loot generation | Distinct shared slots | Its source replaces armor/weapon picker pointers, not the operation-4 pointer, chest helper or quality CALL |

## Audit notes

The four functional sites and fifteen base contracts retain their development-tested addresses/bytes. Former H-03/H-04 were temporary observation sites and are absent from this release. No direct source-audited owner of CALL 0x440FD9 was identified; foreign modifications inside guarded bodies, including MF patches, prevent admission. Code capture evidence is documented in NATIVE_CONTRACT.md. Binary-only/unavailable plugins, other builds, multiplayer and Wine/Proton/CrossOver remain unverified. Unknown native bytes or occupied required sites decline loading. No OS message/input hooks, native RNG hooks, item-data or game-file writes are installed.
