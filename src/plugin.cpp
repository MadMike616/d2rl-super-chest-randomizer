#include <D2RLPlugin/api.h>

#include <windows.h>
#include <bcrypt.h>
#include <intrin.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "native_profile.hpp"
#include "settings.hpp"
#include "default_config.hpp"


namespace {

constexpr D2RL::PluginInfo Info{
    .infoSize = D2RL::PluginInfoSize,
    .abiVersion = D2RL_PLUGIN_ABI_VERSION,
    .id = "super-chest-randomizer",
    .name = "Super Chest Randomizer",
    .version = "1.0.0",
    .author = "MadMike",
    .description = "Offline super chests use configurable private chances for native or individual item quality.",
    .flags = D2RL::PluginFlags::Server | D2RL::PluginFlags::NativeHooks,
};

using OperationFn = int(__fastcall*)(void* operation);
using ChestDropFn = void*(__fastcall*)(void* operation, int quality);
using QualityFn = int(__fastcall*)(void* game, void* source, void* player, int level, int itemId, const void* modifiers);
using ItemLevelFn = int(__fastcall*)(void* source, int fallbackLevel);
using PrivateByteFn = bool(*)(std::uint8_t& value) noexcept;
using D2RL::Mutations::Result;

std::uintptr_t ExeBase{};
OperationFn OriginalOperation{};
ChestDropFn OriginalDrop{};
QualityFn NativeQuality{};
ItemLevelFn ItemLevelForDrop{};
const D2RL::PluginContext* Context{};
std::atomic_bool Active{};
std::atomic_bool RandomFailureReported{};
Settings::LootStyles LootStyles{};

bool SystemRandomByte(std::uint8_t& value) noexcept {
    return BCryptGenRandom(nullptr, &value, sizeof(value), BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
}

// Only the native-double test translation unit substitutes this private input.
PrivateByteFn PrivateByte = SystemRandomByte;

bool ChooseIndividual(bool& individual) noexcept {
    if (LootStyles.individualPercent == 0) { individual = false; return true; }
    if (LootStyles.nativePercent == 0) { individual = true; return true; }
    // Reject the incomplete upper modulo bucket. Accepted bytes cover each
    // percent bucket exactly twice. A bounded provider failure falls back to
    // native, just like BCrypt failure, without ever touching game RNG state.
    for (unsigned attempt = 0; attempt < 32; ++attempt) {
        std::uint8_t value{};
        if (!PrivateByte(value)) return false;
        if (value >= 200) continue;
        individual = static_cast<unsigned>(value % 100) >= LootStyles.nativePercent;
        return true;
    }
    return false;
}

bool LoadSettings() noexcept {
    try {
        const auto* api = Context->GetApi();
        if (!api || !api->ensureConfig || !api->readConfig || !Context->EnsureConfig(SuperChestDefaultConfig)) {
            Context->LogError("Could not access the plugin TOML through the loader configuration API.");
            return false;
        }
        std::uint32_t size{};
        (void)Context->ReadConfig(nullptr, 0, &size);
        if (size < 1 || size > 1'048'577) {
            Context->LogError("Could not determine the plugin TOML size; no chest changes installed.");
            return false;
        }
        std::vector<char> text(size);
        std::uint32_t actual{};
        if (!Context->ReadConfig(text.data(), size, &actual) || actual < 1 || actual > size || text[actual - 1] != '\0') {
            Context->LogError("Could not read a stable plugin TOML; no chest changes installed.");
            return false;
        }
        Settings::LootStyles parsed{};
        std::string error;
        if (!Settings::Parse(std::string_view(text.data(), actual - 1), parsed, error)) {
            error.insert(0, "Invalid loot-style configuration: ");
            Context->LogError(error.c_str());
            return false;
        }
        LootStyles = parsed;
        char message[160]{};
        std::snprintf(message, sizeof(message), "Configured loot styles: native=%u%% individual=%u%% (restart to change).",
                      LootStyles.nativePercent, LootStyles.individualPercent);
        Context->LogInfo(message);
        return true;
    } catch (...) {
        Context->LogError("Could not load loot-style configuration; no chest changes installed.");
        return false;
    }
}

bool ReadBytes(std::uintptr_t address, void* output, std::size_t size) noexcept {
    SIZE_T copied{};
    return address && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address),
                                      output, size, &copied) && copied == size;
}

