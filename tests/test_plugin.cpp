// Executes the production callbacks with native doubles. No game is launched.
#include "../src/plugin.cpp"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

unsigned Cases{};
unsigned RandomCalls{}, OperationCalls{}, DropCalls{};
std::uint8_t NextByte{};
std::vector<std::uint8_t> RandomInput;
bool FailRandom{};
std::vector<std::pair<void*, int>> Drops;
std::vector<std::string> Messages;
std::function<int(void*)> NativeBody;
std::function<void*(void*, int)> DropBody;
std::function<int(void*, void*, void*, int, int, const void*)> QualityBody;
unsigned QualityCalls{}, LevelCalls{};
int SourceLevel{80};
void* const NativeItem = reinterpret_cast<void*>(0x12345678);
D2RL::PluginApi TestApi{};
D2RL::PluginContext TestContext{};
std::string ConfigText = SuperChestDefaultConfig;
bool ConfigExists{true}, FailEnsure{}, FailRead{};

void Check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

int __fastcall QualityDouble(void* game, void* source, void* player, int level, int itemId, const void* modifiers) {
    ++QualityCalls;
    return QualityBody(game, source, player, level, itemId, modifiers);
}
int __fastcall ItemLevelDouble(void* source, int fallbackLevel) {
    ++LevelCalls;
    std::uint32_t type{};
    Check(Read(source, 0, type) && type == 2 && fallbackLevel == 0, "wrong item-level source or fallback");
    return SourceLevel;
}

template<class Fn>
void Case(const char* name, Fn body) {
    body();
    ++Cases;
    std::cout << "PASS " << name << '\n';
}

void __cdecl Log(const D2RL::PluginContext*, const char* message) noexcept {
    Messages.emplace_back(message);
}

bool RandomDouble(std::uint8_t& value) noexcept {
    ++RandomCalls;
    value = RandomCalls <= RandomInput.size() ? RandomInput[RandomCalls - 1] : NextByte;
    return !FailRandom;
}

void* __fastcall NativeDrop(void* operation, int quality) {
    ++DropCalls;
    Drops.emplace_back(operation, quality);
    if (DropBody) return DropBody(operation, quality);
    return NativeItem;
}

int __fastcall NativeOperation(void* operation) {
    ++OperationCalls;
    return NativeBody(operation);
}

template<std::size_t N, class T>
void Put(std::array<std::uint8_t, N>& bytes, std::size_t offset, const T& value) {
    Check(offset + sizeof(value) <= N, "fixture write exceeds buffer");
    std::memcpy(bytes.data() + offset, &value, sizeof(value));
}

struct Fixture {
    std::array<std::uint8_t, 0x200> game{};
    std::array<std::uint8_t, 0xE0> object{}, player{};
    std::array<std::uint8_t, 40> operation{};
    Fixture() {
        Put(game, Native::GameModeOffset, std::uint8_t{3});
        Put(object, 0, std::uint32_t{2});
        Put(object, 4, std::uint32_t{181});
        Put(object, Native::ChestFlagsOffset, std::uint8_t{1});
        Put(object, Native::UnitGameOffset, game.data());
        Put(player, Native::UnitGameOffset, game.data());
        Put(operation, 0, game.data());
        Put(operation, 8, object.data());
        Put(operation, 16, player.data());
        Put(operation, 32, std::uint32_t{181});
    }
    Fixture(const Fixture&) = delete;
    Fixture& operator=(const Fixture&) = delete;
    void* op() { return operation.data(); }
};

void ResetBehavior() {
    ExeBase = 0x140000000ULL;
    Context = &TestContext;
    OriginalOperation = NativeOperation;
    OriginalDrop = NativeDrop;
    NativeQuality = QualityDouble;
    ItemLevelForDrop = ItemLevelDouble;
    QualityBody = {};
    QualityCalls = LevelCalls = 0;
    SourceLevel = 80;
    PrivateByte = RandomDouble;
    Active.store(true);
    RandomFailureReported.store(false);
    CurrentOpening = nullptr;
    CurrentPass = nullptr;
    DropBody = {};
    RandomCalls = OperationCalls = DropCalls = 0;
    NextByte = 75;
    RandomInput.clear();
    LootStyles = {};
    FailRandom = false;
    Drops.clear();
    Messages.clear();
}

void* Pass(void* operation, int quality = 4, bool retry = false) {
    return DropForCaller(operation, quality, reinterpret_cast<void*>(ExeBase
        + (retry ? Native::RetryPassReturnRva : Native::InitialPassReturnRva)));
}

