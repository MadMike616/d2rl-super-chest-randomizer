# Super Chest Randomizer

Version **1.0.0**. A D2RLoader plugin by **MadMike** that gives offline super chests a configurable chance to roll each item's quality individually.

## Loot styles

Each eligible opening makes one private choice (50/50 by default):

- **Native:** retain the chest's shared 95% Magic / 5% Rare quality choice.
- **Individual:** use the game's per-item quality calculation. Eligible items can be inferior, normal, superior, Magic, Rare, Set or Unique. Rolls use the native item-creation level and the opening player's Magic Find, with native diminishing returns, restrictions and failed-quality handling.

The chosen style lasts through all initial passes and retries, including locked chests. Eligible chests use operation 4 and the verified per-instance special flag, including non-sparkly Lower Kurast super chests and equivalent chests elsewhere. Ordinary chests and sparkly ConsolationChest class 397 retain native behavior. The plugin operates offline only.

Native treasure classes, player-count/NoDrop calculations and item creation remain in control. Changing quality can affect native retries, total drops and rune frequencies; vanilla super-chest pattern statistics are not preserved. Magic Find affects native Magic/Rare/Set/Unique checks, not Superior/Normal checks or rune quality.

The style choice uses Windows `BCryptGenRandom`, with unbiased sampling and native-style fallback on failure. It does not advance or replace the game's loot RNG. Item selection and quality rolls continue using native seeds; this plugin does not promise a fresh independent loot seed for every item. No opening history is saved.

## Requirements

- Windows x64 and **D2RLoader 1.4.1-beta**, **PluginSDK 0.5.0 / Plugin ABI 5**.
- Audited and tested with D2R **3.4.95032**. Other builds must satisfy all native byte/layout checks; there is no explicit version-name gate.
- Offline play. Multiplayer and Wine/Proton/CrossOver are unverified.

Unknown native bytes, layouts or required hook owners decline loading. Plugins changing the guarded chest/quality routines may conflict. Rack Randomizer remains independent. See [HOOK_INVENTORY.md](HOOK_INVENTORY.md) for audited targets and compatibility limits.

## Installation

1. Close the game and D2RLoader.
2. Download the Release asset from [Releases](https://github.com/MadMike616/d2rl-super-chest-randomizer/releases/latest).
3. Extract the archive into the intended mod folder so the DLL is at `d2rloader/plugins/d2rl-super-chest-randomizer.dll`. Alternatively, place the standalone DLL at that path.
4. Launch through D2RLoader. On first load, the loader creates `d2rloader/config/super-chest-randomizer.toml` from embedded defaults if absent.

Existing configuration files are never rewritten by the plugin. No loose game data files or character saves receive plugin-owned writes. Items obtained in normal play are saved by the game as usual. Remove the DLL with the host closed to uninstall; the configuration may be retained.

## Configuration

Edit the active mod's TOML, then restart D2RLoader:

```toml
[loot_styles]
native_percent = 50
individual_percent = 50

[iht]
exclude = false
```

Both percentages must be whole numbers in 0..100 and total **100**. A 25/75 split gives individual style a 75% chance; 100/0 selects native only, and 0/100 selects individual only. Invalid settings decline loading before hooks are installed. A legacy configuration without `[loot_styles]` retains 50/50 defaults. The startup log reports the loaded percentages and successful activation.

`[iht]` is I Hate TOMLs metadata; either exclusion boolean is accepted and does not enable or disable this plugin. Keep IHT's saved TOML synchronized if you edit an active configuration manually.

## Build and verification

Use MSVC x64, Windows SDK and CMake 3.29 or newer from the Visual Studio x64 Developer Command Prompt. Use official PluginSDK 0.5.0, pinned to commit `8d6bf3633554800f0f870d9ae84fc1935ce223a3`:

```cmd
cmake -S . -B ../build-super-chest-randomizer -G "NMake Makefiles" -DCMAKE_BUILD_TYPE=Release -DD2RL_SDK_ROOT="<path-to-official-PluginSDK>" -DSCR_BUILD_TESTS=ON
cmake --build ../build-super-chest-randomizer
ctest --test-dir ../build-super-chest-randomizer --output-on-failure
```

Default configuration is embedded from the source template; generated headers stay in the build directory. Release packages omit the generated default TOML. Dependencies and licenses are listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

The 39 regression groups execute production callbacks with native doubles. The test executable optionally accepts a reviewed host `.text` capture for synthetic-image admission and transaction-failure checks; captured native code is never executed. See [NATIVE_CONTRACT.md](NATIVE_CONTRACT.md) and [TESTING.md](TESTING.md). Public builds contain no per-opening/item diagnostic logging or diagnostic TC observer.

If you redistribute this plugin or a modified version, credit to **MadMike** in your README or release description is appreciated. This credit is optional under the MIT License and is not an additional license condition. MIT's copyright and license notice requirements still apply.

## Changelog

See [CHANGELOG.md](CHANGELOG.md) for release history.
