#include <windows.h>
#include <d3d11.h>
#include <d2d1_1.h>
#include <wrl/client.h>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include "../src/input_controller.h"
#include "../src/app_state.h"
#include "../src/native_map_cam.h"
#include "../src/tile_manager.h"
#include "../src/ui_renderer.h"
#include "../src/vicehook_dyn.h"

#define CHECK(expr) do { \
    if (!(expr)) { \
        std::fprintf(stderr, "[FAIL] Line %d: %s\n", __LINE__, #expr); \
        return 1; \
    } \
} while (0)

namespace {
uint64_t fakeNativeId = 0, fakeHash = 0, fakeResult = 0;
unsigned fakeCalls = 0, fakePushCount = 0;
uint64_t fakeFirstHash = 0;
bool fakeHasNative = true, fakeNullResult = false;
void fakeInit(uint64_t id) { fakeNativeId = id; fakePushCount = 0; }
void fakePush(uint64_t hash) { if (fakePushCount++ == 0) fakeFirstHash = hash; fakeHash = hash; }
uint64_t* fakeCall() { ++fakeCalls; return fakeNullResult ? nullptr : &fakeResult; }
BOOL fakeExists(uint64_t id) { return fakeHasNative && (id == lmap::pilot::kGetter || id == lmap::pilot::kBookGetter) ? TRUE : FALSE; }
}