void BehaviorTests() {
    Case("native mode preserves rare quality, arguments and return values", [] {
        ResetBehavior(); Fixture f; NextByte = 0;
        NativeBody = [](void* operation) {
            Check(Pass(operation, 6) == NativeItem, "item return changed");
            Check(Pass(operation, 6) == NativeItem, "second item return changed");
            return 29;
        };
        Check(OperateChest(f.op()) == 29, "operation result changed");
        Check(OperationCalls == 1 && DropCalls == 2 && RandomCalls == 1, "native forwarding count");
        Check(Drops[0] == std::pair{f.op(), 6} && Drops[1] == Drops[0], "native rare quality changed");
        Check(CurrentOpening == nullptr, "opening frame leaked");
    });
    Case("individual mode persists through locked passes and ten retries", [] {
        ResetBehavior(); Fixture f;
        const auto game = f.game;
        const auto object = f.object;
        const auto player = f.player;
        const auto operation = f.operation;
        NativeBody = [](void* op) {
            for (int i = 0; i < 12; ++i) Check(Pass(op, 4, i >= 2) == NativeItem, "item return changed");
            return 1;
        };
        Check(OperateChest(f.op()) == 1, "operation result changed");
        Check(RandomCalls == 1 && DropCalls == 12 && OperationCalls == 1, "opening rerolled or added passes");
        for (const auto& drop : Drops) Check(drop.first == f.op() && drop.second == 0, "individual quality not retained");
        Check(f.game == game && f.object == object && f.player == player && f.operation == operation,
              "plugin changed native data or seed storage");
    });
    Case("blocked or empty native operation consumes no private randomness", [] {
        ResetBehavior(); Fixture f;
        NativeBody = [](void*) { return 0; };
        Check(OperateChest(f.op()) == 0 && RandomCalls == 0 && DropCalls == 0, "blocked opening chose mode");
    });
    Case("all 200 accepted private bytes split exactly 100 native and 100 individual", [] {
        ResetBehavior(); Fixture f; unsigned native{}, individual{};
        NativeBody = [](void* op) { Pass(op); return 1; };
        for (unsigned i = 0; i < 200; ++i) {
            NextByte = static_cast<std::uint8_t>(i);
            OperateChest(f.op());
            if (Drops.back().second == 0) ++individual;
            else if (Drops.back().second == 4) ++native;
            else Check(false, "unexpected quality");
        }
        Check(native == 100 && individual == 100 && RandomCalls == 200, "biased choice or retained prior opening");
    });
    Case("randomness failure retains native mode without retrying randomness", [] {
        ResetBehavior(); Fixture f; FailRandom = true;
        NativeBody = [](void* op) { Pass(op, 6); Pass(op, 6, true); return 1; };
        OperateChest(f.op()); OperateChest(f.op());
        Check(RandomCalls == 2, "random failure retried within an opening");
        for (const auto& drop : Drops) Check(drop.second == 6, "random failure changed quality");
        unsigned warnings{};
        for (const auto& message : Messages) if (message.find("randomness failed") != std::string::npos) ++warnings;
        Check(warnings == 1, "randomness warning not bounded");
    });
    Case("ordinary, sparkly, opened, online and invalid identities pass through", [] {
        for (unsigned variation = 0; variation < 11; ++variation) {
            ResetBehavior(); Fixture f;
            switch (variation) {
            case 0: Put(f.object, Native::ChestFlagsOffset, std::uint8_t{0}); break;
            case 1: Put(f.object, 4, std::uint32_t{397}); Put(f.operation, 32, std::uint32_t{397}); break;
            case 2: Put(f.object, Native::UnitModeOffset, std::uint32_t{2}); break;
            case 3: Put(f.game, Native::GameModeOffset, std::uint8_t{1}); break;
            case 4: Put(f.game, Native::GameModeOffset, std::uint8_t{2}); break;
            case 5: Put(f.object, 0, std::uint32_t{1}); break;
            case 6: Put(f.operation, 32, std::uint32_t{183}); break;
            case 7: Put(f.object, Native::UnitGameOffset, static_cast<void*>(nullptr)); break;
            case 8: Put(f.player, 0, std::uint32_t{1}); break;
            case 9: Put(f.player, Native::UnitGameOffset, static_cast<void*>(nullptr)); break;
            case 10: Put(f.operation, 8, reinterpret_cast<void*>(1)); break;
            }
            NativeBody = [](void* op) { Pass(op, 4); return 1; };
            OperateChest(f.op());
            Check(RandomCalls == 0 && Drops.size() == 1 && Drops[0].second == 4, "ineligible opening changed");
        }
    });
    Case("foreign caller, foreign operation and non-native quality cannot select a mode", [] {
        ResetBehavior(); Fixture f, other;
        NativeBody = [&](void* op) {
            DropForCaller(op, 4, reinterpret_cast<void*>(ExeBase + 0x1234));
            Pass(other.op(), 4);
            Pass(op, 7);
            return 1;
        };
        OperateChest(f.op());
        Check(RandomCalls == 0 && Drops[0].second == 4 && Drops[1].second == 4 && Drops[2].second == 7,
              "foreign call inherited quality override");
    });
    Case("game and player changes during operation prevent the override", [] {
        for (int variation = 0; variation < 3; ++variation) {
            ResetBehavior(); Fixture f;
            NativeBody = [&](void* op) {
                if (variation == 0) Put(f.operation, 16, static_cast<void*>(nullptr));
                if (variation == 1) Put(f.operation, 0, static_cast<void*>(nullptr));
                if (variation == 2) Put(f.game, Native::GameModeOffset, std::uint8_t{2});
                Pass(op); return 1;
            };
            OperateChest(f.op());
            Check(RandomCalls == 0 && Drops[0].second == 4, "stale operation changed quality");
        }
    });
    Case("nested eligible openings keep independent decisions and restore parent", [] {
        ResetBehavior(); Fixture parent, child;
        NativeBody = [&](void* op) {
            if (op == parent.op()) {
                NextByte = 75; Pass(op);
                NextByte = 0; OperateChest(child.op());
                Pass(op, 4, true);
            } else Pass(op, 6);
            return 1;
        };
        OperateChest(parent.op());
        Check(RandomCalls == 2 && Drops.size() == 3, "nested choice count");
        Check(Drops[0].second == 0 && Drops[1].second == 6 && Drops[2].second == 0, "nested scope contaminated parent");
        Check(CurrentOpening == nullptr, "nested frame leaked");
    });
    Case("nested ineligible opening hides the parent decision", [] {
        ResetBehavior(); Fixture parent, child;
        Put(child.object, Native::ChestFlagsOffset, std::uint8_t{0});
        NativeBody = [&](void* op) {
            Pass(op);
            if (op == parent.op()) { OperateChest(child.op()); Pass(op, 4, true); }
            return 1;
        };
        OperateChest(parent.op());
        Check(RandomCalls == 1 && Drops[0].second == 0 && Drops[1].second == 4 && Drops[2].second == 0,
              "ineligible nested operation inherited parent mode");
    });
    Case("opening scope is thread local and unwinds on exceptions", [] {
        ResetBehavior(); Opening parent{}, child{}; bool isolated{};
        {
            OpeningScope scope(parent);
            std::thread worker([&] {
                isolated = CurrentOpening == nullptr;
                { OpeningScope nested(child); isolated = isolated && CurrentOpening == &child; }
                isolated = isolated && CurrentOpening == nullptr;
            });
            worker.join();
            Check(isolated && CurrentOpening == &parent, "cross-thread opening leakage");
        }
        Fixture f;
        NativeBody = [](void*) -> int { throw std::runtime_error("native double"); };
        try { OperateChest(f.op()); } catch (const std::runtime_error&) {}
        Check(CurrentOpening == nullptr, "exception leaked opening scope");
    });
    Case("unloaded plugin forwards without private randomness", [] {
        ResetBehavior(); Fixture f;
        NativeBody = [](void* op) { Pass(op); return 1; };
        D2RLoaderUnloadPlugin();
        OperateChest(f.op());
        Check(!Active.load() && RandomCalls == 0 && Drops[0].second == 4, "unload did not stop overrides");
    });
}