template<class T>
bool Read(const void* pointer, std::size_t offset, T& value) noexcept {
    return pointer && ReadBytes(reinterpret_cast<std::uintptr_t>(pointer) + offset, &value, sizeof(value));
}

bool Offline(const void* game) noexcept {
    std::uint8_t mode{};
    return Read(game, Native::GameModeOffset, mode) && mode == Native::OfflineGameMode;
}

struct Opening {
    void* operation{};
    void* game{};
    void* object{};
    void* player{};
    std::uint32_t klass{};
    bool eligible{};
    bool decided{};
    bool individual{};
};

thread_local Opening* CurrentOpening{};

struct DropPass {
    Opening* opening{};
    int quality{};
    bool levelResolved{};
    int itemLevel{};
};
thread_local DropPass* CurrentPass{};
class PassScope {
    DropPass* previous_;
public:
    explicit PassScope(DropPass* pass) noexcept : previous_(CurrentPass) { CurrentPass = pass; }
    ~PassScope() { CurrentPass = previous_; }
    PassScope(const PassScope&) = delete;
    PassScope& operator=(const PassScope&) = delete;
};


int QualityForCaller(void* game, void* source, void* player, int level, int itemId,
                     const void* modifiers, const void* caller) {
    auto* pass = CurrentPass;
    const bool individual = Active.load(std::memory_order_acquire) && pass && CurrentOpening
        && pass->opening == CurrentOpening && CurrentOpening->eligible && CurrentOpening->decided
        && CurrentOpening->individual && pass->quality == 0
        && reinterpret_cast<std::uintptr_t>(caller) == ExeBase + Native::QualityReturnRva
        && game == CurrentOpening->game && source == CurrentOpening->object && player == CurrentOpening->player
        && Offline(game);
    if (individual) {
        if (!pass->levelResolved) {
            // The chest TC argument is its 0..2 tier, not the item's level.
            // Use the same source-level helper as native ground-item creation.
            // Keep the TC entry argument intact for existing owners there.
            pass->itemLevel = ItemLevelForDrop(source, 0);
            pass->levelResolved = true;
            if (pass->itemLevel < 1)
                Context->LogWarn("Native chest item level was invalid; preserving the incoming quality-roll level for this pass.");
        }
        if (pass->itemLevel > 0) level = pass->itemLevel;
    }
    return NativeQuality(game, source, player, level, itemId, modifiers);
}

int __fastcall RollChestQuality(void* game, void* source, void* player, int level, int itemId, const void* modifiers) {
    return QualityForCaller(game, source, player, level, itemId, modifiers, _ReturnAddress());
}

// Each operation has its own stack-owned decision. Nested handlers, including
// ineligible ones, hide the outer frame until the original handler returns.
class OpeningScope {
    Opening* previous_;
    PassScope pass_{nullptr};
public:
    explicit OpeningScope(Opening& opening) noexcept : previous_(CurrentOpening) { CurrentOpening = &opening; }
    ~OpeningScope() { CurrentOpening = previous_; }
    OpeningScope(const OpeningScope&) = delete;
    OpeningScope& operator=(const OpeningScope&) = delete;
};

bool Eligible(Opening& opening) noexcept {
    std::uint32_t type{}, mode{}, playerType{}, operationClass{};
    std::uint8_t flags{};
    void* objectGame{};
    void* playerGame{};
    return Active.load(std::memory_order_acquire)
        && Read(opening.operation, 0, opening.game) && Offline(opening.game)
        && Read(opening.operation, 8, opening.object)
        && Read(opening.operation, 16, opening.player)
        && Read(opening.operation, 32, operationClass)
        && Read(opening.object, Native::UnitTypeOffset, type) && type == 2
        && Read(opening.object, Native::UnitClassOffset, opening.klass)
        && opening.klass == operationClass && opening.klass != Native::SparklyChestClass
        && Read(opening.object, Native::UnitModeOffset, mode) && mode == 0
        && Read(opening.object, Native::ChestFlagsOffset, flags) && (flags & 1) != 0
        && Read(opening.object, Native::UnitGameOffset, objectGame) && objectGame == opening.game
        && Read(opening.player, Native::UnitTypeOffset, playerType) && playerType == 0
        && Read(opening.player, Native::UnitGameOffset, playerGame) && playerGame == opening.game;
}

int __fastcall OperateChest(void* operation) {
    Opening opening{.operation = operation};
    opening.eligible = Eligible(opening);
    const OpeningScope scope(opening);
    return OriginalOperation(operation);
}