int main(int argc, char** argv) {
    SetConsoleOutputCP(CP_UTF8);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

#ifdef LEONIDA_ASSETS_DIR
    std::filesystem::path assetsDir = std::filesystem::u8path(LEONIDA_ASSETS_DIR);
#else
    std::filesystem::path assetsDir = std::filesystem::current_path() / "assets";
#endif
    if (argc > 1 && argv[1] && argv[1][0]) {
        assetsDir = std::filesystem::u8path(argv[1]);
    }
    std::filesystem::path tmpIni = std::filesystem::temp_directory_path() / "leonidanativemap_test.ini";

    // 1. Config INI, ui_language & sync_delay_ms round-trip tests (pure KB/M, no gamepad)
    lmap::Config cfg;
    cfg.parseKeys();
    CHECK(cfg.menuKey == 'N');
    CHECK(cfg.overlayToggleKey == 'O');
    CHECK(cfg.quickCollectKey == 'C');
    CHECK(cfg.quickTeleportKey == 'G');
    CHECK(cfg.syncDelayMs == 40);
    cfg.syncDelayMs = 55;
    cfg.uiLanguage = lmap::UiLanguage::En;
    CHECK(cfg.save(tmpIni));
    lmap::Config cfg2;
    CHECK(cfg2.load(tmpIni));
    CHECK(cfg2.menuKey == 'N');
    CHECK(cfg2.syncDelayMs == 55);
    CHECK(cfg2.uiLanguage == lmap::UiLanguage::En);
    cfg2.uiLanguage = lmap::UiLanguage::Vi;
    CHECK(cfg2.save(tmpIni));
    lmap::Config cfg3;
    CHECK(cfg3.load(tmpIni));
    CHECK(cfg3.uiLanguage == lmap::UiLanguage::Vi);
    std::filesystem::remove(tmpIni);
    std::printf("[PASS] Config INI, ui_language & sync_delay_ms persistence (KB/M only)\n");

    // 2. Native MapCam 4-matrix FullComposite projection math test (matches 0x144F1D350 + 0x142A7D600)
    lmap::Mat4Col id{};
    for (int i = 0; i < 4; ++i) id.c[i][i] = 1.0f;

    auto makePanSnap = [&](float cx, float cy) {
        lmap::Mat4Col mView = id;
        mView.c[3][0] = -cx;
        mView.c[3][1] = -cy;
        lmap::Mat4Col mProj = id;
        mProj.c[0][0] = 0.25f;
        mProj.c[1][1] = -0.25f;
        lmap::Mat4Col mScr = id;
        mScr.c[3][0] = 960.0f;
        mScr.c[3][1] = 540.0f;

        lmap::NativeMapSnapshot s{};
        s.active = true;
        s.vpW = 1920.0f;
        s.vpH = 1080.0f;
        s.zPlane = 10.0f;
        s.camCenterX = cx;
        s.camCenterY = cy;
        s.fullComposite = lmap::NativeMapCamReader::computeFullComposite(id, mView, mProj, mScr);
        return s;
    };

    lmap::NativeMapSnapshot snap = makePanSnap(1000.0f, 500.0f);
    float nx = 0.0f, ny = 0.0f;
    CHECK(snap.projectWorldToNorm(1000.0, 500.0, 10.0, nx, ny));
    CHECK(std::fabs(nx - 0.5f) < 1e-5f && std::fabs(ny - 0.5f) < 1e-5f);
    CHECK(snap.projectWorldToNorm(1400.0, 900.0, 10.0, nx, ny));
    CHECK(std::fabs(nx - (1060.0f / 1920.0f)) < 1e-5f);
    CHECK(std::fabs(ny - (440.0f / 1080.0f)) < 1e-5f);
    std::printf("[PASS] Native grcViewport 4-matrix projection math verified (exact match)\n");

    // 3. CameraSyncBuffer motion-sync tests (keyframe dedup, positive delay lerp, resting anchor, negative extrap + stop decay)
    {
        lmap::CameraSyncBuffer buf;
        // Game pans at 45 FPS (~22ms/frame), +100m in X per game frame; overlay polls every 8ms
        auto s0 = makePanSnap(1000.0f, 500.0f);
        auto s1 = makePanSnap(1100.0f, 500.0f);
        auto s2 = makePanSnap(1200.0f, 500.0f);
        auto s3 = makePanSnap(1300.0f, 500.0f);

        buf.push(1.000, s0);
        buf.push(1.008, s0);  // duplicate same game frame -> must NOT create staircase entry
        buf.push(1.016, s0);
        buf.push(1.022, s1);
        buf.push(1.030, s1);
        buf.push(1.044, s2);
        buf.push(1.066, s3);
        CHECK(buf.size() == 4);

        // Positive delay: at now=1.066 with delay=33ms -> targetT=1.033 (exact midpoint between s1@1.022 and s2@1.044)
        lmap::NativeMapSnapshot out{};
        CHECK(buf.sample(1.066, 33, out));
        CHECK(std::fabs(out.camCenterX - 1150.0f) < 0.5f);
        CHECK(out.projectWorldToNorm(1150.0, 500.0, 10.0, nx, ny));
        CHECK(std::fabs(nx - 0.5f) < 1e-4f);

        // Zero delay: returns freshest keyframe immediately
        CHECK(buf.sample(1.066, 0, out));
        CHECK(std::fabs(out.camCenterX - 1300.0f) < 1e-4f);

        // Negative delay (-11ms) while actively moving: extrapolates half a frame ahead (1350.0)
        CHECK(buf.sample(1.066, -11, out));
        CHECK(std::fabs(out.camCenterX - 1350.0f) < 1.0f);

        // Once stopped (age > 2.6 * dt), negative delay settles cleanly to exact resting position (1300.0)
        CHECK(buf.sample(1.140, -11, out));
        CHECK(std::fabs(out.camCenterX - 1300.0f) < 1e-4f);

        // Resting anchor test: idle for 2 seconds, then starts panning to s4@3.140
        buf.push(3.124, s3);  // last seen stationary
        auto s4 = makePanSnap(1400.0f, 500.0f);
        buf.push(3.140, s4);
        // Sample at now=3.172 with delay=40ms -> targetT=3.132 (midpoint between anchor@3.124 and s4@3.140)
        CHECK(buf.sample(3.172, 40, out));
        CHECK(std::fabs(out.camCenterX - 1350.0f) < 1.0f);
    }
    std::printf("[PASS] CameraSyncBuffer latency compensation, dedup, resting anchor & stop-decay verified\n");

    // 4. Load Gamersky + MapGenie datasets
    lmap::OverlayAppState st;
    st.baseDir = assetsDir;
    st.cfg = cfg;
    st.nativeMap = snap;
    CHECK(st.data.loadAll(assetsDir));
    CHECK(st.data.gamersky.markers.size() > 4000);
    CHECK(st.data.mapgenie.markers.size() > 4000);
    CHECK(!st.data.gamersky.groups.empty() && !st.data.gamersky.groups.front().nameVi.empty());
    CHECK(!st.data.mapgenie.groups.empty() && !st.data.mapgenie.groups.front().nameVi.empty());
    for (const auto& c : st.data.gamersky.categories) CHECK(!c.nameVi.empty());
    for (const auto& c : st.data.mapgenie.categories) CHECK(!c.nameVi.empty());
    for (const auto& r : st.data.gamersky.regions) CHECK(!r.nameVi.empty());
    for (const auto& r : st.data.mapgenie.regions) CHECK(!r.nameVi.empty());
    size_t translatedMarkers = 0;
    for (const auto& m : st.data.gamersky.markers) if (!m.titleVi.empty()) ++translatedMarkers;
    for (const auto& m : st.data.mapgenie.markers) if (!m.titleVi.empty()) ++translatedMarkers;
    CHECK(translatedMarkers >= 900);
    const auto& sampleMarker = st.data.mapgenie.markers.front();
    CHECK(!sampleMarker.titleFor(lmap::UiLanguage::Vi).empty());
    std::printf("[PASS] Vietnamese marker titles loaded: %zu stable-ID translations\n", translatedMarkers);
    std::printf("[PASS] Vietnamese labels: %zu + %zu categories, %zu + %zu regions\n",
                st.data.gamersky.categories.size(), st.data.mapgenie.categories.size(),
                st.data.gamersky.regions.size(), st.data.mapgenie.regions.size());
    std::printf("[PASS] Datasets loaded: Gamersky=%zu markers, MapGenie=%zu markers\n",
                st.data.gamersky.markers.size(), st.data.mapgenie.markers.size());

    // Module 7.1A: actual InputController paths, isolated temp files.
    {
        const auto dir = std::filesystem::temp_directory_path() /
            (L"LeonidaDiagPersistence-" + std::to_wstring(GetCurrentProcessId()) +
             L"-" + std::to_wstring(GetTickCount64()));
        std::filesystem::create_directories(dir);
        const auto oldIni = st.iniPath;
        const auto oldProgress = st.data.progressPath;
        const auto oldCollected = st.data.progress.collected;
        const auto oldSource = st.cfg.source;
        const auto oldLanguage = st.cfg.uiLanguage;
        const auto oldButtons = st.buttons;
        const auto oldDelay = st.cfg.syncDelayMs;
        const bool oldMarkers = st.cfg.overlayEnabled;
        st.iniPath = dir / "test.ini";
        st.data.progressPath = dir / "progress.json";
        lmap::Config absent;
        CHECK(!absent.load(dir / "missing.ini", false));
        CHECK(!std::filesystem::exists(dir / "missing.ini"));
        // Mimic a normal menu click in the default state, then persist and reload
        // Vietnamese. Only temporary test files are used.
        CHECK(!st.wheelDiag.active && st.wheelDiag.allowPersistentActions());
        st.cfg.uiLanguage = lmap::UiLanguage::Zh;
        st.buttons = {{lmap::BTN_LANG_TOGGLE, {0, 0, 20, 20}}};
        lmap::InputController input;
        lmap::SharedBridge bridge;
        lmap::PlayerTelemetry tel{};
        input.onLButtonDown(st, bridge, tel, 10, 10);
        CHECK(st.cfg.uiLanguage == lmap::UiLanguage::Vi);
        lmap::Config savedLanguage;
        CHECK(savedLanguage.load(st.iniPath));
        CHECK(savedLanguage.uiLanguage == lmap::UiLanguage::Vi);
        CHECK(st.data.progress.save(st.data.progressPath));
        const auto bytes = [](const std::filesystem::path& p) {
            std::ifstream f(p, std::ios::binary);
            std::ostringstream s; s << f.rdbuf(); return s.str();
        };
        const auto beforeIni = bytes(st.iniPath), beforeProgress = bytes(st.data.progressPath);
        st.wheelDiag.begin(oldMarkers);
        st.pinnedMarker = {lmap::MapSource::MapGenie, 0};
        input.onLButtonDown(st, bridge, tel, 10, 10);
        CHECK(st.cfg.uiLanguage == lmap::UiLanguage::Vi);
        input.onKeyDown(st, bridge, tel, st.cfg.overlayToggleKey);
        CHECK(st.markersEnabled() != oldMarkers && st.cfg.overlayEnabled == oldMarkers);
        input.onKeyDown(st, bridge, tel, 'C');
        input.onKeyDown(st, bridge, tel, 'G');
        input.onKeyDown(st, bridge, tel, VK_TAB);
        input.onKeyDown(st, bridge, tel, VK_OEM_4);
        input.onKeyDown(st, bridge, tel, 'H');
        CHECK(st.data.progress.collected == oldCollected && !bridge.tpReq.pending);
        CHECK(st.cfg.source == oldSource && st.cfg.syncDelayMs == oldDelay);
        st.saveConfig(); // defensive gate must prevent even explicit save
        CHECK(bytes(st.iniPath) == beforeIni && bytes(st.data.progressPath) == beforeProgress);
        st.wheelDiag.end();
        CHECK(st.markersEnabled() == oldMarkers);
        CHECK(st.wheelDiag.allowPersistentActions());
        input.onLButtonDown(st, bridge, tel, 10, 10);
        CHECK(st.cfg.uiLanguage == lmap::UiLanguage::En);
        CHECK(savedLanguage.load(st.iniPath) && savedLanguage.uiLanguage == lmap::UiLanguage::En);
        CHECK(bytes(st.data.progressPath) == beforeProgress);
        st.cfg.uiLanguage = oldLanguage;
        st.buttons = oldButtons;
        st.pinnedMarker = {};
        st.iniPath = oldIni;
        st.data.progressPath = oldProgress;
        std::filesystem::remove_all(dir);
        std::printf("[PASS] Language button works normally before/after read-only diagnostics; INI and progress unchanged during diagnostics\n");
    }

    // Module 7.2B: ABI wrapper mock (no game calls) and full data/controls integration.
    {
        auto saved = vh::api();
        vh::api().nativeInit = fakeInit;
        vh::api().nativePush64 = fakePush;
        vh::api().nativeCall = fakeCall;
        vh::api().nativeExists = fakeExists;
        fakeResult = 1;
        CHECK(vh::tryReadInt32Hash(lmap::pilot::kGetter, 0xFF358CCBu) == 1);
        CHECK(fakeNativeId == lmap::pilot::kGetter && fakeHash == 0xFF358CCBull && fakeCalls == 1);
        fakeResult = 0;
        CHECK(vh::tryReadInt32Hash(lmap::pilot::kGetter, 0x5ECD5D10u) == 0);
        fakeNullResult = true;
        CHECK(!vh::tryReadInt32Hash(lmap::pilot::kGetter, 0x5ECD5D10u));
        fakeNullResult = false;
        fakeHasNative = false;
        CHECK(!vh::tryReadInt32Hash(lmap::pilot::kGetter, 0x5ECD5D10u) && fakeCalls == 3);
        fakeHasNative = true;
        vh::api().nativePush64 = nullptr;
        CHECK(!vh::tryReadInt32Hash(lmap::pilot::kGetter, 0x5ECD5D10u) && fakeCalls == 3);
        vh::api().nativePush64 = fakePush;
        fakeResult = 7;
        CHECK(vh::tryReadInt32TwoHashes(lmap::pilot::kBookGetter, lmap::pilot::kBookCategory, lmap::pilot::kBookTotalSubcategory) == 7);
        CHECK(fakeNativeId==lmap::pilot::kBookGetter && fakePushCount==2 &&
              fakeFirstHash==0xA224761Eull && fakeHash==0 && fakeCalls==4);
        fakeResult = 6;
        CHECK(vh::tryReadInt32TwoHashes(lmap::pilot::kBookGetter, lmap::pilot::kBookCategory, lmap::pilot::kAmbientBookSubcategory)==6);
        CHECK(fakePushCount==2 && fakeFirstHash==0xA224761Eull && fakeHash==0xF00DFD81ull && fakeCalls==5);
        fakeResult = 1;
        CHECK(vh::tryReadInt32TwoHashes(lmap::pilot::kBookGetter, lmap::pilot::kBookCategory, lmap::pilot::kSwapBookSubcategory)==1);
        CHECK(fakePushCount==2 && fakeFirstHash==0xA224761Eull && fakeHash==0x8C65C9C9ull && fakeCalls==6);
        fakeResult = 0;
        CHECK(vh::tryReadInt32TwoHashes(lmap::pilot::kBookGetter, lmap::pilot::kBookCategory, 0)==0);
        fakeNullResult=true;
        CHECK(!vh::tryReadInt32TwoHashes(lmap::pilot::kBookGetter, lmap::pilot::kBookCategory, 0));
        fakeNullResult=false;
        fakeHasNative=false;
        CHECK(!vh::tryReadInt32TwoHashes(lmap::pilot::kBookGetter, lmap::pilot::kBookCategory, 0) && fakeCalls==8);
        fakeHasNative=true;
        vh::api().nativePush64=nullptr;
        CHECK(!vh::tryReadInt32TwoHashes(lmap::pilot::kBookGetter, lmap::pilot::kBookCategory, 0) && fakeCalls==8);
        vh::api() = saved;
        std::puts("[PASS] Read-only native wrapper separates null/missing from real zero");
    }
    {
        // Separate store and unique temporary files: no writes to project/game assets.
        lmap::OverlayAppState ps;
        CHECK(ps.data.loadAll(assetsDir));
        CHECK(ps.data.pilotValidMask().count() == 479);
        CHECK(ps.data.pilotGamerskyValidMask().count() == 474);
        CHECK(!ps.data.pilotGamerskyEnabled() && !ps.data.setPilotGamerskyEnabled(true));
        const auto dir = std::filesystem::temp_directory_path() /
            (L"LeonidaPilot-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()));
        std::filesystem::create_directories(dir);
        ps.iniPath = dir / "test.ini";
        ps.data.progressPath = dir / "progress.json";
        ps.cfg.uiLanguage = lmap::UiLanguage::Vi;
        ps.cfg.source = lmap::MapSource::MapGenie;
        ps.cfg.hideCollected = true;
        ps.data.progress.collected.clear();
        ps.data.progress.collected.insert("mg:1098047"); // pre-existing manual overlap
        ps.data.progress.collected.insert("gs:918925"); // manually collected unrelated source
        ps.data.mapgenie.recountCollected(ps.data.progress);
        ps.data.gamersky.recountCollected(ps.data.progress);
        CHECK(ps.cfg.save(ps.iniPath) && ps.data.progress.save(ps.data.progressPath));
        const auto bytes = [](const std::filesystem::path& p) {
            std::ifstream f(p, std::ios::binary); std::ostringstream b; b << f.rdbuf(); return b.str();
        };
        const auto initialIni = bytes(ps.iniPath), initialProgress = bytes(ps.data.progressPath);
        auto refFor = [&](int64_t id) {
            for (int i=0; i<static_cast<int>(ps.data.mapgenie.markers.size()); ++i)
                if (ps.data.mapgenie.markers[i].id == id) return lmap::MarkerRef{lmap::MapSource::MapGenie,i};
            return lmap::MarkerRef{};
        };
        const auto christian = refFor(1097958), santiago = refFor(1098047), woman = refFor(1098107);
        const auto carl = refFor(1098196), cleo = refFor(1091900);
        CHECK(christian.valid() && santiago.valid() && woman.valid() && carl.valid() && cleo.valid());
        CHECK(!ps.data.isCollected(christian) && ps.data.isCollected(santiago));
        int collected=0, total=0;
        ps.data.totalsFor(lmap::MapSource::MapGenie,collected,total);
        CHECK(collected == 1);
        lmap::InputController input;
        lmap::SharedBridge bridge;
        lmap::PlayerTelemetry tel{};
        ps.buttons = {{lmap::SET_GAME_SYNC_PILOT,{0,0,20,20}}};
        input.onLButtonDown(ps,bridge,tel,10,10);
        CHECK(ps.data.pilotSnapshot().enabled() && bridge.collectiblePilot.read().enabled());
        auto data = bridge.collectiblePilot.read();
        data.status = lmap::pilot::Status::Ready;
        data.counts = {1,1,1,1,1};
        CHECK(bridge.collectiblePilot.publish(data));
        ps.searchDirty = false;
        ps.updatePilot(bridge.collectiblePilot.read());
        CHECK(ps.searchDirty && ps.data.pilotAppliedCount() == 3);
        CHECK(ps.data.isCollected(christian) && ps.data.isCollected(santiago) && ps.data.isCollected(woman));
        CHECK(!ps.data.isCollected(carl) && !ps.data.isCollected(cleo));
        CHECK(!ps.data.progress.isCollected("mg:1097958"));
        ps.data.totalsFor(lmap::MapSource::MapGenie,collected,total);
        CHECK(collected == 3);
        CHECK(ps.data.getCategory(christian)->collectedCount == 1);
        ps.data.totalsFor(lmap::MapSource::Gamersky,collected,total);
        CHECK(collected == 1);
        std::vector<lmap::MarkerRef> hits;
        ps.data.search(lmap::MapSource::MapGenie,"Christian Delgado - Standard",0,0,true,hits);
        CHECK(std::find(hits.begin(),hits.end(),christian)==hits.end());
        ps.data.search(lmap::MapSource::MapGenie,"Christian Delgado - Standard",0,0,false,hits);
        CHECK(std::find(hits.begin(),hits.end(),christian)!=hits.end());
        CHECK(bytes(ps.iniPath)==initialIni && bytes(ps.data.progressPath)==initialProgress);
        CHECK(ps.data.toggleCollected(christian)); // manual action only; no double count
        CHECK(!ps.data.toggleCollected(christian));
        CHECK(ps.data.isCollected(christian));
        lmap::ProgressStore reloaded;
        CHECK(reloaded.load(ps.data.progressPath) && reloaded.collected == ps.data.progress.collected);
        CHECK(!reloaded.isCollected("mg:1097958") && reloaded.isCollected("mg:1098047"));
        const auto manualBytes = bytes(ps.data.progressPath);
        ps.data.totalsFor(lmap::MapSource::MapGenie,collected,total);
        CHECK(collected==3);
        // Simulate failure/zero. Manual overlap remains, even after disable.
        data.counts = {0,-1,0,1,1};
        CHECK(bridge.collectiblePilot.publish(data));
        ps.updatePilot(bridge.collectiblePilot.read());
        CHECK(!ps.data.isCollected(christian) && ps.data.isCollected(santiago));
        CHECK(!ps.data.isCollected(woman));
        ps.data.totalsFor(lmap::MapSource::MapGenie,collected,total);
        CHECK(collected==1);
        input.onLButtonDown(ps,bridge,tel,10,10);
        CHECK(!ps.data.pilotSnapshot().enabled() && !bridge.collectiblePilot.read().enabled());
        CHECK(!bridge.collectiblePilot.publish(data));
        CHECK(bytes(ps.iniPath)==initialIni && bytes(ps.data.progressPath)==manualBytes);
        input.onLButtonDown(ps,bridge,tel,10,10);
        ps.buttons = {{lmap::SET_GAME_SYNC_EXPANDED,{0,0,20,20}}};
        input.onLButtonDown(ps,bridge,tel,10,10);
        auto trial = bridge.collectiblePilot.read();
        CHECK(trial.expanded && trial.status == lmap::pilot::Status::Waiting);
        trial.status = lmap::pilot::Status::Ready;
        trial.counts.fill(1);
        CHECK(bridge.collectiblePilot.publish(trial));
        ps.updatePilot(trial);
        CHECK(ps.data.pilotAppliedCount() == 477);
        CHECK(ps.data.isCollected(carl) && ps.data.isCollected(cleo));
        CHECK(!ps.data.isCollected(refFor(1098175)) && !ps.data.isCollected(refFor(1091917)));
        CHECK(bytes(ps.iniPath)==initialIni && bytes(ps.data.progressPath)==manualBytes);
        const auto gsRefFor = [&](int64_t id) {
            for (int i=0; i<static_cast<int>(ps.data.gamersky.markers.size()); ++i)
                if (ps.data.gamersky.markers[i].id == id) return lmap::MarkerRef{lmap::MapSource::Gamersky,i};
            return lmap::MarkerRef{};
        };
        const auto gsChristian = gsRefFor(918925), gsLupin = gsRefFor(915737);
        const auto gsGeorgie = gsRefFor(917833), gsAimie = gsRefFor(915691);
        CHECK(gsChristian.valid() && gsLupin.valid() && gsGeorgie.valid() && gsAimie.valid());
        CHECK(!ps.data.isCollected(gsLupin) && ps.data.isCollected(gsChristian)); // manual only
        CHECK(!ps.data.pilotGamerskyEnabled() && ps.data.pilotGamerskyAppliedCount() == 0);
        ps.buttons = {{lmap::SET_GAME_SYNC_GAMERSKY,{0,0,20,20}}};
        const auto unchangedSnapshot = bridge.collectiblePilot.read();
        ps.searchDirty = false;
        input.onLButtonDown(ps,bridge,tel,10,10);
        CHECK(ps.searchDirty && ps.data.pilotGamerskyEnabled() && ps.data.pilotGamerskyAppliedCount() == 472);
        CHECK(bridge.collectiblePilot.read() == unchangedSnapshot);
        CHECK(ps.data.isGameCollected(*ps.data.getMarker(gsChristian)) && ps.data.isCollected(gsLupin));
        CHECK(!ps.data.isCollected(gsAimie) && !ps.data.isCollected(gsGeorgie));
        CHECK(ps.data.pilotEntryFor(*ps.data.getMarker(gsLupin)) == ps.data.pilotEntryFor(*ps.data.getMarker(refFor(1098133))));
        CHECK(ps.data.pilotAppliedCount() == 477); // unique MG slots, not sum of sources
        ps.data.totalsFor(lmap::MapSource::Gamersky,collected,total);
        CHECK(collected == 472 && total == 4652);
        ps.data.totalsFor(lmap::MapSource::Both,collected,total);
        CHECK(collected == 949 && total == 8908); // explicitly marker count
        const auto* gsMarker = ps.data.getMarker(gsLupin);
        CHECK(gsMarker != nullptr);
        ps.data.search(lmap::MapSource::Gamersky,gsMarker->title,0,0,true,hits);
        CHECK(std::find(hits.begin(),hits.end(),gsLupin)==hits.end());
        ps.data.search(lmap::MapSource::Both,gsMarker->title,0,0,false,hits);
        CHECK(std::find(hits.begin(),hits.end(),gsLupin)!=hits.end());
        CHECK(bytes(ps.iniPath)==initialIni && bytes(ps.data.progressPath)==manualBytes);
        input.onLButtonDown(ps,bridge,tel,10,10);
        CHECK(!ps.data.pilotGamerskyEnabled() && ps.data.pilotAppliedCount() == 477);
        CHECK(!ps.data.isCollected(gsLupin) && ps.data.isCollected(gsChristian));
        CHECK(bridge.collectiblePilot.read() == unchangedSnapshot);
        ps.data.totalsFor(lmap::MapSource::Gamersky,collected,total);
        CHECK(collected == 1);
        input.onLButtonDown(ps,bridge,tel,10,10);
        CHECK(ps.data.pilotGamerskyAppliedCount() == 472);
        // Returning to verified-only mode must disable GS without writing files.
        ps.buttons = {{lmap::SET_GAME_SYNC_EXPANDED,{0,0,20,20}}};
        input.onLButtonDown(ps,bridge,tel,10,10);
        CHECK(!ps.data.pilotGamerskyEnabled() && !ps.data.pilotSnapshot().expanded);
        CHECK(ps.data.pilotGamerskyAppliedCount() == 0 && ps.data.isCollected(gsChristian));
        CHECK(!ps.data.isCollected(gsLupin));
        CHECK(bytes(ps.iniPath)==initialIni && bytes(ps.data.progressPath)==manualBytes);
        ps.buttons = {{lmap::SET_GAME_SYNC_PILOT,{0,0,20,20}}};
        input.onLButtonDown(ps,bridge,tel,10,10);
        CHECK(!ps.data.pilotSnapshot().enabled() && ps.data.pilotAppliedCount() == 0);
        // Diagnostic mode blocks pilot toggle, as with normal persistent settings.
        ps.wheelDiag.begin(true);
        input.onLButtonDown(ps,bridge,tel,10,10);
        CHECK(!bridge.collectiblePilot.read().enabled());
        ps.wheelDiag.end();

        // Module 7.2E: independently enable MG location seed/trial and GS locations.
        using lmap::pilot::LocationMode;
        CHECK(ps.data.pilotLocationValidMask().count() == 94);
        CHECK(ps.data.pilotGsLocationValidMask().count() == 89);
        const auto badger = refFor(1091637), gsBadger = gsRefFor(917796);
        const auto secondSite = refFor(lmap::pilot::kLocations[1].id);
        CHECK(badger.valid() && gsBadger.valid() && secondSite.valid());
        CHECK(!ps.data.setPilotGsLocationsEnabled(true));
        ps.buttons = {{lmap::SET_GAME_SYNC_LOCATIONS,{0,0,20,20}}};
        input.onLButtonDown(ps,bridge,tel,10,10);
        CHECK(!bridge.collectiblePilot.read().enabled());
        ps.buttons = {{lmap::SET_GAME_SYNC_PILOT,{0,0,20,20}}};
        input.onLButtonDown(ps,bridge,tel,10,10);
        ps.buttons = {{lmap::SET_GAME_SYNC_LOCATIONS,{0,0,20,20}}};
        input.onLButtonDown(ps,bridge,tel,10,10);
        auto sites = bridge.collectiblePilot.read();
        CHECK(sites.locationMode == LocationMode::Verified && !sites.expanded);
        sites.status = lmap::pilot::Status::Ready;
        sites.counts.fill(1);
        sites.locationCounts.fill(1); // inactive slots must remain unapplied
        CHECK(bridge.collectiblePilot.publish(sites));
        ps.updatePilot(sites);
        CHECK(ps.data.pilotAppliedCount() == 3 && ps.data.pilotLocationAppliedCount() == 1);
        CHECK(ps.data.isCollected(badger) && !ps.data.isCollected(secondSite) && !ps.data.isCollected(gsBadger));
        ps.data.totalsFor(lmap::MapSource::MapGenie,collected,total);
        CHECK(collected == 4 && total == 4256);
        ps.data.search(lmap::MapSource::MapGenie,"Badger R&D Tower",0,0,true,hits);
        CHECK(std::find(hits.begin(),hits.end(),badger)==hits.end());
        ps.data.search(lmap::MapSource::MapGenie,"Badger R&D Tower",0,0,false,hits);
        CHECK(std::find(hits.begin(),hits.end(),badger)!=hits.end());
        auto invalidMarker = *ps.data.getMarker(badger);
        invalidMarker.title += "bad";
        CHECK(!ps.data.isGameCollected(invalidMarker));
        CHECK(!ps.data.setPilotGsLocationsEnabled(true));
        ps.wheelDiag.begin(true);
        input.onLButtonDown(ps,bridge,tel,10,10);
        CHECK(bridge.collectiblePilot.read() == sites);
        ps.wheelDiag.end();
        input.onLButtonDown(ps,bridge,tel,10,10);
        auto locTrial = bridge.collectiblePilot.read();
        CHECK(locTrial.locationMode == LocationMode::Trial && !bridge.collectiblePilot.publish(sites));
        locTrial.status = lmap::pilot::Status::Ready;
        locTrial.counts.fill(1); locTrial.locationCounts.fill(1);
        CHECK(bridge.collectiblePilot.publish(locTrial));
        ps.updatePilot(locTrial);
        CHECK(ps.data.pilotAppliedCount() == 3 && ps.data.pilotLocationAppliedCount() == 94);
        CHECK(!ps.data.pilotGsLocationsEnabled() && !ps.data.isCollected(gsBadger));
        ps.buttons = {{lmap::SET_GAME_SYNC_GS_LOCATIONS,{0,0,20,20}}};
        input.onLButtonDown(ps,bridge,tel,10,10);
        CHECK(ps.data.pilotGsLocationsEnabled() && ps.data.pilotGsLocationAppliedCount()==89);
        CHECK(ps.data.isCollected(gsBadger) && bridge.collectiblePilot.read()==locTrial);
        CHECK(ps.data.pilotGamerskyAppliedCount()==0);
        ps.data.totalsFor(lmap::MapSource::Both,collected,total);
        CHECK(collected==187 && total==8908); // 3+94 MG, 1 manual+89 GS
        input.onLButtonDown(ps,bridge,tel,10,10);
        CHECK(!ps.data.isCollected(gsBadger) && ps.data.isCollected(badger));
        CHECK(bridge.collectiblePilot.read()==locTrial);
        input.onLButtonDown(ps,bridge,tel,10,10);
        CHECK(ps.data.pilotGsLocationAppliedCount()==89);
        CHECK(bytes(ps.iniPath)==initialIni && bytes(ps.data.progressPath)==manualBytes);
        CHECK(ps.data.toggleCollected(badger)); // user manual mark overlaps game state
        const auto locManualBytes = bytes(ps.data.progressPath);
        locTrial.locationCounts[0] = lmap::pilot::kUnknown;
        CHECK(bridge.collectiblePilot.publish(locTrial));
        ps.updatePilot(locTrial);
        CHECK(ps.data.isCollected(badger) && !ps.data.isGameCollected(*ps.data.getMarker(badger)));
        CHECK(!ps.data.isCollected(gsBadger) && ps.data.pilotLocationAppliedCount()==93);
        ps.buttons = {{lmap::SET_GAME_SYNC_LOCATIONS,{0,0,20,20}}};
        input.onLButtonDown(ps,bridge,tel,10,10);
        CHECK(!ps.data.pilotGsLocationsEnabled() && ps.data.pilotLocationAppliedCount()==0);
        CHECK(ps.data.isCollected(badger) && !ps.data.isCollected(secondSite));
        CHECK(bytes(ps.iniPath)==initialIni && bytes(ps.data.progressPath)==locManualBytes);
        ps.buttons = {{lmap::SET_GAME_SYNC_PILOT,{0,0,20,20}}};
        input.onLButtonDown(ps,bridge,tel,10,10);
        CHECK(!ps.data.pilotSnapshot().enabled() && !ps.data.pilotGsLocationsEnabled());
        CHECK(ps.data.isCollected(badger));
        CHECK(bytes(ps.iniPath)==initialIni && bytes(ps.data.progressPath)==locManualBytes);
        // Module 7.2F: independent Kenton seed/trial and explicit GS identities.
        using lmap::pilot::TreasureMode;
        CHECK(ps.data.pilotTreasureValidMask().count()==41);
        CHECK(ps.data.pilotGsTreasureValidMask().count()==41);
        const auto plate = refFor(1098853), glove = refFor(1098851);
        const auto gsPlate = gsRefFor(920012), gsGlove = gsRefFor(920010);
        const auto thirdTreasure = refFor(lmap::pilot::kTreasures[2].id);
        const auto excludedTreasure = refFor(1098867), gsExcludedTreasure = gsRefFor(920026);
        CHECK(plate.valid() && glove.valid() && gsPlate.valid() && gsGlove.valid() &&
              thirdTreasure.valid() && excludedTreasure.valid() && gsExcludedTreasure.valid());
        CHECK(!ps.data.setPilotGsTreasuresEnabled(true));
        ps.buttons = {{lmap::SET_GAME_SYNC_TREASURES,{0,0,20,20}}};
        input.onLButtonDown(ps,bridge,tel,10,10);
        CHECK(!bridge.collectiblePilot.read().enabled());
        ps.buttons = {{lmap::SET_GAME_SYNC_PILOT,{0,0,20,20}}};
        input.onLButtonDown(ps,bridge,tel,10,10);
        ps.buttons = {{lmap::SET_GAME_SYNC_TREASURES,{0,0,20,20}}};
        input.onLButtonDown(ps,bridge,tel,10,10);
        auto treasureSeed = bridge.collectiblePilot.read();
        CHECK(treasureSeed.treasureMode==TreasureMode::Seeds);
        treasureSeed.status=lmap::pilot::Status::Ready;
        treasureSeed.counts.fill(1); treasureSeed.treasureCounts.fill(1);
        CHECK(bridge.collectiblePilot.publish(treasureSeed));
        ps.updatePilot(treasureSeed);
        CHECK(ps.data.pilotAppliedCount()==3 && ps.data.pilotTreasureAppliedCount()==2);
        CHECK(ps.data.isCollected(plate) && ps.data.isCollected(glove) && !ps.data.isCollected(thirdTreasure));
        CHECK(!ps.data.isCollected(gsPlate) && !ps.data.isCollected(excludedTreasure));
        CHECK(!ps.data.setPilotGsTreasuresEnabled(true));
        ps.data.search(lmap::MapSource::MapGenie,"Ceremonial Plate",0,0,true,hits);
        CHECK(std::find(hits.begin(),hits.end(),plate)==hits.end());
        ps.data.search(lmap::MapSource::MapGenie,"Ceremonial Plate",0,0,false,hits);
        CHECK(std::find(hits.begin(),hits.end(),plate)!=hits.end());
        auto alteredTreasure=*ps.data.getMarker(plate); alteredTreasure.title+="wrong";
        CHECK(!ps.data.isGameCollected(alteredTreasure));
        ps.wheelDiag.begin(true);
        input.onLButtonDown(ps,bridge,tel,10,10);
        CHECK(bridge.collectiblePilot.read()==treasureSeed);
        ps.wheelDiag.end();
        input.onLButtonDown(ps,bridge,tel,10,10);
        auto treasureTrial=bridge.collectiblePilot.read();
        CHECK(treasureTrial.treasureMode==TreasureMode::Trial && !bridge.collectiblePilot.publish(treasureSeed));
        // Enable location seed independently while keeping Kenton trial.
        ps.buttons = {{lmap::SET_GAME_SYNC_LOCATIONS,{0,0,20,20}}};
        input.onLButtonDown(ps,bridge,tel,10,10);
        treasureTrial=bridge.collectiblePilot.read();
        CHECK(treasureTrial.locationMode==LocationMode::Verified && treasureTrial.treasureMode==TreasureMode::Trial);
        treasureTrial.status=lmap::pilot::Status::Ready;
        treasureTrial.counts.fill(1); treasureTrial.locationCounts.fill(1); treasureTrial.treasureCounts.fill(1);
        CHECK(bridge.collectiblePilot.publish(treasureTrial));
        ps.updatePilot(treasureTrial);
        CHECK(ps.data.pilotAppliedCount()==3 && ps.data.pilotLocationAppliedCount()==1 && ps.data.pilotTreasureAppliedCount()==41);
        CHECK(ps.data.isCollected(thirdTreasure) && !ps.data.isCollected(excludedTreasure));
        ps.data.totalsFor(lmap::MapSource::MapGenie,collected,total);
        CHECK(collected==45 && total==4256);
        ps.buttons = {{lmap::SET_GAME_SYNC_GS_TREASURES,{0,0,20,20}}};
        ps.searchDirty=false;
        input.onLButtonDown(ps,bridge,tel,10,10);
        CHECK(ps.searchDirty && ps.data.pilotGsTreasuresEnabled() && ps.data.pilotGsTreasureAppliedCount()==41);
        CHECK(ps.data.isCollected(gsPlate) && ps.data.isCollected(gsGlove) && !ps.data.isCollected(gsExcludedTreasure));
        CHECK(!ps.data.pilotGsLocationsEnabled() && !ps.data.pilotGamerskyEnabled());
        CHECK(bridge.collectiblePilot.read()==treasureTrial);
        ps.data.totalsFor(lmap::MapSource::Both,collected,total);
        CHECK(collected==87 && total==8908); // MG45 + GS41 + preexisting GS manual
        input.onLButtonDown(ps,bridge,tel,10,10);
        CHECK(!ps.data.isCollected(gsPlate) && ps.data.isCollected(plate));
        CHECK(bridge.collectiblePilot.read()==treasureTrial);
        input.onLButtonDown(ps,bridge,tel,10,10);
        CHECK(bytes(ps.iniPath)==initialIni && bytes(ps.data.progressPath)==locManualBytes);
        CHECK(ps.data.toggleCollected(plate));
        const auto treasureManualBytes=bytes(ps.data.progressPath);
        treasureTrial.treasureCounts[1]=lmap::pilot::kUnknown;
        CHECK(bridge.collectiblePilot.publish(treasureTrial));
        ps.updatePilot(treasureTrial);
        CHECK(ps.data.isCollected(plate) && !ps.data.isGameCollected(*ps.data.getMarker(plate)));
        CHECK(!ps.data.isCollected(gsPlate) && ps.data.pilotTreasureAppliedCount()==40);
        // 7.2H: split counter-only books must never enter either source's marker progress.
        ps.data.totalsFor(lmap::MapSource::Both,collected,total);
        const int totalBeforeBooks=collected, markerTotalBeforeBooks=total;
        ps.activeTab=lmap::MenuTab::Settings;
        ps.rebuildMenuRows(tel);
        CHECK(std::count_if(ps.menuRows.begin(),ps.menuRows.end(),[](const auto& r) {
            return r.kind==lmap::MenuListRow::Kind::SettingItem && r.settingId==lmap::SET_GAME_SYNC_BOOK_COUNT;
        })==1);
        ps.buttons = {{lmap::SET_GAME_SYNC_BOOK_COUNT,{0,0,20,20}}};
        ps.wheelDiag.begin(true);
        input.onLButtonDown(ps,bridge,tel,10,10);
        CHECK(bridge.collectiblePilot.read()==treasureTrial);
        ps.wheelDiag.end();
        input.onLButtonDown(ps,bridge,tel,10,10);
        auto bookSnapshot=bridge.collectiblePilot.read();
        CHECK(bookSnapshot.bookCountEnabled && bookSnapshot.booksRead()==lmap::pilot::kUnknown);
        CHECK(bookSnapshot.positiveMask()==treasureTrial.positiveMask() &&
              bookSnapshot.locationPositiveMask()==treasureTrial.locationPositiveMask() &&
              bookSnapshot.treasurePositiveMask()==treasureTrial.treasurePositiveMask());
        CHECK(!bridge.collectiblePilot.publish(treasureTrial));
        CHECK(ps.data.pilotGsTreasuresEnabled());
        bookSnapshot.books={7,6,1};
        CHECK(bridge.collectiblePilot.publish(bookSnapshot));
        ps.searchDirty=false;
        ps.updatePilot(bookSnapshot);
        CHECK(ps.data.pilotSnapshot().booksRead()==7 && ps.data.pilotSnapshot().ambientBooksRead()==6 &&
              ps.data.pilotSnapshot().swapBooksRead()==1 && !ps.searchDirty);
        ps.data.totalsFor(lmap::MapSource::Both,collected,total);
        CHECK(collected==totalBeforeBooks && total==markerTotalBeforeBooks);
        int mgBooks=0, gsBooks=0, mgSwaps=0, gsSwaps=0;
        for (const auto& m:ps.data.mapgenie.markers) {
            if (m.catId==29120 || m.catId==29093) {
                CHECK(!ps.data.isGameCollected(m));
                if (m.catId==29120) ++mgBooks; else ++mgSwaps;
            }
        }
        for (const auto& m:ps.data.gamersky.markers) {
            if (m.catId==10299 || m.catId==10300) {
                CHECK(!ps.data.isGameCollected(m));
                if (m.catId==10299) ++gsBooks; else ++gsSwaps;
            }
        }
        CHECK(mgBooks==60 && gsBooks==57 && mgSwaps==7 && gsSwaps==7);
        bookSnapshot.books={34,27,7}; // Even complete groups cannot hide ambiguous marker identities.
        CHECK(bridge.collectiblePilot.publish(bookSnapshot));
        ps.updatePilot(bookSnapshot);
        CHECK(ps.data.pilotSnapshot().booksRead()==34 && ps.data.pilotSnapshot().ambientBooksRead()==27 &&
              ps.data.pilotSnapshot().swapBooksRead()==7 && !ps.searchDirty);
        ps.data.totalsFor(lmap::MapSource::Both,collected,total);
        CHECK(collected==totalBeforeBooks && total==markerTotalBeforeBooks);
        input.onLButtonDown(ps,bridge,tel,10,10);
        CHECK(!ps.data.pilotSnapshot().bookCountEnabled && ps.data.pilotSnapshot().booksRead()==lmap::pilot::kUnknown);
        CHECK(ps.data.pilotGsTreasuresEnabled() && ps.data.pilotTreasureAppliedCount()==40);
        CHECK(!bridge.collectiblePilot.publish(bookSnapshot));
        CHECK(bytes(ps.iniPath)==initialIni && bytes(ps.data.progressPath)==treasureManualBytes);
        std::puts("[PASS] 7.2H split book count control, source totals, 131 manual-only book/swap markers and file isolation");
        // 7.2I: two reviewed samples in the real datasets, group count not a mask.
        CHECK(ps.data.pilotFlamingoValidMask().count()==lmap::pilot::kFlamingos.size() && ps.data.pilotGsFlamingoValidMask().count()==lmap::pilot::kFlamingoPairs.size());
        const auto flame119=refFor(1099602), flame124=refFor(1099607);
        const auto gsFlame119=gsRefFor(918472), gsFlame124=gsRefFor(918149);
        CHECK(flame119.valid() && flame124.valid() && gsFlame119.valid() && gsFlame124.valid());
        CHECK(!ps.data.isCollected(flame119) && !ps.data.isCollected(flame124));
        ps.data.totalsFor(lmap::MapSource::Both,collected,total);
        const int beforeFlames=collected, allMarkers=total;
        ps.buttons = {{lmap::SET_GAME_SYNC_FLAMINGOS,{0,0,20,20}}};
        const auto beforeFlameToggle=bridge.collectiblePilot.read();
        ps.wheelDiag.begin(true);
        input.onLButtonDown(ps,bridge,tel,10,10);
        CHECK(bridge.collectiblePilot.read()==beforeFlameToggle);
        ps.wheelDiag.end();
        input.onLButtonDown(ps,bridge,tel,10,10);
        auto flames=bridge.collectiblePilot.read();
        CHECK(flames.flamingoEnabled && flames.flamingosFound()==lmap::pilot::kUnknown);
        CHECK(flames.positiveMask()==beforeFlameToggle.positiveMask() &&
              flames.locationPositiveMask()==beforeFlameToggle.locationPositiveMask() &&
              flames.treasurePositiveMask()==beforeFlameToggle.treasurePositiveMask());
        CHECK(!bridge.collectiblePilot.publish(beforeFlameToggle));
        flames.flamingoCounts.fill(lmap::pilot::kUnknown);
        flames.flamingoCounts[0]=flames.flamingoCounts[1]=1; flames.flamingoTotal=2;
        CHECK(bridge.collectiblePilot.publish(flames));
        ps.searchDirty=false;
        ps.updatePilot(flames);
        CHECK(ps.searchDirty && ps.data.pilotFlamingoAppliedCount()==2 && ps.data.pilotGsFlamingoAppliedCount()==2);
        CHECK(ps.data.isCollected(flame119) && ps.data.isCollected(flame124) &&
              ps.data.isCollected(gsFlame119) && ps.data.isCollected(gsFlame124));
        ps.data.totalsFor(lmap::MapSource::Both,collected,total);
        CHECK(collected==beforeFlames+4 && total==allMarkers);
        ps.data.search(lmap::MapSource::MapGenie,"Cocaine Flamingo 119",0,0,true,hits);
        CHECK(std::find(hits.begin(),hits.end(),flame119)==hits.end());
        ps.data.search(lmap::MapSource::MapGenie,"Cocaine Flamingo 119",0,0,false,hits);
        CHECK(std::find(hits.begin(),hits.end(),flame119)!=hits.end());
        auto alteredFlame=*ps.data.getMarker(flame119); alteredFlame.title+="wrong";
        CHECK(!ps.data.isGameCollected(alteredFlame));
        auto alteredGsFlame=*ps.data.getMarker(gsFlame119); alteredGsFlame.progressKey+="wrong";
        CHECK(!ps.data.isGameCollected(alteredGsFlame));
        flames.flamingoTotal=125;
        CHECK(bridge.collectiblePilot.publish(flames));
        ps.searchDirty=false;
        ps.updatePilot(flames);
        CHECK(!ps.searchDirty);
        int mgFlames=0,gsFlames=0,mgPositive=0,gsPositive=0;
        for (const auto& m:ps.data.mapgenie.markers) if(m.catId==29182) {
            ++mgFlames; if(ps.data.isGameCollected(m)) ++mgPositive;
        }
        for (const auto& m:ps.data.gamersky.markers) if(m.catId==10303) {
            ++gsFlames; if(ps.data.isGameCollected(m)) ++gsPositive;
        }
        CHECK(mgFlames==125 && gsFlames==125 && mgPositive==2 && gsPositive==2);
        ps.data.totalsFor(lmap::MapSource::Both,collected,total);
        CHECK(collected==beforeFlames+4 && total==allMarkers);
        CHECK(bytes(ps.iniPath)==initialIni && bytes(ps.data.progressPath)==treasureManualBytes);
        input.onLButtonDown(ps,bridge,tel,10,10);
        CHECK(!ps.data.pilotSnapshot().flamingoEnabled && !bridge.collectiblePilot.publish(flames));
        CHECK(!ps.data.isCollected(flame119) && !ps.data.isCollected(gsFlame124));
        CHECK(ps.data.pilotGsTreasuresEnabled() && ps.data.pilotTreasureAppliedCount()==40);
        ps.data.totalsFor(lmap::MapSource::Both,collected,total);
        CHECK(collected==beforeFlames && total==allMarkers);
        CHECK(bytes(ps.iniPath)==initialIni && bytes(ps.data.progressPath)==treasureManualBytes);
        std::puts("[PASS] 7.2I two MG/GS samples, other marker states not inferred, group totals independent, UI toggle and file isolation");

        ps.buttons = {{lmap::SET_GAME_SYNC_TREASURES,{0,0,20,20}}};
        input.onLButtonDown(ps,bridge,tel,10,10);
        CHECK(!ps.data.pilotGsTreasuresEnabled() && ps.data.pilotTreasureAppliedCount()==0);
        CHECK(ps.data.pilotSnapshot().locationMode==LocationMode::Verified);
        CHECK(ps.data.isCollected(plate) && !ps.data.isCollected(glove) && !ps.data.isCollected(thirdTreasure));
        CHECK(bytes(ps.iniPath)==initialIni && bytes(ps.data.progressPath)==treasureManualBytes);
        ps.buttons = {{lmap::SET_GAME_SYNC_PILOT,{0,0,20,20}}};
        input.onLButtonDown(ps,bridge,tel,10,10);
        CHECK(!ps.data.pilotSnapshot().enabled() && !ps.data.pilotGsTreasuresEnabled());
        CHECK(bytes(ps.iniPath)==initialIni && bytes(ps.data.progressPath)==treasureManualBytes);
        std::puts("[PASS] 7.2F Kenton seed/trial & GS opt-in, search, counts, manual union and file isolation");
        // 7.2K: full dataset coverage is independent of the mode, and never
        // marks missing identities. One explicit enable selects all trial groups.
        using lmap::SyncCoverage;
        const auto audit = [&](const auto& dataset, size_t mapped, size_t countOnly) {
            std::array<size_t,4> counts{};
            for (const auto& m : dataset.markers)
                ++counts[static_cast<size_t>(ps.data.syncCoverage(m))];
            return counts[static_cast<size_t>(SyncCoverage::Mapped)] == mapped &&
                counts[static_cast<size_t>(SyncCoverage::GroupCountOnly)] == countOnly &&
                counts[static_cast<size_t>(SyncCoverage::DiagnosticOnly)] == 2 &&
                counts[static_cast<size_t>(SyncCoverage::ManualOnly)] + mapped + countOnly + 2 == dataset.markers.size();
        };
        CHECK(audit(ps.data.mapgenie,635,400) && audit(ps.data.gamersky,625,411));
        const auto alias=refFor(1098181), gsAlias=gsRefFor(919799);
        CHECK(alias.valid() && gsAlias.valid());
        CHECK(ps.data.syncCoverage(*ps.data.getMarker(alias))==SyncCoverage::Mapped);
        const auto green=refFor(1098182), gsGreen=gsRefFor(918778);
        const auto silver=refFor(1098183), gsSilver=gsRefFor(918434);
        CHECK(green.valid() && gsGreen.valid() && silver.valid() && gsSilver.valid());
        const auto* greenMarker=ps.data.getMarker(green);
        const auto* gsGreenMarker=ps.data.getMarker(gsGreen);
        const auto* silverMarker=ps.data.getMarker(silver);
        const auto* gsSilverMarker=ps.data.getMarker(gsSilver);
        CHECK(greenMarker && gsGreenMarker && silverMarker && gsSilverMarker);
        for (const auto* m : {greenMarker, gsGreenMarker, silverMarker, gsSilverMarker})
            CHECK(ps.data.syncCoverage(*m)==SyncCoverage::Mapped);
        CHECK(ps.data.syncCoverage(*ps.data.getMarker(refFor(1091905)))==SyncCoverage::ManualOnly);
        // Coverage describes the catalog even with the pilot OFF, but GS slots
        // are deliberately inaccessible until expansion and GS opt-in are ON.
        CHECK(!ps.data.pilotSnapshot().enabled() && !ps.data.pilotGamerskyEnabled());
        const int greenSlot=ps.data.pilotEntryFor(*greenMarker);
        const int silverSlot=ps.data.pilotEntryFor(*silverMarker);
        CHECK(greenSlot>=0 && silverSlot>=0 && greenSlot!=silverSlot);
        CHECK(ps.data.pilotEntryFor(*gsGreenMarker)==-1);
        CHECK(ps.data.pilotEntryFor(*gsSilverMarker)==-1);
        for (const auto* m : {greenMarker, gsGreenMarker, silverMarker, gsSilverMarker})
            CHECK(!ps.data.isGameCollected(*m));
        const auto beforeBulk=bridge.collectiblePilot.read();
        ps.buttons={{lmap::SET_GAME_SYNC_ALL_SUPPORTED,{0,0,20,20}}};
        ps.wheelDiag.begin(true);
        input.onLButtonDown(ps,bridge,tel,10,10);
        CHECK(bridge.collectiblePilot.read()==beforeBulk);
        ps.wheelDiag.end();
        input.onLButtonDown(ps,bridge,tel,10,10);
        auto bulk=bridge.collectiblePilot.read();
        CHECK(bulk.allSupportedEnabled() && bulk.generation==beforeBulk.generation+1 && bulk.scanTargetCount()==681);
        CHECK(ps.data.pilotGamerskyEnabled() && ps.data.pilotGsLocationsEnabled() && ps.data.pilotGsTreasuresEnabled());
        CHECK(ps.data.pilotEntryFor(*greenMarker)==greenSlot && ps.data.pilotEntryFor(*gsGreenMarker)==greenSlot);
        CHECK(ps.data.pilotEntryFor(*silverMarker)==silverSlot && ps.data.pilotEntryFor(*gsSilverMarker)==silverSlot);
        for (const auto* m : {greenMarker, gsGreenMarker, silverMarker, gsSilverMarker})
            CHECK(!ps.data.isGameCollected(*m));
        CHECK(!ps.data.isGameCollected(*ps.data.getMarker(alias)));
        bulk.status=lmap::pilot::Status::Ready; bulk.counts.fill(1);
        bulk.locationCounts.fill(1); bulk.treasureCounts.fill(1); bulk.flamingoCounts.fill(1);
        bulk.flamingoResearchCounts.fill(1);
        bulk.books={34,27,7}; bulk.flamingoTotal=125; bulk.explorationCounts={4,2,4,3}; bulk.explorationItemCounts.fill(1); bulk.aholTotal=3;
        CHECK(bridge.collectiblePilot.publish(bulk)); ps.updatePilot(bulk);
        CHECK(ps.data.isGameCollected(*ps.data.getMarker(alias)) && ps.data.isGameCollected(*ps.data.getMarker(gsAlias)));
        for (const auto* m : {greenMarker, gsGreenMarker, silverMarker, gsSilverMarker})
            CHECK(ps.data.isGameCollected(*m));
        std::puts("[PASS] 7.2N Taufua pair coverage OFF, slot identity after GS opt-in, and positive state after Ready");
        CHECK(audit(ps.data.mapgenie,635,400) && audit(ps.data.gamersky,625,411));
        CHECK(ps.data.pilotSnapshot().flamingoResearchKnown()==35 && ps.data.pilotSnapshot().flamingoResearchOnes()==35);
        // 7.2V: guard applies only to four probe-backed slots.
        auto guardedFlames=bulk; guardedFlames.flamingoTotal=14;
        CHECK(bridge.collectiblePilot.publish(guardedFlames)); ps.updatePilot(guardedFlames);
        CHECK(ps.data.pilotFlamingoAppliedCount()==11 && ps.data.pilotGsFlamingoAppliedCount()==11);
        for (size_t i=lmap::pilot::kFlamingoLegacyCount; i<lmap::pilot::kFlamingos.size(); ++i) {
            const auto ref=refFor(lmap::pilot::kFlamingos[i].id);
            CHECK(ref.valid() && !ps.data.isGameCollected(*ps.data.getMarker(ref)));
        }
        CHECK(bridge.collectiblePilot.publish(bulk)); ps.updatePilot(bulk);
        CHECK(ps.data.pilotFlamingoAppliedCount()==15 && ps.data.pilotGsFlamingoAppliedCount()==15);
        const auto route82=refFor(1099565), gsRoute82=gsRefFor(918787);
        CHECK(route82.valid() && gsRoute82.valid());
        CHECK(ps.data.isGameCollected(*ps.data.getMarker(route82)) && ps.data.isGameCollected(*ps.data.getMarker(gsRoute82)));
        auto noRoute82=bulk; noRoute82.flamingoCounts[14]=0; noRoute82.flamingoTotal=20;
        CHECK(bridge.collectiblePilot.publish(noRoute82)); ps.updatePilot(noRoute82);
        CHECK(!ps.data.isGameCollected(*ps.data.getMarker(route82)) && !ps.data.isGameCollected(*ps.data.getMarker(gsRoute82)));
        CHECK(ps.data.pilotFlamingoAppliedCount()==14 && ps.data.pilotGsFlamingoAppliedCount()==14);
        CHECK(bridge.collectiblePilot.publish(bulk)); ps.updatePilot(bulk);
        for (const auto& probe : lmap::pilot::kFlamingoResearch) {
            const auto ref=refFor(probe.id);
            CHECK(ref.valid() && ps.data.syncCoverage(*ps.data.getMarker(ref))==SyncCoverage::GroupCountOnly);
            CHECK(!ps.data.isGameCollected(*ps.data.getMarker(ref)));
        }
        for (const auto* ds : {&ps.data.mapgenie,&ps.data.gamersky})
            for (const auto& m : ds->markers)
                CHECK(ps.data.isGameCollected(m)==(ps.data.syncCoverage(m)==SyncCoverage::Mapped));
        input.onLButtonDown(ps,bridge,tel,10,10);
        CHECK(bridge.collectiblePilot.read()==bulk);
        CHECK(ps.data.pilotSnapshot().explorationFound(0)==4 && ps.data.pilotSnapshot().explorationFound(1)==2 &&
              ps.data.pilotSnapshot().explorationFound(2)==4 && ps.data.pilotSnapshot().explorationFound(3)==3);
        CHECK(ps.data.pilotExplorationValidMask().all() && ps.data.pilotGsExplorationValidMask().all());
        CHECK(ps.data.pilotExplorationAppliedCount()==8 && ps.data.pilotGsExplorationAppliedCount()==8);
        for (const auto& e : lmap::pilot::kExplorationItems) {
            const auto ref=refFor(e.id);
            CHECK(ref.valid() && ps.data.isGameCollected(*ps.data.getMarker(ref)));
            auto wrong=*ps.data.getMarker(ref); wrong.title+="wrong";
            CHECK(!ps.data.isGameCollected(wrong));
        }
        for (const auto& p : lmap::pilot::kExplorationPairs) {
            const auto ref=gsRefFor(p.gsId);
            CHECK(ref.valid() && ps.data.isGameCollected(*ps.data.getMarker(ref)));
        }
        CHECK(!ps.data.isGameCollected(*ps.data.getMarker(refFor(1098794))));
        for (int playlistId : {1091852,1091854,1091855,1091856}) {
            const auto ref=refFor(playlistId);
            CHECK(ref.valid() && ps.data.isGameCollected(*ps.data.getMarker(ref)));
        }
        CHECK(!ps.data.isGameCollected(*ps.data.getMarker(gsRefFor(919925))));
        ps.data.totalsFor(lmap::MapSource::Both,collected,total);
        const int beforeExplorationToggle = collected;
        ps.buttons={{lmap::SET_GAME_SYNC_EXPLORATION_COUNTS,{0,0,20,20}}};
        ps.wheelDiag.begin(true);
        input.onLButtonDown(ps,bridge,tel,10,10);
        CHECK(bridge.collectiblePilot.read()==bulk);
        ps.wheelDiag.end();
        ps.searchDirty=false;
        input.onLButtonDown(ps,bridge,tel,10,10);
        const auto explorationOff=bridge.collectiblePilot.read();
        CHECK(!explorationOff.explorationCountsEnabled && explorationOff.explorationFound(0)==lmap::pilot::kUnknown);
        CHECK(explorationOff.positiveMask()==bulk.positiveMask() &&
            explorationOff.locationPositiveMask()==bulk.locationPositiveMask() &&
            explorationOff.treasurePositiveMask()==bulk.treasurePositiveMask() &&
            explorationOff.flamingoPositiveMask()==bulk.flamingoPositiveMask() &&
            explorationOff.aholFound()==3 && explorationOff.books==bulk.books && explorationOff.flamingoTotal==bulk.flamingoTotal);
        CHECK(ps.searchDirty && explorationOff.explorationPositiveMask().none() && !bridge.collectiblePilot.publish(bulk));
        ps.data.totalsFor(lmap::MapSource::Both,collected,total);
        CHECK(collected==beforeExplorationToggle-16);
        ps.searchDirty=false;
        input.onLButtonDown(ps,bridge,tel,10,10);
        CHECK(bridge.collectiblePilot.read().explorationCountsEnabled && !ps.searchDirty);
        CHECK(ps.data.isGameCollected(*ps.data.getMarker(alias)));
        CHECK(bridge.collectiblePilot.read().explorationPositiveMask().none());
        auto explorationOn=bridge.collectiblePilot.read();
        explorationOn.explorationCounts={4,2,4,3};
        explorationOn.explorationItemCounts.fill(1);
        CHECK(bridge.collectiblePilot.publish(explorationOn)); ps.updatePilot(explorationOn);
        ps.data.totalsFor(lmap::MapSource::Both,collected,total);
        CHECK(collected==beforeExplorationToggle);
        std::puts("[PASS] 7.2R exact exploration identities and guarded trial, group-only isolation, source totals and independent guarded toggle");
        const auto beforeAhol=bridge.collectiblePilot.read();
        CHECK(beforeAhol.aholFound()==3);
        ps.buttons={{lmap::SET_GAME_SYNC_AHOL,{0,0,20,20}}};
        ps.wheelDiag.begin(true);
        input.onLButtonDown(ps,bridge,tel,10,10);
        CHECK(bridge.collectiblePilot.read()==beforeAhol);
        ps.wheelDiag.end();
        ps.searchDirty=false;
        input.onLButtonDown(ps,bridge,tel,10,10);
        const auto aholOff=bridge.collectiblePilot.read();
        CHECK(!aholOff.aholEnabled && aholOff.aholFound()==lmap::pilot::kUnknown);
        CHECK(aholOff.positiveMask()==beforeAhol.positiveMask() &&
            aholOff.locationPositiveMask()==beforeAhol.locationPositiveMask() &&
            aholOff.treasurePositiveMask()==beforeAhol.treasurePositiveMask() &&
            aholOff.flamingoPositiveMask()==beforeAhol.flamingoPositiveMask() &&
            aholOff.books==beforeAhol.books && aholOff.explorationCounts==beforeAhol.explorationCounts &&
            aholOff.flamingoTotal==beforeAhol.flamingoTotal && aholOff.explorationPositiveMask()==beforeAhol.explorationPositiveMask());
        CHECK(!ps.searchDirty && !bridge.collectiblePilot.publish(beforeAhol));
        ps.data.totalsFor(lmap::MapSource::Both,collected,total);
        CHECK(collected==beforeExplorationToggle);
        input.onLButtonDown(ps,bridge,tel,10,10);
        CHECK(bridge.collectiblePilot.read().aholEnabled && !ps.searchDirty);
        CHECK(bytes(ps.iniPath)==initialIni && bytes(ps.data.progressPath)==treasureManualBytes);
        std::puts("[PASS] 7.2M Ahol count-only, 224 source markers never inferred, guarded UI toggle and file isolation");
        ps.buttons={{lmap::SET_GAME_SYNC_PILOT,{0,0,20,20}}};
        input.onLButtonDown(ps,bridge,tel,10,10);
        CHECK(!bridge.collectiblePilot.read().enabled() && !ps.data.isGameCollected(*ps.data.getMarker(alias)));
        CHECK(bytes(ps.iniPath)==initialIni && bytes(ps.data.progressPath)==treasureManualBytes);
        std::puts("[PASS] 7.2K all 8908 marker coverage, alias mappings, bulk UI opt-in, guarded diagnostics and file isolation");
        std::filesystem::remove_all(dir);
        std::puts("[PASS] Pilot real data mapping/counts/search, manual overlap, runtime toggle and persistence isolation");
        std::puts("[PASS] 7.2E location source/mode, exact identity, search, manual union and file isolation");
    }

    // Existing menu scroll behavior must remain local, with fractional/signed wheel deltas.
    {
        lmap::OverlayAppState scrollState;
        lmap::InputController input;
        scrollState.menuOpen = true;
        scrollState.menuRect = {0, 0, 200, 200};
        scrollState.listMaxScroll = 200;
        input.onMouseWheel(scrollState, 50, 50, -120);
        CHECK(scrollState.listScroll == 68.0f);
        input.onMouseWheel(scrollState, 50, 50, 60);
        CHECK(scrollState.listScroll == 34.0f);
        input.onMouseWheel(scrollState, 300, 300, -120);
        CHECK(scrollState.listScroll == 34.0f);
        std::printf("[PASS] Menu scroll accepts signed/fractional wheel delta locally\n");
    }

    // 5. Vietnamese search normalization: accents, no accents, and case folding.
    CHECK(lmap::MapDataStore::toLowerAscii("ĐỊA ĐIỂM") == "dia diem");
    CHECK(lmap::MapDataStore::toLowerAscii("Hồng hạc") == "hong hac");
    std::vector<lmap::MarkerRef> viHits;
    st.data.search(lmap::MapSource::Gamersky, "hong hac cocaine", 0.0, 0.0, false, viHits, 120);
    CHECK(!viHits.empty());
    bool foundFlamingo = false;
    for (const auto& ref : viHits) {
        const auto* marker = st.data.getMarker(ref);
        if (marker && marker->titleVi.find("Hồng hạc") != std::string::npos) { foundFlamingo = true; break; }
    }
    CHECK(foundFlamingo);
    st.data.search(lmap::MapSource::Gamersky, "HỒNG HẠC COCAINE", 0.0, 0.0, false, viHits, 120);
    CHECK(!viHits.empty());
    std::printf("[PASS] Vietnamese search supports accents, no accents and Unicode case folding\n");

    // 5. Headless Direct2D + WIC IconAtlas + Native Overlay + 3-Tab Control Menu render test
    Microsoft::WRL::ComPtr<ID3D11Device> d3dDev;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> d3dCtx;
    D3D_FEATURE_LEVEL fl{};
    CHECK(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr,
                                      D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
                                      D3D11_SDK_VERSION, &d3dDev, &fl, &d3dCtx)));
    Microsoft::WRL::ComPtr<IDXGIDevice> dxgiDev;
    CHECK(SUCCEEDED(d3dDev.As(&dxgiDev)));
    Microsoft::WRL::ComPtr<ID2D1Factory1> d2dFactory;
    D2D1_FACTORY_OPTIONS opts{};
    CHECK(SUCCEEDED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1),
                                      &opts, reinterpret_cast<void**>(d2dFactory.GetAddressOf()))));
    Microsoft::WRL::ComPtr<ID2D1Device> d2dDev;
    CHECK(SUCCEEDED(d2dFactory->CreateDevice(dxgiDev.Get(), &d2dDev)));
    Microsoft::WRL::ComPtr<ID2D1DeviceContext> d2dCtx;
    CHECK(SUCCEEDED(d2dDev->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &d2dCtx)));

    D2D1_BITMAP_PROPERTIES1 bp = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_TARGET,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        96.0f, 96.0f);
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> rt;
    CHECK(SUCCEEDED(d2dCtx->CreateBitmap(D2D1::SizeU(1920, 1080), nullptr, 0, bp, &rt)));
    d2dCtx->SetTarget(rt.Get());

    lmap::IconAtlasManager icons;
    CHECK(icons.init(assetsDir, d2dCtx.Get()));
    CHECK(icons.gamerskyAtlas() != nullptr && icons.mapgenieAtlas() != nullptr);
    std::printf("[PASS] WIC decoded Gamersky & MapGenie icon atlases\n");

    lmap::UiRenderer ui;
    CHECK(ui.init(d2dFactory.Get(), d2dCtx.Get()));

    lmap::PlayerTelemetry tel{};
    tel.valid = true;
    tel.wx = 1000.0;
    tel.wy = 500.0;
    tel.wz = 12.0;

    // Test passive native-map pin projection & hover card
    st.menuOpen = false;
    st.hoveredMarker = {lmap::MapSource::Gamersky, 0};
    ui.render(d2dCtx.Get(), st, icons, tel, 1920.0f, 1080.0f);
    CHECK(!st.visiblePins.empty());
    std::printf("[PASS] Native map projection rendered %zu visible markers in viewport\n", st.visiblePins.size());

    // Test Control Menu across all 3 tabs in Chinese, English, and Vietnamese (including language & +/- sync delay buttons)
    st.menuOpen = true;
    st.pinnedMarker = {lmap::MapSource::Gamersky, 0};
    bool foundSyncMinus = false, foundSyncPlus = false, foundLangBtn = false;
    for (int lang = 0; lang < 3; ++lang) {
        st.cfg.uiLanguage = (lang == 0) ? lmap::UiLanguage::Zh
            : (lang == 1) ? lmap::UiLanguage::En : lmap::UiLanguage::Vi;
        for (int t = 0; t < 3; ++t) {
            st.activeTab = static_cast<lmap::MenuTab>(t);
            ui.render(d2dCtx.Get(), st, icons, tel, 1920.0f, 1080.0f);
            CHECK(!st.buttons.empty());
            for (const auto& b : st.buttons) {
                if (b.id == lmap::BTN_LANG_TOGGLE) foundLangBtn = true;
                if (t == 2 && b.id == lmap::SET_SYNC_DELAY_MINUS) foundSyncMinus = true;
                if (t == 2 && b.id == lmap::SET_SYNC_DELAY_PLUS) foundSyncPlus = true;
            }
        }
    }
    CHECK(foundSyncMinus && foundSyncPlus && foundLangBtn);

    // Render diagnostic badge with normal banner disabled and then hidden
    // markers. The badge adds no interactive control or persistent setting.
    const bool oldBanner = st.cfg.showMapBanner;
    st.cfg.showMapBanner = false;
    st.menuOpen = false;
    st.wheelDiag.begin(st.cfg.overlayEnabled);
    st.wheelDiag.markers = false;
    CHECK(st.wheelDiag.active && !st.cfg.showMapBanner && !st.markersEnabled());
    ui.render(d2dCtx.Get(), st, icons, tel, 1920.0f, 1080.0f);
    CHECK(st.buttons.empty() && st.visiblePins.empty());
    st.wheelDiag.end();
    CHECK(!st.wheelDiag.active);
    ui.render(d2dCtx.Get(), st, icons, tel, 1920.0f, 1080.0f);
    st.cfg.showMapBanner = oldBanner;

    // Test optional nearby gameplay HUD
    st.nativeMap.active = false;
    st.menuOpen = false;
    st.cfg.showNearbyHud = true;
    ui.render(d2dCtx.Get(), st, icons, tel, 1920.0f, 1080.0f);

    ui.shutdown();
    icons.shutdown();
    CoUninitialize();
    std::printf("[PASS] All Direct2D render passes succeeded (NativeMap + 3-Tab Menu + DetailCard + NearbyHUD)\n");
    return 0;
}