void ConfigurationTests() {
    Case("TOML accepts configured percentages and preserves both IHT exclusion choices", [] {
        for (const auto* exclude : {"true", "false"}) {
            Settings::LootStyles parsed{}; std::string error;
            const auto text = std::string("[loot_styles]\nnative_percent = 70\nindividual_percent = 30\n[iht]\nexclude = ")
                + exclude + "\n[unrelated]\ntext = 'keep this'\n";
            Check(Settings::Parse(text, parsed, error) && parsed.nativePercent == 70 && parsed.individualPercent == 30,
                  "valid config or IHT choice rejected");
        }
    });
    Case("legacy metadata-only configuration defaults to 50/50", [] {
        Settings::LootStyles parsed{1, 99}; std::string error;
        Check(Settings::Parse("[iht]\nexclude = true\n", parsed, error)
              && parsed.nativePercent == 50 && parsed.individualPercent == 50, "legacy defaults changed");
    });
    Case("invalid percentages and malformed TOML are rejected without changing settings", [] {
        for (const auto* text : {
            "[loot_styles]\nnative_percent=60\nindividual_percent=60\n",
            "[loot_styles]\nnative_percent=-1\nindividual_percent=101\n",
            "[loot_styles]\nnative_percent=0\nindividual_percent=101\n",
            "[loot_styles]\nnative_percent=50.0\nindividual_percent=50\n",
            "[loot_styles]\nnative_percent=true\nindividual_percent=50\n",
            "[loot_styles]\nnative_percent='50'\nindividual_percent=50\n",
            "[loot_styles]\nindividual_percent=50\n",
            "loot_styles=5\n", "[loot_styles\n"}) {
            Settings::LootStyles parsed{20, 80}; std::string error;
            Check(!Settings::Parse(text, parsed, error) && !error.empty()
                  && parsed.nativePercent == 20 && parsed.individualPercent == 80, "invalid config changed settings");
        }
    });
    Case("every integer percentage has an exact unbiased accepted bucket distribution", [] {
        for (unsigned native = 0; native <= 100; ++native) {
            ResetBehavior(); LootStyles = {native, 100 - native}; unsigned nativeCount{}, individualCount{};
            for (unsigned byte = 0; byte < 200; ++byte) {
                NextByte = static_cast<std::uint8_t>(byte); bool individual{};
                Check(ChooseIndividual(individual), "accepted sample failed");
                if (individual) ++individualCount; else ++nativeCount;
            }
            Check(nativeCount == 2 * native && individualCount == 2 * (100 - native), "configured probability biased");
            Check(RandomCalls == ((native == 0 || native == 100) ? 0u : 200u), "forced mode consumed randomness");
        }
    });
    Case("rejected private samples are redrawn without changing the per-opening decision", [] {
        ResetBehavior(); Fixture f; LootStyles = {70, 30}; RandomInput = {255, 201, 199};
        NativeBody = [](void* op) { Pass(op); Pass(op, 4, true); return 1; };
        OperateChest(f.op());
        Check(RandomCalls == 3 && Drops[0].second == 0 && Drops[1].second == 0, "rejection sampling rerolled the opening");
    });
    Case("an unusable random provider has a bounded native fallback", [] {
        ResetBehavior(); Fixture f; NextByte = 255;
        NativeBody = [](void* op) { Pass(op, 6); Pass(op, 6, true); return 1; };
        OperateChest(f.op());
        Check(RandomCalls == 32 && Drops[0].second == 6 && Drops[1].second == 6,
              "bad provider spun or changed mode during retries");
    });
}