void* DropForCaller(void* operation, int quality, const void* caller) {
    auto* opening = CurrentOpening;
    const auto returnAddress = reinterpret_cast<std::uintptr_t>(caller);
    void* game{};
    void* object{};
    void* player{};
    DropPass pass{};
    PassScope scope(nullptr);
    // The full operation/helper witnesses establish both callers and the
    // operation layout. All non-chest callers and special class 397 pass through.
    if (Active.load(std::memory_order_acquire) && opening && opening->eligible
        && opening->operation == operation && (quality == 4 || quality == 6)
        && (returnAddress == ExeBase + Native::InitialPassReturnRva
            || returnAddress == ExeBase + Native::RetryPassReturnRva)
        && Read(operation, 0, game) && game == opening->game && Offline(game)
        && Read(operation, 8, object) && object == opening->object
        && Read(operation, 16, player) && player == opening->player) {
        if (!opening->decided) {
            // This happens after the native closed/locked/key checks, when it
            // actually requests the first loot pass. Failure chooses native for
            // the entire opening; retries never request another private byte.
            opening->decided = true;
            if (!ChooseIndividual(opening->individual)
                && !RandomFailureReported.exchange(true, std::memory_order_relaxed)) {
                Context->LogWarn("Private randomness failed; the affected opening keeps native quality.");
            }
        }
        if (opening->individual) quality = 0;
        pass.opening = opening;
        pass.quality = quality;
        CurrentPass = &pass;
    }
    return OriginalDrop(operation, quality);
}

void* __fastcall DropChest(void* operation, int quality) {
    return DropForCaller(operation, quality, _ReturnAddress());
}

bool ValidateNative() noexcept {
    std::array<std::uint8_t, 1431> bytes{};
    const auto check = [&](const auto& witnesses) {
      for (const auto& witness : witnesses) {
        bool matches = witness.size <= bytes.size()
            && ReadBytes(ExeBase + witness.rva, bytes.data(), witness.size);
        std::uint64_t hash = 0xCBF29CE484222325ULL;
        if (matches) {
            for (std::size_t i = 0; i < witness.size; ++i) {
                hash ^= bytes[i];
                hash *= 0x100000001B3ULL;
            }
            matches = hash == witness.hash;
        }
        if (!matches) {
            char message[192]{};
            std::snprintf(message, sizeof(message), "Native validation failed: %s (RVA 0x%llX); no chest changes installed.",
                          witness.name, static_cast<unsigned long long>(witness.rva));
            Context->LogError(message);
            return false;
        }
      }
      return true;
    };
    if (!check(Native::Witnesses)) return false;
    std::uintptr_t predecessor{};
    if (!ReadBytes(ExeBase + Native::ChestSlotRva, &predecessor, sizeof(predecessor))
        || predecessor != ExeBase + Native::ChestOperationRva) {
        Context->LogError("The operation-4 dispatch slot has an unknown predecessor; no chest changes installed.");
        return false;
    }
    return true;
}

} // namespace

extern "C" __declspec(dllexport) const D2RL::PluginInfo* D2RLoaderGetPluginInfo() noexcept {
    return &Info;
}

