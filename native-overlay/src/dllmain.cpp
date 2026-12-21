#include <windows.h>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include "overlay_window.h"
#include "shared_state.h"
#include "vicehook_dyn.h"

namespace {

HMODULE g_module = nullptr;
lmap::SharedBridge g_bridge;
lmap::OverlayWindow g_overlay;
std::atomic<bool> g_registered{false};

std::filesystem::path resolvePluginDataDir(HMODULE mod) {
    wchar_t pathBuf[MAX_PATH * 2] = {};
    DWORD len = GetModuleFileNameW(mod, pathBuf, static_cast<DWORD>(std::size(pathBuf)));
    std::filesystem::path modPath = (len > 0) ? std::filesystem::path(pathBuf) : std::filesystem::current_path();
    // Share the LeonidaMap data/icons/progress folder beside the .asi!
    return modPath.parent_path() / "LeonidaMap";
}

void onViceHookKey(DWORD key, WORD /*repeats*/, BYTE /*scanCode*/, BOOL /*isExtended*/,
                   BOOL /*isWithAlt*/, BOOL wasDownBefore, BOOL isUpNow) {
    if (isUpNow || wasDownBefore) return;
    const auto& cfg = g_overlay.config();
    if (cfg.menuKey != 0 && key == cfg.menuKey) {
        g_bridge.toggleMenuRequested.store(true, std::memory_order_release);
    } else if (cfg.overlayToggleKey != 0 && key == cfg.overlayToggleKey) {
        g_bridge.toggleOverlayRequested.store(true, std::memory_order_release);
    } else if (g_bridge.nativeMapOpen.load(std::memory_order_relaxed) &&
               !g_bridge.menuOpen.load(std::memory_order_relaxed)) {
        if (cfg.quickCollectKey != 0 && key == cfg.quickCollectKey) {
            g_bridge.quickCollectRequested.store(true, std::memory_order_release);
        } else if (cfg.quickTeleportKey != 0 && key == cfg.quickTeleportKey) {
            g_bridge.quickTeleportRequested.store(true, std::memory_order_release);
        } else if (key == VK_TAB) {
            g_bridge.quickSourceRequested.store(true, std::memory_order_release);
        } else if (key == VK_OEM_4) {
            g_bridge.syncDelayNudge.fetch_sub(1, std::memory_order_relaxed);
        } else if (key == VK_OEM_6) {
            g_bridge.syncDelayNudge.fetch_add(1, std::memory_order_relaxed);
        }
    }
}

void executeSafeTeleport(const lmap::TeleportRequest& req) {
    using namespace vh::natives;
    const auto language = g_overlay.config().uiLanguage;
    bool en = (language == lmap::UiLanguage::En);
    bool vi = (language == lmap::UiLanguage::Vi);
    vh::Ped ped = playerPedId();
    if (!ped.valid() || !doesEntityExist(ped)) {
        vh::notify(en ? "LeonidaNativeMap: Cannot teleport (player ped not ready)"
                      : (vi ? "LeonidaNativeMap: Không thể dịch chuyển (nhân vật người chơi chưa sẵn sàng)"
                            : "LeonidaNativeMap: 无法传送（未检测到玩家角色）"));
        return;
    }

    vh::Entity target = ped;
    if (isPedSittingInAnyVehicle(ped)) {
        vh::Vehicle veh = getVehiclePedIsUsing(ped, FALSE);
        if (veh.valid() && doesEntityExist(veh)) {
            target = veh;
        }
    }

    float x = static_cast<float>(req.wx);
    float y = static_cast<float>(req.wy);

    vh::Vector3 holdPos{x, y, 45.0f, 0.0f};
    freezeEntityPosition(target, TRUE);
    requestCollisionAtCoord(holdPos);
    setEntityCoordsNoOffset(target, holdPos, FALSE, FALSE, FALSE, 0.0f);

    float groundZ = 0.0f;
    bool foundGround = false;
    DWORD startTick = GetTickCount();
    const float probeHeights[] = {600.0f, 350.0f, 180.0f, 90.0f, 45.0f, 20.0f, 5.0f};

    for (int frame = 0; frame < 95 && !g_bridge.shutdownRequested.load(); ++frame) {
        vh::wait(0);
        requestCollisionAtCoord(holdPos);
        for (float hz : probeHeights) {
            float gz = 0.0f;
            vh::Vector3 normal{};
            vh::Vector3 probe{x, y, hz, 0.0f};
            if (getGroundZAndNormal(probe, &gz, &normal) && std::isfinite(gz) && gz > -20.0f && gz < 1200.0f) {
                groundZ = gz;
                foundGround = true;
                break;
            }
        }
        if (foundGround && (hasCollisionLoadedAroundEntity(target) || frame >= 18)) break;
        if (GetTickCount() - startTick > 2200) break;
    }

    float finalZ = foundGround ? (groundZ + 1.2f) : 45.0f;
    vh::Vector3 finalPos{x, y, finalZ, 0.0f};
    setEntityCoordsNoOffset(target, finalPos, FALSE, FALSE, FALSE, 0.0f);
    freezeEntityPosition(target, FALSE);

    char msg[256];
    std::snprintf(msg, sizeof(msg),
                  en ? "Teleported to %s (%.0f, %.0f, Z=%.1f)"
                     : (vi ? "Đã dịch chuyển đến %s (%.0f, %.0f, Z=%.1f)"
                           : "已传送至 %s (%.0f, %.0f, Z=%.1f)"),
                  req.label.c_str(), x, y, finalZ);
    vh::notify(msg);
}

void scriptMain() {
    using namespace vh::natives;
    uint64_t ticks = 0;
    lmap::pilot::Poller collectiblePoller;

    g_bridge.gameBase = vh::api().getGameBase ? vh::api().getGameBase() : nullptr;
    g_bridge.gameVersion = vh::api().getGameVersion ? vh::api().getGameVersion() : 0u;

    auto dataDir = resolvePluginDataDir(g_module);
    vh::log("Initializing LeonidaNativeMap Module 7.2V Collectible Sync (base=0x%llX build=%u data=%s)",
            reinterpret_cast<unsigned long long>(g_bridge.gameBase),
            g_bridge.gameVersion,
            dataDir.string().c_str());
    g_overlay.start(g_module, dataDir, &g_bridge);

    bool hasCamRot = vh::nativeAvailable(ID_GET_GAMEPLAY_CAM_ROT);
    bool hasFade   = vh::nativeAvailable(ID_IS_SCREEN_FADED_OUT);
    bool hasSpeed  = vh::nativeAvailable(ID_GET_ENTITY_SPEED);
    bool hasInVeh  = vh::nativeAvailable(ID_IS_PED_SITTING_IN_ANY_VEHICLE);

    while (!g_bridge.shutdownRequested.load(std::memory_order_relaxed)) {
        ++ticks;

        // 1. While Control Menu is open, block keyboard input to the game (controller untouched)
        if (g_bridge.menuOpen.load(std::memory_order_acquire)) {
            if (vh::api().blockGameInput) {
                vh::api().blockGameInput(vh::BLOCK_KEYBOARD);
            }
        }

        // 2. Process pending teleport request
        lmap::TeleportRequest tp{};
        if (g_bridge.takeTeleport(tp)) {
            executeSafeTeleport(tp);
        }

        // 3. Read player telemetry
        lmap::PlayerTelemetry tel{};
        tel.tickCount = ticks;
        tel.screenFadedOut = hasFade ? (isScreenFadedOut() != FALSE) : false;

        vh::Ped ped = playerPedId();
        if (ped.valid() && doesEntityExist(ped)) {
            vh::Vector3 pos = getEntityCoords(ped, FALSE);
            if (std::isfinite(pos.x) && std::isfinite(pos.y)) {
                tel.valid = true;
                tel.wx = pos.x;
                tel.wy = pos.y;
                tel.wz = pos.z;
                tel.pedHeadingRad = getEntityHeading(ped);
                tel.camHeadingRad = hasCamRot ? getGameplayCamRot(2).z : tel.pedHeadingRad;
                tel.speedMs = hasSpeed ? getEntitySpeed(ped) : 0.0f;
                tel.inVehicle = hasInVeh ? (isPedSittingInAnyVehicle(ped) != FALSE) : false;
            }
        }

        // Optional, read-only collectible pilot. Never call from the overlay thread.
        const auto pilotRequest = g_bridge.collectiblePilot.read();
        const bool ready = tel.valid && hasFade && !tel.screenFadedOut;
        auto result = collectiblePoller.step(pilotRequest, GetTickCount64(), g_bridge.gameVersion,
            ready, [] {
                return vh::nativeAvailable(lmap::pilot::kGetter);
            }, [](uint32_t hash) {
                return vh::tryReadInt32Hash(lmap::pilot::kGetter, hash);
            }, [](uint32_t category, uint32_t subcategory) {
                return vh::tryReadInt32TwoHashes(lmap::pilot::kBookGetter, category, subcategory);
            });
        if (result && g_bridge.collectiblePilot.publish(*result)) {
            static const uint64_t probeSession = GetTickCount64();
            static uint64_t probeEpoch = 0, probeSequence = 0;
            if (result->status != lmap::pilot::Status::Ready &&
                result->status != lmap::pilot::Status::Scanning) ++probeEpoch;
            vh::log("CollectiblePilot 7.2V generation=%llu build=%u status=%d expanded=%d locations=%d treasures=%d scanned=%u",
                static_cast<unsigned long long>(result->generation), g_bridge.gameVersion,
                static_cast<int>(result->status), result->expanded ? 1 : 0,
                static_cast<int>(result->locationMode), static_cast<int>(result->treasureMode), static_cast<unsigned>(result->scanned));
            if (result->bookCountEnabled &&
                (result->status == lmap::pilot::Status::Ready || result->status == lmap::pilot::Status::Unavailable)) {
                const auto& b = result->books;
                vh::log("CollectiblePilot 7.2V books category=0x%08X total=%d/%d ambient(0x%08X)=%d/%d swaps(0x%08X)=%d/%d check=%s",
                    lmap::pilot::kBookCategory, b.total, lmap::pilot::kBookTotal,
                    lmap::pilot::kAmbientBookSubcategory, b.ambient, lmap::pilot::kAmbientBookTotal,
                    lmap::pilot::kSwapBookSubcategory, b.swaps, lmap::pilot::kSwapBookTotal,
                    b.consistent() ? "match" : b.mismatch() ? "mismatch" : "unknown");
            }
            if (result->flamingoEnabled &&
                (result->status == lmap::pilot::Status::Ready || result->status == lmap::pilot::Status::Unavailable)) {
                vh::log("CollectiblePilot 7.2V flamingo category=0x%08X total=%d mapCount=%d trialGuard=%d",
                    lmap::pilot::kFlamingoCategory, result->flamingoTotal, lmap::pilot::kFlamingoMapCount,
                    result->flamingoTrialConsistent() ? 1 : 0);
                for (size_t i = 0; i < result->flamingoTargetCount(); ++i) {
                    const auto& entry = lmap::pilot::kFlamingos[i];
                    vh::log("CollectiblePilot 7.2V flamingo %s hash=0x%08X raw=%d apply=%d",
                        entry.progressKey.data(), entry.hash, result->flamingoCounts[i], result->flamingoPositive(i) ? 1 : 0);
                }
                // Compact complete-sweep research evidence. '?' = missing/invalid;
                // positions follow flamingo_catalog.inc and flamingo_research.inc.
                if (result->status == lmap::pilot::Status::Ready) {
                    const auto encode = [](const auto& counts) {
                        std::string out;
                        for (int n : counts) out += n == 0 ? '0' : n == 1 ? '1' : '?';
                        return out;
                    };
                    const auto anchors = encode(result->flamingoCounts);
                    const auto candidates = encode(result->flamingoResearchCounts);
                    vh::log("FlamingoProbe 7.2V pid=%u session=%llu gen=%llu epoch=%llu seq=%llu group=%d anchors=%s candidates=%s",
                        static_cast<unsigned>(GetCurrentProcessId()), static_cast<unsigned long long>(probeSession),
                        static_cast<unsigned long long>(result->generation), static_cast<unsigned long long>(probeEpoch),
                        static_cast<unsigned long long>(++probeSequence), result->flamingoTotal,
                        anchors.c_str(), candidates.c_str());
                }
            }
            if (result->explorationCountsEnabled &&
                (result->status == lmap::pilot::Status::Ready || result->status == lmap::pilot::Status::Unavailable)) {
                for (size_t i = 0; i < lmap::pilot::kExplorationReadCount; ++i)
                    vh::log("CollectiblePilot 7.2V exploration category=0x%08X raw=%d count-only",
                        lmap::pilot::kExplorationCategories[i], result->explorationFound(i));
                for (size_t i = 0; i < result->explorationItemTargetCount(); ++i) {
                    const auto& entry = lmap::pilot::kExplorationItems[i];
                    vh::log("CollectiblePilot 7.2V exploration %s hash=0x%08X raw=%d apply=%d",
                        entry.progressKey.data(), entry.hash, result->explorationItemCounts[i], result->explorationPositive(i) ? 1 : 0);
                }
            }
            if (result->aholEnabled &&
                (result->status == lmap::pilot::Status::Ready || result->status == lmap::pilot::Status::Unavailable)) {
                vh::log("CollectiblePilot 7.2V Ahol category=0x%08X raw=%d count-only",
                    lmap::pilot::kAholCategory, result->aholFound());
            }
            if (result->status == lmap::pilot::Status::Ready) {
                for (size_t i = 0; i < result->targetCount(); ++i) {
                    if (i >= lmap::pilot::kCoreCount && result->counts[i] == pilotRequest.counts[i]) continue;
                    const auto& entry = lmap::pilot::kEntries[i];
                    vh::log("CollectiblePilot 7.2V %s hash=0x%08X raw=%d apply=%d",
                        entry.progressKey.data(), entry.hash, result->counts[i], result->positive(i) ? 1 : 0);
                }
                for (size_t i = 0; i < result->locationTargetCount(); ++i) {
                    if (i != 0 && result->locationCounts[i] == pilotRequest.locationCounts[i]) continue;
                    const auto& entry = lmap::pilot::kLocations[i];
                    vh::log("CollectiblePilot 7.2V location %s hash=0x%08X raw=%d apply=%d",
                        entry.progressKey.data(), entry.hash, result->locationCounts[i], result->locationPositive(i) ? 1 : 0);
                }
                for (size_t i = 0; i < result->treasureTargetCount(); ++i) {
                    if (i >= lmap::pilot::kTreasureSeedCount && result->treasureCounts[i] == pilotRequest.treasureCounts[i]) continue;
                    const auto& entry = lmap::pilot::kTreasures[i];
                    vh::log("CollectiblePilot 7.2V treasure %s hash=0x%08X raw=%d apply=%d",
                        entry.progressKey.data(), entry.hash, result->treasureCounts[i], result->treasurePositive(i) ? 1 : 0);
                }
            }
        }

        g_bridge.updateTelemetry(tel);
        vh::wait(0);
    }
}

}  // namespace

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID lpReserved) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hModule);
        g_module = hModule;

        if (!vh::resolveViceHook()) {
            OutputDebugStringA("[LeonidaNativeMap] ViceHook.dll not found; plugin inactive.\n");
            return TRUE;
        }

        if (vh::api().keyboardHandlerRegister) {
            vh::api().keyboardHandlerRegister(onViceHookKey);
        }
        vh::api().scriptRegister(hModule, scriptMain);
        g_registered.store(true, std::memory_order_release);
    } else if (reason == DLL_PROCESS_DETACH) {
        g_bridge.shutdownRequested.store(true, std::memory_order_release);
        if (g_registered.exchange(false)) {
            if (vh::api().keyboardHandlerUnregister) {
                vh::api().keyboardHandlerUnregister(onViceHookKey);
            }
            if (vh::api().scriptUnregister) {
                vh::api().scriptUnregister(g_module);
            }
        }
        if (lpReserved == nullptr) {
            g_overlay.stop(true);
        }
    }
    return TRUE;
}