bool __cdecl EnsureDouble(const D2RL::PluginContext*, const char* text) noexcept {
    if (FailEnsure) return false;
    if (!ConfigExists) { ConfigText = text; ConfigExists = true; }
    return true;
}
bool __cdecl ReadDouble(const D2RL::PluginContext*, char* output, std::uint32_t capacity, std::uint32_t* required) noexcept {
    const auto size = static_cast<std::uint32_t>(ConfigText.size() + 1);
    if (required) *required = ConfigExists ? size : 0;
    if (!ConfigExists || !output || capacity < size || FailRead) return false;
    std::memcpy(output, ConfigText.c_str(), size);
    return true;
}

unsigned CountMessages(const std::string& part) {
    unsigned count{};
    for (const auto& message : Messages) if (message.find(part) != std::string::npos) ++count;
    return count;
}

void QualityTests() {
    Case("individual item quality uses native creation level and forwards player/base/modifiers once", [] {
        ResetBehavior(); Fixture f;
        const auto* modifiers = reinterpret_cast<const void*>(0x5678);
        QualityBody = [&](void* game, void* source, void* player, int level, int base, const void* mods) {
            Check(game == f.game.data() && source == f.object.data() && player == f.player.data()
                  && level == 80 && base == 200 && mods == modifiers, "quality arguments changed incorrectly");
            return 7;
        };
        DropBody = [&](void*, int quality) -> void* {
            Check(quality == 0, "individual quality not unforced");
            for (int tier = 0; tier <= 2; ++tier)
                Check(QualityForCaller(f.game.data(), f.object.data(), f.player.data(), tier, 200, modifiers,
                    reinterpret_cast<void*>(ExeBase + Native::QualityReturnRva)) == 7, "native quality result changed");
            return nullptr;
        };
        NativeBody = [](void* op) { Pass(op); Pass(op, 4, true); return 1; };
        OperateChest(f.op());
        Check(QualityCalls == 6 && LevelCalls == 2 && RandomCalls == 1, "quality rerolled or level cache leaked across passes");
        Check(CountMessages("TEST ") == 0, "diagnostic-free build emitted TEST lines");
    });
    Case("native dynamic item levels above 99 are preserved without a plugin clamp", [] {
        ResetBehavior(); Fixture f; SourceLevel = 103;
        QualityBody = [](void*, void*, void*, int level, int, const void*) { Check(level == 103, "dynamic native level clamped"); return 4; };
        DropBody = [&](void*, int) -> void* {
            QualityForCaller(f.game.data(), f.object.data(), f.player.data(), 2, 200, nullptr,
                reinterpret_cast<void*>(ExeBase + Native::QualityReturnRva)); return nullptr;
        };
        NativeBody = [](void* op) { Pass(op); return 1; }; OperateChest(f.op());
        Check(QualityCalls == 1 && LevelCalls == 1, "dynamic quality forwarding count");
    });
    Case("unscoped, native, foreign and online quality calls retain their input level", [] {
        for (unsigned variation = 0; variation < 10; ++variation) {
            ResetBehavior(); Fixture f;
            if (variation == 1) NextByte = 0;
            QualityBody = [](void*, void*, void*, int level, int, const void*) { Check(level == 1, "unqualified level overridden"); return 2; };
            const auto roll = [&] {
                if (variation == 6) Put(f.game, Native::GameModeOffset, std::uint8_t{1});
                if (variation == 7) Active.store(false);
                if (variation == 8) CurrentPass->quality = 4;
                if (variation == 9) CurrentPass->opening = nullptr;
                Check(QualityForCaller(variation == 3 ? nullptr : f.game.data(),
                    variation == 4 ? nullptr : f.object.data(), variation == 5 ? nullptr : f.player.data(), 1, 200, nullptr,
                    reinterpret_cast<void*>(ExeBase + Native::QualityReturnRva + (variation == 2 ? 1 : 0))) == 2,
                    "unqualified result changed");
            };
            if (variation == 0) roll();
            else {
                DropBody = [&](void*, int) -> void* { roll(); return nullptr; };
                NativeBody = [](void* op) { Pass(op); return 1; }; OperateChest(f.op());
            }
            Check(QualityCalls == 1 && LevelCalls == 0 && CountMessages("TEST roll:") == 0, "unqualified call observed or resolved");
        }
    });
    Case("invalid native level preserves input and reports once per pass", [] {
        ResetBehavior(); Fixture f; SourceLevel = 0;
        QualityBody = [](void*, void*, void*, int level, int, const void*) { Check(level == 2, "invalid level substituted"); return 3; };
        DropBody = [&](void*, int) -> void* {
            for (unsigned i = 0; i < 2; ++i)
                QualityForCaller(f.game.data(), f.object.data(), f.player.data(), 2, 200, nullptr,
                    reinterpret_cast<void*>(ExeBase + Native::QualityReturnRva));
            return nullptr;
        };
        NativeBody = [](void* op) { Pass(op); return 1; }; OperateChest(f.op());
        Check(QualityCalls == 2 && LevelCalls == 1 && CountMessages("Native chest item level was invalid") == 1,
              "invalid level not bounded or not reported");
    });
    Case("nested ineligible openings cannot inherit an individual quality-level scope", [] {
        ResetBehavior(); Fixture outer, inner; Put(inner.object, Native::ChestFlagsOffset, std::uint8_t{0});
        bool inInner{};
        QualityBody = [&](void*, void*, void*, int level, int, const void*) {
            Check(level == (inInner ? 1 : 80), "nested quality scope leaked"); return 4;
        };
        const auto roll = [&] { QualityForCaller(outer.game.data(), outer.object.data(), outer.player.data(), 1, 200, nullptr,
            reinterpret_cast<void*>(ExeBase + Native::QualityReturnRva)); };
        DropBody = [&](void*, int) -> void* { roll(); inInner = true; OperateChest(inner.op()); inInner = false; roll(); return nullptr; };
        NativeBody = [&](void* op) { if (op == inner.op()) roll(); else Pass(op); return 1; };
        OperateChest(outer.op());
        Check(QualityCalls == 3 && LevelCalls == 1 && CurrentPass == nullptr, "nested pass not restored");
    });
}