extern "C" __declspec(dllexport) bool D2RLoaderLoadPlugin(const D2RL::PluginContext* ctx) noexcept {
    if (!D2RL::HasContext(ctx) || !ctx->exeBase) return false;
    Active.store(false, std::memory_order_release);
    Context = ctx;
    ExeBase = ctx->exeBase;
    if (!LoadSettings()) return false;
    const D2RL::MutationService* mutations{};
    if (ctx->QueryService(&mutations) != D2RL::ServiceQueryResult::Success
        || !D2RL::HasMutationServiceField(mutations, D2RL::MutationServiceRequiredSize)
        || !mutations->beginTransaction || !mutations->stageBytePatch || !mutations->stageInlineHook
        || !mutations->commit || !mutations->getInlineHookOriginal || !mutations->cancelTransaction) {
        ctx->LogError("Super Chest Randomizer requires the D2RLoader Mutation Service.");
        return false;
    }
    if (!D2RL::HasMutationServiceField(mutations, D2RL::MutationServiceStageRelayFieldEnd)
        || !mutations->stageRelay || !mutations->stageRel32Patch) {
        ctx->LogError("Individual quality levels require the SDK image relay and relative patch services.");
        return false;
    }
    if (!ValidateNative()) return false;
    OriginalOperation = reinterpret_cast<OperationFn>(ExeBase + Native::ChestOperationRva);
    OriginalDrop = nullptr;
    NativeQuality = reinterpret_cast<QualityFn>(ExeBase + Native::QualitySelectorRva);
    ItemLevelForDrop = reinterpret_cast<ItemLevelFn>(ExeBase + Native::ItemLevelForDropRva);
    RandomFailureReported.store(false, std::memory_order_relaxed);

    D2RL::Mutations::TransactionHandle transaction{};
    if (mutations->beginTransaction(ctx, &transaction) != Result::Success) return false;
    const OperationFn replacement = OperateChest;
    const D2RL::Mutations::BytePatchRequest slot{
        .structSize = D2RL::Mutations::BytePatchRequestSize,
        .rva = Native::ChestSlotRva,
        .expected = &OriginalOperation,
        .expectedSize = sizeof(OriginalOperation),
        .bytes = &replacement,
        .size = sizeof(replacement),
    };
    const D2RL::Mutations::InlineHookRequest helper{
        .structSize = D2RL::Mutations::InlineHookRequestSize,
        .rva = Native::ChestDropHelperRva,
        .expected = Native::ChestDropEntry.data(),
        .expectedSize = static_cast<std::uint32_t>(Native::ChestDropEntry.size()),
        .target = reinterpret_cast<void*>(DropChest),
    };
    D2RL::Mutations::OperationHandle slotOperation{}, helperOperation{};
    if (mutations->stageBytePatch(ctx, transaction, &slot, &slotOperation) != Result::Success
        || mutations->stageInlineHook(ctx, transaction, &helper, &helperOperation) != Result::Success) {
        (void)mutations->cancelTransaction(ctx, transaction);
        ctx->LogError("Could not stage both chest mutations; no chest changes installed.");
        return false;
    }
    const D2RL::Mutations::RelayRequest qualityRelay{
        .structSize = D2RL::Mutations::RelayRequestSize,
        .target = reinterpret_cast<const void*>(RollChestQuality),
    };
    D2RL::Mutations::OperationHandle qualityRelayOperation{}, qualityCallOperation{};
    std::uint64_t qualityRelayRva{};
    if (mutations->stageRelay(ctx, transaction, &qualityRelay, &qualityRelayOperation, &qualityRelayRva) != Result::Success) {
        (void)mutations->cancelTransaction(ctx, transaction);
        ctx->LogError("Could not stage the individual quality-level relay; aborting plugin load.");
        return false;
    }
    const D2RL::Mutations::Rel32PatchRequest qualityCall{
        .structSize = D2RL::Mutations::Rel32PatchRequestSize,
        .rva = Native::QualityCallRva,
        .expected = Native::QualityCall.data(),
        .expectedSize = static_cast<std::uint32_t>(Native::QualityCall.size()),
        .kind = D2RL::Rel32PatchKind::Call,
        .targetRva = qualityRelayRva,
        .size = static_cast<std::uint32_t>(Native::QualityCall.size()),
    };
    if (mutations->stageRel32Patch(ctx, transaction, &qualityCall, &qualityCallOperation) != Result::Success) {
        (void)mutations->cancelTransaction(ctx, transaction);
        ctx->LogError("Could not stage the individual quality-level call; aborting plugin load.");
        return false;
    }
    D2RL::Mutations::CommitResult result{.structSize = D2RL::Mutations::CommitResultSize};
    const auto status = mutations->commit(ctx, transaction, &result);
    if (status != Result::Success || result.result != Result::Success) {
        (void)mutations->cancelTransaction(ctx, transaction);
        ctx->LogError("The chest mutation transaction failed; inspect loader mutation diagnostics.");
        return false;
    }
    void* original{};
    if (mutations->getInlineHookOriginal(ctx, transaction, helperOperation, &original) != Result::Success || !original) {
        // Returning false asks the loader to remove all owned mutations before
        // game initialization. Active remains false throughout failed loading.
        ctx->LogError("The chest hook supplied no original function; aborting plugin load.");
        return false;
    }
    OriginalDrop = reinterpret_cast<ChestDropFn>(original);
    Active.store(true, std::memory_order_release);
    ctx->LogInfo("Super Chest Randomizer armed: offline super chests use the configured private native/individual quality choice.");
    return true;
}

extern "C" __declspec(dllexport) void D2RLoaderUnloadPlugin() noexcept {
    Active.store(false, std::memory_order_release);
    // The loader restores the owned dispatch slot and inline hook.
}