unsigned BeginCalls{}, StageCalls{}, CommitCalls{}, CancelCalls{}, FailStage{};
bool FailBegin{}, FailCommit{}, FailOriginal{}, StagingValid{};
std::uintptr_t StagedReplacement{};
D2RL::MutationService TestMutations{};

Result __cdecl Begin(const D2RL::PluginContext*, D2RL::Mutations::TransactionHandle* transaction) noexcept {
    ++BeginCalls; *transaction = 1;
    return FailBegin ? Result::Unavailable : Result::Success;
}
Result __cdecl StageSlot(const D2RL::PluginContext*, D2RL::Mutations::TransactionHandle transaction,
                        const D2RL::Mutations::BytePatchRequest* request,
                        D2RL::Mutations::OperationHandle* operation) noexcept {
    ++StageCalls; *operation = 1;
    const auto expected = ExeBase + Native::ChestOperationRva;
    StagingValid = StagingValid && transaction == 1 && request->rva == Native::ChestSlotRva
        && request->size == 8 && request->expectedSize == 8
        && std::memcmp(request->expected, &expected, 8) == 0;
    std::memcpy(&StagedReplacement, request->bytes, 8);
    return FailStage == StageCalls ? Result::Conflict : Result::Success;
}
Result __cdecl StageHelper(const D2RL::PluginContext*, D2RL::Mutations::TransactionHandle transaction,
                          const D2RL::Mutations::InlineHookRequest* request,
                          D2RL::Mutations::OperationHandle* operation) noexcept {
    ++StageCalls; *operation = 2;
    StagingValid = StagingValid && transaction == 1 && request->rva == Native::ChestDropHelperRva
        && request->expectedSize == Native::ChestDropEntry.size()
        && std::memcmp(request->expected, Native::ChestDropEntry.data(), Native::ChestDropEntry.size()) == 0
        && request->target == reinterpret_cast<void*>(DropChest);
    return FailStage == StageCalls ? Result::Conflict : Result::Success;
}
constexpr std::uint64_t TestRelayRva = 0x200000;
constexpr unsigned ExpectedMutations = 4;
Result __cdecl StageRelay(const D2RL::PluginContext*, D2RL::Mutations::TransactionHandle transaction,
                         const D2RL::Mutations::RelayRequest* request,
                         D2RL::Mutations::OperationHandle* operation, std::uint64_t* rva) noexcept {
    ++StageCalls; *operation = StageCalls;
    const bool quality = request->target == reinterpret_cast<const void*>(RollChestQuality);
    *rva = TestRelayRva + (quality ? 16 : 0);
    bool known = quality;
    StagingValid = StagingValid && transaction == 1 && known;
    return FailStage == StageCalls ? Result::Unavailable : Result::Success;
}
Result __cdecl StageCall(const D2RL::PluginContext*, D2RL::Mutations::TransactionHandle transaction,
                        const D2RL::Mutations::Rel32PatchRequest* request,
                        D2RL::Mutations::OperationHandle* operation) noexcept {
    ++StageCalls; *operation = StageCalls;
    const bool quality = request->rva == Native::QualityCallRva;
    StagingValid = StagingValid && transaction == 1
        && quality
        && request->targetRva == TestRelayRva + (quality ? 16 : 0) && request->size == 5 && request->expectedSize == 5
        && request->kind == D2RL::Rel32PatchKind::Call
        && std::memcmp(request->expected, Native::QualityCall.data(), 5) == 0;
    return FailStage == StageCalls ? Result::Conflict : Result::Success;
}
Result __cdecl Commit(const D2RL::PluginContext*, D2RL::Mutations::TransactionHandle,
                     D2RL::Mutations::CommitResult* result) noexcept {
    ++CommitCalls;
    result->result = FailCommit ? Result::CommitFailed : Result::Success;
    return result->result;
}
Result __cdecl GetOriginal(const D2RL::PluginContext*, D2RL::Mutations::TransactionHandle,
                          D2RL::Mutations::OperationHandle operation, void** original) noexcept {
    StagingValid = StagingValid && operation == 2;
    *original = FailOriginal ? nullptr : reinterpret_cast<void*>(NativeDrop);
    return FailOriginal ? Result::Unavailable : Result::Success;
}
Result __cdecl Cancel(const D2RL::PluginContext*, D2RL::Mutations::TransactionHandle) noexcept {
    ++CancelCalls; return Result::Success;
}
D2RL::ServiceQueryResult __cdecl Query(const D2RL::PluginContext*, D2RL::ServiceId id,
                                     std::uint32_t version, const void** service) noexcept {
    if (id != D2RL::ServiceId::Mutation || version != 1) return D2RL::ServiceQueryResult::UnknownService;
    *service = &TestMutations;
    return D2RL::ServiceQueryResult::Success;
}

void ResetLoad(std::uintptr_t image) {
    BeginCalls = StageCalls = CommitCalls = CancelCalls = FailStage = 0;
    FailBegin = FailCommit = FailOriginal = false;
    StagingValid = true;
    ConfigText = SuperChestDefaultConfig; ConfigExists = true; FailEnsure = FailRead = false;
    TestContext.exeBase = image;
    TestApi.queryService = Query;
    TestMutations = {.serviceSize = D2RL::MutationServiceSize, .serviceVersion = 1,
        .beginTransaction = Begin, .stageBytePatch = StageSlot, .stageRel32Patch = StageCall, .stageInlineHook = StageHelper,
        .commit = Commit, .getInlineHookOriginal = GetOriginal, .cancelTransaction = Cancel, .stageRelay = StageRelay};
}

void AdmissionTests(const std::filesystem::path& capture) {
    std::ifstream stream(capture, std::ios::binary);
    Check(stream.good(), "cannot read supplied native .text capture");
    const std::vector<char> code{std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
    Check(code.size() > 0x59336B - 0x1000, "native capture too small");
    constexpr std::size_t imageSize = Native::ChestSlotRva + 0x1000;
    auto* image = static_cast<std::uint8_t*>(VirtualAlloc(nullptr, imageSize, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    Check(image != nullptr, "test image allocation failed");
    struct Allocation { void* pointer; ~Allocation() { VirtualFree(pointer, 0, MEM_RELEASE); } } allocation{image};
    Check(code.size() + 0x1000 < imageSize, "native capture exceeds test image");
    std::memcpy(image + 0x1000, code.data(), code.size());
    const auto base = reinterpret_cast<std::uintptr_t>(image);
    const auto original = base + Native::ChestOperationRva;
    std::memcpy(image + Native::ChestSlotRva, &original, 8);

    Case("captured native contracts stage all required mutations and activate together", [&] {
        ResetLoad(base);
        Check(D2RLoaderLoadPlugin(&TestContext), "matching native image rejected");
        Check(StagingValid && BeginCalls == 1 && StageCalls == ExpectedMutations && CommitCalls == 1 && CancelCalls == 0,
              "incorrect mutation transaction");
        Check(StagedReplacement == reinterpret_cast<std::uintptr_t>(OperateChest) && Active.load()
              && OriginalDrop == NativeDrop, "original helper or activation missing");
        D2RLoaderUnloadPlugin();
    });
    Case("configured chances are loaded before native mutations", [&] {
        ResetLoad(base); ConfigText = "[loot_styles]\nnative_percent=25\nindividual_percent=75\n[iht]\nexclude=true\n";
        const auto before = ConfigText;
        Check(D2RLoaderLoadPlugin(&TestContext) && LootStyles.nativePercent == 25 && LootStyles.individualPercent == 75,
              "configured chances not loaded");
        Check(ConfigText == before, "existing TOML rewritten"); D2RLoaderUnloadPlugin();
    });
    Case("invalid configuration aborts before staging any native change", [&] {
        ResetLoad(base); ConfigText = "[loot_styles]\nnative_percent=80\nindividual_percent=80\n";
        Check(!D2RLoaderLoadPlugin(&TestContext) && !Active.load() && BeginCalls == 0, "bad config installed hooks");
    });
    Case("config read and creation failures abort before native changes", [&] {
        ResetLoad(base); FailEnsure = true;
        Check(!D2RLoaderLoadPlugin(&TestContext) && BeginCalls == 0, "ensure failure ignored");
        ResetLoad(base); FailRead = true;
        Check(!D2RLoaderLoadPlugin(&TestContext) && BeginCalls == 0, "read failure ignored");
    });
    Case("missing TOML is created from exactly the embedded source defaults", [&] {
        ResetLoad(base); ConfigExists = false; ConfigText.clear();
        Check(D2RLoaderLoadPlugin(&TestContext) && ConfigText == SuperChestDefaultConfig
              && LootStyles.nativePercent == 50 && LootStyles.individualPercent == 50, "new default config mismatch");
        D2RLoaderUnloadPlugin();
    });
    Case("changed native quality code fails before any staging", [&] {
        ResetLoad(base); image[0x440FA5] ^= 1;
        Check(!D2RLoaderLoadPlugin(&TestContext) && !Active.load() && BeginCalls == 0, "modified code accepted");
        image[0x440FA5] ^= 1;
    });
    Case("foreign operation slot predecessor fails before any staging", [&] {
        ResetLoad(base); image[Native::ChestSlotRva] ^= 1;
        Check(!D2RLoaderLoadPlugin(&TestContext) && BeginCalls == 0, "foreign slot accepted");
        image[Native::ChestSlotRva] ^= 1;
    });
    Case("foreign helper entry fails before any staging", [&] {
        ResetLoad(base); image[Native::ChestDropHelperRva] ^= 1;
        Check(!D2RLoaderLoadPlugin(&TestContext) && BeginCalls == 0, "foreign helper accepted");
        image[Native::ChestDropHelperRva] ^= 1;
    });
    Case("changed source-level helper or quality CALL fails before staging", [&] {
        for (const auto rva : {Native::ItemLevelForDropRva, Native::QualityCallRva}) {
            ResetLoad(base); image[rva] ^= 1;
            Check(!D2RLoaderLoadPlugin(&TestContext) && BeginCalls == 0, "changed quality-level contract accepted");
            image[rva] ^= 1;
        }
    });
    Case("missing mutation service field prevents loading", [&] {
        ResetLoad(base); TestMutations.stageInlineHook = nullptr;
        Check(!D2RLoaderLoadPlugin(&TestContext) && BeginCalls == 0 && !Active.load(), "missing service accepted");
    });
    Case("truncated mutation service prevents loading", [&] {
        ResetLoad(base); TestMutations.serviceSize = 16;
        Check(!D2RLoaderLoadPlugin(&TestContext) && BeginCalls == 0, "truncated service accepted");
    });
    Case("missing or truncated relay service prevents quality-level loading", [&] {
        ResetLoad(base); TestMutations.stageRelay = nullptr;
        Check(!D2RLoaderLoadPlugin(&TestContext) && BeginCalls == 0, "missing relay service accepted");
        ResetLoad(base); TestMutations.serviceSize = D2RL::MutationServiceRequiredSize;
        Check(!D2RLoaderLoadPlugin(&TestContext) && BeginCalls == 0, "truncated relay field accepted");
    });
    Case("transaction creation failure leaves plugin inactive", [&] {
        ResetLoad(base); FailBegin = true;
        Check(!D2RLoaderLoadPlugin(&TestContext) && !Active.load() && StageCalls == 0, "begin failure ignored");
    });
    Case("any staging failure cancels without commit", [&] {
        for (unsigned stage = 1; stage <= ExpectedMutations; ++stage) {
            ResetLoad(base); FailStage = stage;
            Check(!D2RLoaderLoadPlugin(&TestContext) && !Active.load() && CommitCalls == 0 && CancelCalls == 1,
                  "staging failure not cancelled");
        }
    });
    Case("failed commit requests cleanup and leaves plugin inactive", [&] {
        ResetLoad(base); FailCommit = true;
        Check(!D2RLoaderLoadPlugin(&TestContext) && !Active.load() && CancelCalls == 1, "commit failure enabled plugin");
    });
    Case("missing original helper aborts plugin loading", [&] {
        ResetLoad(base); FailOriginal = true;
        Check(!D2RLoaderLoadPlugin(&TestContext) && !Active.load(), "missing trampoline accepted");
    });
}

} // namespace

int main(int argc, char** argv) {
    try {
        TestApi = {.apiSize = D2RL::PluginApiSize, .logInfo = Log, .logWarn = Log, .logError = Log,
            .ensureConfig = EnsureDouble, .readConfig = ReadDouble};
        TestContext = {.contextSize = D2RL::PluginContextSize, .abiVersion = D2RL_PLUGIN_ABI_VERSION, .api = &TestApi};
        BehaviorTests();
        ConfigurationTests();
        QualityTests();
        if (argc == 2) AdmissionTests(std::filesystem::path(argv[1]));
        const auto* info = D2RLoaderGetPluginInfo();
        Check(std::string(info->author) == "MadMike" && std::string(info->version) == "1.0.0"
              && info->abiVersion == 5, "plugin metadata mismatch");
        std::cout << Cases << " regression groups passed; native gameplay remains untested.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
}
