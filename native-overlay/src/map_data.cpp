#include "map_data.h"
#include "json_mini.h"
#include "vicehook_dyn.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

namespace lmap {

std::wstring MapDataStore::utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (len <= 0) return {};
    std::wstring w(static_cast<size_t>(len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), len);
    return w;
}

std::string MapDataStore::wideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int len = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (len <= 0) return {};
    std::string s(static_cast<size_t>(len), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), len, nullptr, nullptr);
    return s;
}

std::string MapDataStore::toLowerAscii(const std::string& s) {
    // Historical name retained for compatibility. Normalize Vietnamese text to
    // lowercase ASCII-like search keys: "Địa điểm" and "dia diem" compare equal.
    if (s.empty()) return {};
    std::wstring wide = utf8ToWide(s);
    if (wide.empty()) return s;
    int needed = LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_LOWERCASE,
                               wide.data(), static_cast<int>(wide.size()),
                               nullptr, 0, nullptr, nullptr, 0);
    if (needed <= 0) return s;
    std::wstring lowered(static_cast<size_t>(needed), L'\0');
    if (LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_LOWERCASE,
                      wide.data(), static_cast<int>(wide.size()),
                      lowered.data(), needed, nullptr, nullptr, 0) <= 0) return s;

    std::wstring folded;
    folded.reserve(lowered.size());
    for (wchar_t ch : lowered) {
        // Drop combining diacritical marks (also handles decomposed Unicode input).
        if ((ch >= 0x0300 && ch <= 0x036F) || (ch >= 0x1AB0 && ch <= 0x1AFF) ||
            (ch >= 0x1DC0 && ch <= 0x1DFF) || (ch >= 0x20D0 && ch <= 0x20FF) ||
            (ch >= 0xFE20 && ch <= 0xFE2F)) continue;
        switch (ch) {
            case L'á': case L'à': case L'ả': case L'ã': case L'ạ':
            case L'ă': case L'ắ': case L'ằ': case L'ẳ': case L'ẵ': case L'ặ':
            case L'â': case L'ấ': case L'ầ': case L'ẩ': case L'ẫ': case L'ậ': ch = L'a'; break;
            case L'é': case L'è': case L'ẻ': case L'ẽ': case L'ẹ':
            case L'ê': case L'ế': case L'ề': case L'ể': case L'ễ': case L'ệ': ch = L'e'; break;
            case L'í': case L'ì': case L'ỉ': case L'ĩ': case L'ị': ch = L'i'; break;
            case L'ó': case L'ò': case L'ỏ': case L'õ': case L'ọ':
            case L'ô': case L'ố': case L'ồ': case L'ổ': case L'ỗ': case L'ộ':
            case L'ơ': case L'ớ': case L'ờ': case L'ở': case L'ỡ': case L'ợ': ch = L'o'; break;
            case L'ú': case L'ù': case L'ủ': case L'ũ': case L'ụ':
            case L'ư': case L'ứ': case L'ừ': case L'ử': case L'ữ': case L'ự': ch = L'u'; break;
            case L'ý': case L'ỳ': case L'ỷ': case L'ỹ': case L'ỵ': ch = L'y'; break;
            case L'đ': ch = L'd'; break;
            default: break;
        }
        folded.push_back(ch);
    }
    return wideToUtf8(folded);
}

namespace {
uint32_t parseHexRgb(const std::string& hex, uint32_t def = 0x38E8FF) {
    if (hex.empty()) return def;
    const char* p = hex.c_str();
    if (*p == '#') ++p;
    char* end = nullptr;
    unsigned long v = std::strtoul(p, &end, 16);
    if (end == p) return def;
    return static_cast<uint32_t>(v & 0xFFFFFFu);
}

bool containsAny(const std::string& hay, std::initializer_list<const char*> needles) {
    for (const char* n : needles) {
        if (hay.find(n) != std::string::npos) return true;
    }
    return false;
}
}  // namespace

bool Dataset::loadFromJson(const std::filesystem::path& path, MapSource src, const ProgressStore& progress) {
    source = src;
    loaded = false;
    groups.clear();
    categories.clear();
    catIdToIndex.clear();
    regions.clear();
    markers.clear();
    for (auto& cell : grid) cell.clear();

    std::ifstream f(path, std::ios::binary);
    if (!f.is_open()) {
        vh::log("Data file not found: %s", path.string().c_str());
        return false;
    }
    std::ostringstream ss;
    ss << f.rdbuf();
    Json root;
    if (!Json::parse(ss.str(), root) || !root.isObject()) {
        vh::log("Failed to parse JSON: %s", path.string().c_str());
        return false;
    }

    if (auto* jGroups = root.get("groups"); jGroups && jGroups->isArray()) {
        groups.reserve(jGroups->arr.size());
        for (const auto& jg : jGroups->arr) {
            CategoryGroup g;
            g.id = static_cast<int>(jg.getInt("id"));
            g.source = src;
            g.name = jg.getString("name");
            g.wname = MapDataStore::utf8ToWide(g.name);
            g.rgb = parseHexRgb(jg.getString("color"), 0x38E8FF);
            g.expanded = false;
            int gIdx = static_cast<int>(groups.size());

            if (auto* jCats = jg.get("categories"); jCats && jCats->isArray()) {
                for (const auto& jc : jCats->arr) {
                    Category c;
                    c.id = static_cast<int>(jc.getInt("id"));
                    c.groupIndex = gIdx;
                    c.source = src;
                    c.name = jc.getString("name");
                    c.wname = MapDataStore::utf8ToWide(c.name);
                    c.rgb = parseHexRgb(jc.getString("color"), g.rgb);
                    if (auto* r = jc.get("iconRect"); r && r->isArray() && r->arr.size() == 4) {
                        c.iconRect.x = static_cast<int>(r->arr[0].num);
                        c.iconRect.y = static_cast<int>(r->arr[1].num);
                        c.iconRect.w = static_cast<int>(r->arr[2].num);
                        c.iconRect.h = static_cast<int>(r->arr[3].num);
                    }
                    int cIdx = static_cast<int>(categories.size());
                    catIdToIndex[c.id] = cIdx;
                    g.categoryIndices.push_back(cIdx);
                    categories.push_back(std::move(c));
                }
            }
            groups.push_back(std::move(g));
        }
    }

    if (auto* jRegs = root.get("regions"); jRegs && jRegs->isArray()) {
        regions.reserve(jRegs->arr.size());
        for (const auto& jr : jRegs->arr) {
            RegionLabel r;
            r.name = jr.getString("name");
            if (r.name.empty()) continue;
            r.wname = MapDataStore::utf8ToWide(r.name);
            r.tx = jr.getNumber("tx");
            r.ty = jr.getNumber("ty");
            regions.push_back(std::move(r));
        }
    }

    const char* prefix = (src == MapSource::Gamersky) ? "gs:" : "mg:";
    if (auto* jMarkers = root.get("markers"); jMarkers && jMarkers->isArray()) {
        markers.reserve(jMarkers->arr.size());
        for (const auto& jm : jMarkers->arr) {
            Marker m;
            m.id = jm.getInt("id");
            m.source = src;
            m.catId = static_cast<int>(jm.getInt("catId"));
            auto it = catIdToIndex.find(m.catId);
            if (it != catIdToIndex.end()) {
                m.catIndex = it->second;
            }
            m.progressKey = std::string(prefix) + std::to_string(m.id);
            m.title = jm.getString("title");
            m.wtitle = MapDataStore::utf8ToWide(m.title);
            m.titleLower = MapDataStore::toLowerAscii(m.title);
            m.desc = jm.getString("desc");
            m.wdesc = MapDataStore::utf8ToWide(m.desc);
            m.tx = jm.getNumber("tx");
            m.ty = jm.getNumber("ty");
            m.wx = jm.getNumber("wx");
            m.wy = jm.getNumber("wy");

            int mIdx = static_cast<int>(markers.size());
            int gx = std::clamp(static_cast<int>(m.tx * kGridN), 0, kGridN - 1);
            int gy = std::clamp(static_cast<int>(m.ty * kGridN), 0, kGridN - 1);
            grid[gy * kGridN + gx].push_back(mIdx);

            if (m.catIndex >= 0) {
                categories[m.catIndex].totalCount++;
                if (progress.isCollected(m.progressKey)) {
                    categories[m.catIndex].collectedCount++;
                }
            }
            markers.push_back(std::move(m));
        }
    }

    applyPresetCoreCollectibles();
    loaded = true;
    vh::log("Loaded %s: %zu groups, %zu categories, %zu markers, %zu regions",
            src == MapSource::Gamersky ? "Gamersky(ZH)" : "MapGenie(EN)",
            groups.size(), categories.size(), markers.size(), regions.size());
    return true;
}

void Dataset::applyPresetCoreCollectibles() {
    for (auto& c : categories) c.enabled = false;
    for (auto& g : groups) g.expanded = false;

    if (source == MapSource::Gamersky) {
        // Enable high-value groups/categories: 重要 & 收藏
        for (size_t gi = 0; gi < groups.size(); ++gi) {
            auto& g = groups[gi];
            if (g.name.find("重要") != std::string::npos ||
                g.name.find("收藏") != std::string::npos) {
                g.expanded = (gi == 0);
                for (int ci : g.categoryIndices) {
                    const auto& nm = categories[ci].name;
                    // Keep core collectibles & key spots enabled by default without flooding map
                    if (containsAny(nm, {"藏身处", "随机事件", "彩蛋", "出众载具", "改款武器",
                                         "收藏卡", "雕塑", "壁画", "火烈鸟", "达布隆", "冥想",
                                         "广告牌", "水下发现", "杂志", "Ahol", "街头艺术", "独特歌单"})) {
                        categories[ci].enabled = true;
                    }
                }
            }
        }
    } else {
        // MapGenie core collectibles + safehouses + standout vehicles
        for (size_t gi = 0; gi < groups.size(); ++gi) {
            auto& g = groups[gi];
            std::string gl = MapDataStore::toLowerAscii(g.name);
            if (containsAny(gl, {"collectible", "treasure", "waink", "ahol", "stunt", "exploration"})) {
                if (gi < 2) g.expanded = true;
                for (int ci : g.categoryIndices) {
                    categories[ci].enabled = true;
                }
            } else if (gl.find("points of interest") != std::string::npos) {
                g.expanded = true;
                for (int ci : g.categoryIndices) {
                    std::string cl = MapDataStore::toLowerAscii(categories[ci].name);
                    if (containsAny(cl, {"safehouse", "ammu", "bank"})) {
                        categories[ci].enabled = true;
                    }
                }
            }
        }
    }

    // Fallback: if nothing matched, turn on first group
    bool anyOn = false;
    for (const auto& c : categories) if (c.enabled) { anyOn = true; break; }
    if (!anyOn && !groups.empty()) {
        groups[0].expanded = true;
        for (int ci : groups[0].categoryIndices) categories[ci].enabled = true;
    }
}

void Dataset::setAllCategories(bool enabled) {
    for (auto& c : categories) c.enabled = enabled;
}

void Dataset::toggleGroup(int groupIdx) {
    if (groupIdx < 0 || groupIdx >= static_cast<int>(groups.size())) return;
    bool anyOn = false;
    for (int ci : groups[groupIdx].categoryIndices) {
        if (categories[ci].enabled) { anyOn = true; break; }
    }
    bool next = !anyOn;
    for (int ci : groups[groupIdx].categoryIndices) {
        categories[ci].enabled = next;
    }
}

void Dataset::recountCollected(const ProgressStore& progress) {
    for (auto& c : categories) c.collectedCount = 0;
    for (const auto& m : markers) {
        if (m.catIndex >= 0 && progress.isCollected(m.progressKey)) {
            categories[m.catIndex].collectedCount++;
        }
    }
}

void Dataset::queryRect(double minTx, double minTy, double maxTx, double maxTy, std::vector<int>& outIndices) const {
    outIndices.clear();
    if (!loaded) return;
    int gx0 = std::clamp(static_cast<int>(std::floor(minTx * kGridN)), 0, kGridN - 1);
    int gx1 = std::clamp(static_cast<int>(std::floor(maxTx * kGridN)), 0, kGridN - 1);
    int gy0 = std::clamp(static_cast<int>(std::floor(minTy * kGridN)), 0, kGridN - 1);
    int gy1 = std::clamp(static_cast<int>(std::floor(maxTy * kGridN)), 0, kGridN - 1);
    for (int gy = gy0; gy <= gy1; ++gy) {
        for (int gx = gx0; gx <= gx1; ++gx) {
            const auto& cell = grid[gy * kGridN + gx];
            for (int idx : cell) {
                const auto& m = markers[idx];
                if (m.tx >= minTx && m.tx <= maxTx && m.ty >= minTy && m.ty <= maxTy) {
                    outIndices.push_back(idx);
                }
            }
        }
    }
}

bool MapDataStore::loadAll(const std::filesystem::path& baseDir) {
    progressPath = baseDir / "progress.json";
    progress.load(progressPath);
    bool ok1 = gamersky.loadFromJson(baseDir / "data" / "gamersky.json", MapSource::Gamersky, progress);
    bool ok2 = mapgenie.loadFromJson(baseDir / "data" / "mapgenie.json", MapSource::MapGenie, progress);

    // Vietnamese labels are a separate overlay so sync_map_data.py can refresh source data safely.
    std::ifstream vf(baseDir / "data" / "native_vi.json", std::ios::binary);
    if (vf.is_open()) {
        std::ostringstream vss;
        vss << vf.rdbuf();
        Json viRoot;
        if (Json::parse(vss.str(), viRoot) && viRoot.isObject()) {
            const Json* sources = viRoot.get("sources");
            auto applyVi = [&](Dataset& ds, const char* sourceKey) {
                if (!ds.loaded || !sources || !sources->isObject()) return;
                const Json* srcJson = sources->get(sourceKey);
                if (!srcJson || !srcJson->isObject()) return;
                const Json* groupsJson = srcJson->get("groups");
                const Json* catsJson = srcJson->get("categories");
                const Json* regionsJson = srcJson->get("regions");
                const Json* markersJson = srcJson->get("markers");
                for (auto& g : ds.groups) {
                    if (groupsJson && groupsJson->isObject()) {
                        const Json* v = groupsJson->get(std::to_string(g.id));
                        if (v && v->isString()) { g.nameVi = v->str; g.wnameVi = MapDataStore::utf8ToWide(g.nameVi); }
                    }
                }
                for (auto& c : ds.categories) {
                    if (catsJson && catsJson->isObject()) {
                        const Json* v = catsJson->get(std::to_string(c.id));
                        if (v && v->isString()) { c.nameVi = v->str; c.wnameVi = MapDataStore::utf8ToWide(c.nameVi); }
                    }
                }
                for (auto& r : ds.regions) {
                    if (regionsJson && regionsJson->isObject()) {
                        const Json* v = regionsJson->get(r.name);
                        if (v && v->isString()) { r.nameVi = v->str; r.wnameVi = MapDataStore::utf8ToWide(r.nameVi); }
                    }
                }
                for (auto& m : ds.markers) {
                    if (!markersJson || !markersJson->isObject()) continue;
                    const Json* entry = markersJson->get(std::to_string(m.id));
                    if (!entry || !entry->isObject()) continue;
                    const Json* title = entry->get("title");
                    if (title && title->isString()) {
                        m.titleVi = title->str;
                        m.wtitleVi = MapDataStore::utf8ToWide(m.titleVi);
                    }
                    const Json* desc = entry->get("desc");
                    if (desc && desc->isString()) {
                        m.descVi = desc->str;
                        m.wdescVi = MapDataStore::utf8ToWide(m.descVi);
                    }
                }
            };
            applyVi(gamersky, "gamersky");
            applyVi(mapgenie, "mapgenie");
        } else {
            vh::log("Failed to parse Vietnamese map labels: %s", (baseDir / "data" / "native_vi.json").string().c_str());
        }
    } else {
        vh::log("Vietnamese map labels not found; source-language names will be used");
    }
    m_pilot = {};
    m_pilotGamerskyEnabled = false;
    m_pilotGsLocationsEnabled = false;
    validatePilotMappings();
    m_pilotGsTreasuresEnabled = false;
    validateLocationMappings();
    validateTreasureMappings();
    validateFlamingoMappings();
    validateExplorationMappings();
    return ok1 || ok2;
}

bool MapDataStore::toggleCollected(const MarkerRef& ref) {
    const Marker* m = getMarker(ref);
    if (!m) return false;
    const bool beforeEffective = isCollected(*m);
    bool nowCollected = progress.toggle(m->progressKey);
    const bool afterEffective = isCollected(*m);
    auto& ds = datasetFor(ref.source);
    if (m->catIndex >= 0 && m->catIndex < static_cast<int>(ds.categories.size())) {
        ds.categories[m->catIndex].collectedCount += static_cast<int>(afterEffective) - static_cast<int>(beforeEffective);
        if (ds.categories[m->catIndex].collectedCount < 0) ds.categories[m->catIndex].collectedCount = 0;
    }
    std::lock_guard<std::mutex> lk(m_saveMtx);
    progress.save(progressPath);
    return nowCollected;
}

bool MapDataStore::isCollected(const MarkerRef& ref) const {
    const Marker* m = getMarker(ref);
    return m && isCollected(*m);
}

bool MapDataStore::isCollected(const Marker& marker) const {
    return pilot::effectiveCollected(progress.isCollected(marker.progressKey), isGameCollected(marker));
}

int MapDataStore::pilotEntryFor(const Marker& marker) const {
    if (marker.source == MapSource::Gamersky) {
        if (!pilot::allowGamersky(m_pilot, m_pilotGamerskyEnabled)) return -1;
        const auto* pair = pilot::findPair(marker.id, marker.catId, marker.progressKey, marker.title);
        return pair && m_pilotGamerskyValidMask.test(pair->slot) ? static_cast<int>(pair->slot) : -1;
    }
    if (marker.source != MapSource::MapGenie || m_pilotValidMask.none()) return -1;
    const int i = pilot::findEntry(marker.id, marker.catId, marker.progressKey, marker.title);
    return i >= 0 && m_pilotValidMask.test(static_cast<size_t>(i)) ? i : -1;
}

int MapDataStore::pilotLocationFor(const Marker& marker) const {
    if (marker.source == MapSource::Gamersky) {
        if (!pilot::allowGamerskyLocations(m_pilot, m_pilotGsLocationsEnabled)) return -1;
        const auto* pair = pilot::findLocationPair(marker.id, marker.catId, marker.progressKey, marker.title);
        return pair && m_pilotGsLocationValidMask.test(pair->slot) ? static_cast<int>(pair->slot) : -1;
    }
    if (marker.source != MapSource::MapGenie || m_pilotLocationValidMask.none()) return -1;
    const int i = pilot::findLocation(marker.id, marker.catId, marker.progressKey, marker.title);
    return i >= 0 && m_pilotLocationValidMask.test(static_cast<size_t>(i)) ? i : -1;
}

int MapDataStore::pilotTreasureFor(const Marker& marker) const {
    if (marker.source == MapSource::Gamersky) {
        if (!pilot::allowGamerskyTreasures(m_pilot, m_pilotGsTreasuresEnabled)) return -1;
        const auto* pair = pilot::findTreasurePair(marker.id, marker.catId, marker.progressKey, marker.title);
        return pair && m_pilotGsTreasureValidMask.test(pair->slot) ? static_cast<int>(pair->slot) : -1;
    }
    if (marker.source != MapSource::MapGenie || m_pilotTreasureValidMask.none()) return -1;
    const int i = pilot::findTreasure(marker.id, marker.catId, marker.progressKey, marker.title);
    return i >= 0 && m_pilotTreasureValidMask.test(static_cast<size_t>(i)) ? i : -1;
}

int MapDataStore::pilotFlamingoFor(const Marker& marker) const {
    if (!m_pilot.flamingoTargetCount()) return -1;
    if (marker.source == MapSource::Gamersky) {
        const auto* pair = pilot::findFlamingoPair(marker.id, marker.catId, marker.progressKey, marker.title);
        return pair && m_pilotGsFlamingoValidMask.test(pair->slot) ? static_cast<int>(pair->slot) : -1;
    }
    if (marker.source != MapSource::MapGenie || m_pilotFlamingoValidMask.none()) return -1;
    const int i = pilot::findFlamingo(marker.id, marker.catId, marker.progressKey, marker.title);
    return i >= 0 && m_pilotFlamingoValidMask.test(static_cast<size_t>(i)) ? i : -1;
}

unsigned MapDataStore::pilotFlamingoAppliedCount() const noexcept {
    return static_cast<unsigned>((m_pilot.flamingoPositiveMask() & m_pilotFlamingoValidMask).count());
}
unsigned MapDataStore::pilotGsFlamingoAppliedCount() const noexcept {
    return static_cast<unsigned>((m_pilot.flamingoPositiveMask() & m_pilotGsFlamingoValidMask).count());
}

int MapDataStore::pilotExplorationFor(const Marker& marker) const {
    if (!m_pilot.explorationItemTargetCount()) return -1;
    if (marker.source == MapSource::Gamersky) {
        const auto* pair = pilot::findExplorationPair(marker.id, marker.catId, marker.progressKey, marker.title);
        return pair && m_pilotGsExplorationValidMask.test(pair->slot) ? static_cast<int>(pair->slot) : -1;
    }
    if (marker.source != MapSource::MapGenie || m_pilotExplorationValidMask.none()) return -1;
    const int i = pilot::findExplorationItem(marker.id, marker.catId, marker.progressKey, marker.title);
    return i >= 0 && m_pilotExplorationValidMask.test(static_cast<size_t>(i)) ? i : -1;
}

unsigned MapDataStore::pilotExplorationAppliedCount() const noexcept {
    return static_cast<unsigned>((m_pilot.explorationPositiveMask() & m_pilotExplorationValidMask).count());
}
unsigned MapDataStore::pilotGsExplorationAppliedCount() const noexcept {
    return static_cast<unsigned>((m_pilot.explorationPositiveMask() & m_pilotGsExplorationValidMask).count());
}

SyncCoverage MapDataStore::syncCoverage(const Marker& m) const {
    const bool gs = m.source == MapSource::Gamersky;
    if (!gs && m.source != MapSource::MapGenie) return SyncCoverage::ManualOnly;
    // Check the installed dataset's validated mappings even when the user has
    // disabled a source or group. Never use these labels to infer collection.
    const auto slot = [&](auto findMg, auto findGs, const auto& mgMask, const auto& gsMask) -> int {
        if (gs) {
            const auto* p = findGs(m.id, m.catId, m.progressKey, m.title);
            return p && gsMask.test(p->slot) ? static_cast<int>(p->slot) : -1;
        }
        const int i = findMg(m.id, m.catId, m.progressKey, m.title);
        return i >= 0 && mgMask.test(static_cast<size_t>(i)) ? i : -1;
    };
    const int card = slot(pilot::findEntry, pilot::findPair, m_pilotValidMask, m_pilotGamerskyValidMask);
    if (card >= 0) {
        const auto& e = pilot::kEntries[static_cast<size_t>(card)];
        return e.apply || e.trialAllowed ? SyncCoverage::Mapped : SyncCoverage::DiagnosticOnly;
    }
    if (slot(pilot::findLocation, pilot::findLocationPair, m_pilotLocationValidMask, m_pilotGsLocationValidMask) >= 0 ||
        slot(pilot::findTreasure, pilot::findTreasurePair, m_pilotTreasureValidMask, m_pilotGsTreasureValidMask) >= 0 ||
        slot(pilot::findFlamingo, pilot::findFlamingoPair, m_pilotFlamingoValidMask, m_pilotGsFlamingoValidMask) >= 0 ||
        slot(pilot::findExplorationItem, pilot::findExplorationPair, m_pilotExplorationValidMask, m_pilotGsExplorationValidMask) >= 0)
        return SyncCoverage::Mapped;
    if (gs ? (m.catId == 10299 || m.catId == 10300 || m.catId == 10303 || m.catId == 10295 || m.catId == 10304 || m.catId == 10373 || m.catId == 10367)
           : (m.catId == 29120 || m.catId == 29093 || m.catId == 29182 || m.catId == 29150 || m.catId == 29143 ||
              m.catId == 29244 || m.catId == 29246 || m.catId == 29245 || m.catId == 29185 || m.catId == 29154 ||
              (m.catId >= 29156 && m.catId <= 29165)))
        return SyncCoverage::GroupCountOnly;
    return SyncCoverage::ManualOnly;
}

bool MapDataStore::isGameCollected(const Marker& marker) const {
    if (m_pilot.status != pilot::Status::Ready) return false;
    const int i = pilotEntryFor(marker);
    if (i >= 0 && m_pilot.positive(static_cast<size_t>(i))) return true;
    const int location = pilotLocationFor(marker);
    if (location >= 0 && m_pilot.locationPositive(static_cast<size_t>(location))) return true;
    const int treasure = pilotTreasureFor(marker);
    if (treasure >= 0 && m_pilot.treasurePositive(static_cast<size_t>(treasure))) return true;
    const int flamingo = pilotFlamingoFor(marker);
    if (flamingo >= 0 && m_pilot.flamingoPositive(static_cast<size_t>(flamingo))) return true;
    const int exploration = pilotExplorationFor(marker);
    return exploration >= 0 && m_pilot.explorationPositive(static_cast<size_t>(exploration));
}

void MapDataStore::validatePilotMappings() {
    m_pilotValidMask.reset();
    m_pilotGamerskyValidMask.reset();
    std::array<const Marker*, pilot::kEntries.size()> mgMarkers{};
    for (size_t i = 0; i < pilot::kEntries.size(); ++i) {
        const auto& e = pilot::kEntries[i];
        unsigned keyMatches = 0, exactMatches = 0;
        const Marker* matched = nullptr;
        for (const auto& m : mapgenie.markers) {
            if (m.id != e.id && m.progressKey != e.progressKey) continue;
            ++keyMatches;
            if (m.source == MapSource::MapGenie && m.catIndex >= 0 &&
                m.catIndex < static_cast<int>(mapgenie.categories.size()) &&
                mapgenie.categories[m.catIndex].id == e.category &&
                pilot::findEntry(m.id, m.catId, m.progressKey, m.title) == static_cast<int>(i)) {
                ++exactMatches;
                matched = &m;
            }
        }
        if (keyMatches == 1 && exactMatches == 1) {
            m_pilotValidMask.set(i);
            mgMarkers[i] = matched;
        } else vh::log("CollectiblePilot 7.2D MapGenie mapping rejected: %s", e.progressKey.data());
    }
    // Reject a pair if canonical identity was not validated, source identity
    // is ambiguous, or actual installed coordinates diverge from the audit.
    pilot::Mask seenSlots;
    pilot::Mask rejectedSlots;
    for (const auto& p : pilot::kPairs) {
        if (!pilot::validPairSlot(p)) continue;
        if (seenSlots.test(p.slot)) {
            rejectedSlots.set(p.slot);
            continue;
        }
        seenSlots.set(p.slot);
        unsigned keyMatches = 0, exactMatches = 0;
        const auto* mg = mgMarkers[p.slot];
        for (const auto& m : gamersky.markers) {
            if (m.id != p.gsId && m.progressKey != p.gsKey) continue;
            ++keyMatches;
            if (mg && m.source == MapSource::Gamersky && m.catIndex >= 0 &&
                m.catIndex < static_cast<int>(gamersky.categories.size()) &&
                gamersky.categories[m.catIndex].id == p.gsCategory &&
                pilot::findPair(m.id, m.catId, m.progressKey, m.title) == &p &&
                std::hypot(m.wx - mg->wx, m.wy - mg->wy) <= pilot::kPairMaxDistance) ++exactMatches;
        }
        if (keyMatches == 1 && exactMatches == 1) m_pilotGamerskyValidMask.set(p.slot);
        else vh::log("CollectiblePilot 7.2D Gamersky mapping rejected: %s", p.gsKey.data());
    }
    m_pilotGamerskyValidMask &= ~rejectedSlots;
    vh::log("CollectiblePilot 7.2D validated MapGenie=%u Gamersky=%u",
        static_cast<unsigned>(m_pilotValidMask.count()), static_cast<unsigned>(m_pilotGamerskyValidMask.count()));
}

void MapDataStore::validateLocationMappings() {
    m_pilotLocationValidMask.reset();
    m_pilotGsLocationValidMask.reset();
    std::array<const Marker*, pilot::kLocations.size()> mgMarkers{};
    for (size_t i = 0; i < pilot::kLocations.size(); ++i) {
        const auto& e = pilot::kLocations[i];
        unsigned keyMatches = 0, exactMatches = 0;
        const Marker* matched = nullptr;
        for (const auto& m : mapgenie.markers) {
            if (m.id != e.id && m.progressKey != e.progressKey) continue;
            ++keyMatches;
            if (m.source == MapSource::MapGenie && m.catIndex >= 0 &&
                m.catIndex < static_cast<int>(mapgenie.categories.size()) &&
                mapgenie.categories[m.catIndex].id == e.category &&
                pilot::findLocation(m.id, m.catId, m.progressKey, m.title) == static_cast<int>(i)) {
                ++exactMatches;
                matched = &m;
            }
        }
        if (keyMatches == 1 && exactMatches == 1) {
            m_pilotLocationValidMask.set(i);
            mgMarkers[i] = matched;
        } else vh::log("CollectiblePilot 7.2E location MG mapping rejected: %s", e.progressKey.data());
    }
    pilot::LocationMask seen, rejected;
    for (const auto& p : pilot::kLocationPairs) {
        if (!pilot::validLocationPairSlot(p)) continue;
        if (seen.test(p.slot)) { rejected.set(p.slot); continue; }
        seen.set(p.slot);
        unsigned keyMatches = 0, exactMatches = 0;
        const auto* mg = mgMarkers[p.slot];
        for (const auto& m : gamersky.markers) {
            if (m.id != p.gsId && m.progressKey != p.gsKey) continue;
            ++keyMatches;
            if (mg && m.source == MapSource::Gamersky && m.catIndex >= 0 &&
                m.catIndex < static_cast<int>(gamersky.categories.size()) &&
                gamersky.categories[m.catIndex].id == p.gsCategory &&
                pilot::findLocationPair(m.id, m.catId, m.progressKey, m.title) == &p &&
                std::hypot(m.wx - mg->wx, m.wy - mg->wy) <= pilot::kPairMaxDistance) ++exactMatches;
        }
        if (keyMatches == 1 && exactMatches == 1) m_pilotGsLocationValidMask.set(p.slot);
        else vh::log("CollectiblePilot 7.2E location GS mapping rejected: %s", p.gsKey.data());
    }
    m_pilotGsLocationValidMask &= ~rejected;
    vh::log("CollectiblePilot 7.2E locations validated MG=%u GS=%u",
        static_cast<unsigned>(m_pilotLocationValidMask.count()), static_cast<unsigned>(m_pilotGsLocationValidMask.count()));
}

void MapDataStore::validateTreasureMappings() {
    m_pilotTreasureValidMask.reset();
    m_pilotGsTreasureValidMask.reset();
    std::array<const Marker*, pilot::kTreasures.size()> mgMarkers{};
    for (size_t i = 0; i < pilot::kTreasures.size(); ++i) {
        const auto& e = pilot::kTreasures[i];
        unsigned keyMatches = 0, exactMatches = 0;
        const Marker* matched = nullptr;
        for (const auto& m : mapgenie.markers) {
            if (m.id != e.id && m.progressKey != e.progressKey) continue;
            ++keyMatches;
            if (m.source == MapSource::MapGenie && m.catIndex >= 0 &&
                m.catIndex < static_cast<int>(mapgenie.categories.size()) &&
                mapgenie.categories[m.catIndex].id == e.category &&
                pilot::findTreasure(m.id, m.catId, m.progressKey, m.title) == static_cast<int>(i)) {
                ++exactMatches;
                matched = &m;
            }
        }
        if (keyMatches == 1 && exactMatches == 1) {
            m_pilotTreasureValidMask.set(i);
            mgMarkers[i] = matched;
        } else vh::log("CollectiblePilot 7.2F treasure MG mapping rejected: %s", e.progressKey.data());
    }
    pilot::TreasureMask seen, rejected;
    for (const auto& p : pilot::kTreasurePairs) {
        if (!pilot::validTreasurePairSlot(p)) continue;
        if (seen.test(p.slot)) { rejected.set(p.slot); continue; }
        seen.set(p.slot);
        unsigned keyMatches = 0, exactMatches = 0;
        const auto* mg = mgMarkers[p.slot];
        for (const auto& m : gamersky.markers) {
            if (m.id != p.gsId && m.progressKey != p.gsKey) continue;
            ++keyMatches;
            if (mg && m.source == MapSource::Gamersky && m.catIndex >= 0 &&
                m.catIndex < static_cast<int>(gamersky.categories.size()) &&
                gamersky.categories[m.catIndex].id == p.gsCategory &&
                pilot::findTreasurePair(m.id, m.catId, m.progressKey, m.title) == &p &&
                std::hypot(m.wx - mg->wx, m.wy - mg->wy) <= pilot::kPairMaxDistance) ++exactMatches;
        }
        if (keyMatches == 1 && exactMatches == 1) m_pilotGsTreasureValidMask.set(p.slot);
        else vh::log("CollectiblePilot 7.2F treasure GS mapping rejected: %s", p.gsKey.data());
    }
    m_pilotGsTreasureValidMask &= ~rejected;
    vh::log("CollectiblePilot 7.2F treasures validated MG=%u GS=%u",
        static_cast<unsigned>(m_pilotTreasureValidMask.count()), static_cast<unsigned>(m_pilotGsTreasureValidMask.count()));
}

void MapDataStore::validateFlamingoMappings() {
    m_pilotFlamingoValidMask.reset();
    m_pilotGsFlamingoValidMask.reset();
    std::array<const Marker*, pilot::kFlamingos.size()> mgMarkers{};
    for (size_t i = 0; i < pilot::kFlamingos.size(); ++i) {
        const auto& e = pilot::kFlamingos[i];
        unsigned keyMatches = 0, exactMatches = 0;
        const Marker* matched = nullptr;
        for (const auto& m : mapgenie.markers) {
            if (m.id != e.id && m.progressKey != e.progressKey) continue;
            ++keyMatches;
            if (m.source == MapSource::MapGenie && m.catIndex >= 0 &&
                m.catIndex < static_cast<int>(mapgenie.categories.size()) &&
                mapgenie.categories[m.catIndex].id == e.category &&
                pilot::findFlamingo(m.id, m.catId, m.progressKey, m.title) == static_cast<int>(i)) {
                ++exactMatches;
                matched = &m;
            }
        }
        if (keyMatches == 1 && exactMatches == 1) {
            m_pilotFlamingoValidMask.set(i);
            mgMarkers[i] = matched;
        } else vh::log("CollectiblePilot 7.2V flamingo MG mapping rejected: %s", e.progressKey.data());
    }
    pilot::FlamingoMask seen, rejected;
    for (const auto& p : pilot::kFlamingoPairs) {
        if (!pilot::validFlamingoPairSlot(p)) continue;
        if (seen.test(p.slot)) { rejected.set(p.slot); continue; }
        seen.set(p.slot);
        unsigned keyMatches = 0, exactMatches = 0;
        const auto* mg = mgMarkers[p.slot];
        for (const auto& m : gamersky.markers) {
            if (m.id != p.gsId && m.progressKey != p.gsKey) continue;
            ++keyMatches;
            if (mg && m.source == MapSource::Gamersky && m.catIndex >= 0 &&
                m.catIndex < static_cast<int>(gamersky.categories.size()) &&
                gamersky.categories[m.catIndex].id == p.gsCategory &&
                pilot::findFlamingoPair(m.id, m.catId, m.progressKey, m.title) == &p &&
                std::hypot(m.wx - mg->wx, m.wy - mg->wy) <= pilot::flamingoPairMaxDistance(p)) ++exactMatches;
        }
        if (keyMatches == 1 && exactMatches == 1) m_pilotGsFlamingoValidMask.set(p.slot);
        else vh::log("CollectiblePilot 7.2V flamingo GS mapping rejected: %s", p.gsKey.data());
    }
    m_pilotGsFlamingoValidMask &= ~rejected;
    vh::log("CollectiblePilot 7.2V flamingos validated MG=%u GS=%u",
        static_cast<unsigned>(m_pilotFlamingoValidMask.count()), static_cast<unsigned>(m_pilotGsFlamingoValidMask.count()));
}

void MapDataStore::validateExplorationMappings() {
    m_pilotExplorationValidMask.reset();
    m_pilotGsExplorationValidMask.reset();
    std::array<const Marker*, pilot::kExplorationItems.size()> mgMarkers{};
    for (size_t i = 0; i < pilot::kExplorationItems.size(); ++i) {
        const auto& e = pilot::kExplorationItems[i];
        unsigned keyMatches = 0, exactMatches = 0;
        const Marker* matched = nullptr;
        for (const auto& m : mapgenie.markers) {
            if (m.id != e.id && m.progressKey != e.progressKey) continue;
            ++keyMatches;
            if (m.source == MapSource::MapGenie && m.catIndex >= 0 &&
                m.catIndex < static_cast<int>(mapgenie.categories.size()) &&
                mapgenie.categories[m.catIndex].id == e.category &&
                pilot::findExplorationItem(m.id, m.catId, m.progressKey, m.title) == static_cast<int>(i)) {
                ++exactMatches;
                matched = &m;
            }
        }
        if (keyMatches == 1 && exactMatches == 1) {
            m_pilotExplorationValidMask.set(i);
            mgMarkers[i] = matched;
        } else vh::log("CollectiblePilot 7.2V exploration MG mapping rejected: %s", e.progressKey.data());
    }
    pilot::ExplorationMask seen, rejected;
    for (const auto& p : pilot::kExplorationPairs) {
        if (!pilot::validExplorationPairSlot(p)) continue;
        if (seen.test(p.slot)) { rejected.set(p.slot); continue; }
        seen.set(p.slot);
        unsigned keyMatches = 0, exactMatches = 0;
        const auto* mg = mgMarkers[p.slot];
        for (const auto& m : gamersky.markers) {
            if (m.id != p.gsId && m.progressKey != p.gsKey) continue;
            ++keyMatches;
            if (mg && m.source == MapSource::Gamersky && m.catIndex >= 0 &&
                m.catIndex < static_cast<int>(gamersky.categories.size()) &&
                gamersky.categories[m.catIndex].id == p.gsCategory &&
                pilot::findExplorationPair(m.id, m.catId, m.progressKey, m.title) == &p &&
                std::hypot(m.wx - mg->wx, m.wy - mg->wy) <= pilot::kExplorationPairMaxDistance) ++exactMatches;
        }
        if (keyMatches == 1 && exactMatches == 1) m_pilotGsExplorationValidMask.set(p.slot);
        else vh::log("CollectiblePilot 7.2V exploration GS mapping rejected: %s", p.gsKey.data());
    }
    m_pilotGsExplorationValidMask &= ~rejected;
    vh::log("CollectiblePilot 7.2V explorations validated MG=%u GS=%u",
        static_cast<unsigned>(m_pilotExplorationValidMask.count()), static_cast<unsigned>(m_pilotGsExplorationValidMask.count()));
}

void MapDataStore::recountPilotEffective() {
    // Per-source marker counts are the union of manual and game states.
    auto recount = [&](Dataset& ds) {
        ds.recountCollected(progress);
        for (const auto& m : ds.markers) {
            if (isGameCollected(m) && !progress.isCollected(m.progressKey) &&
                m.catIndex >= 0 && m.catIndex < static_cast<int>(ds.categories.size()))
                ++ds.categories[m.catIndex].collectedCount;
        }
    };
    recount(mapgenie);
    recount(gamersky);
}

bool MapDataStore::applyPilotSnapshot(const pilot::Snapshot& snapshot) {
    if (m_pilot == snapshot) return false;
    const auto before = m_pilot.positiveMask() & m_pilotValidMask;
    const auto beforeGs = pilot::gamerskyPositiveMask(m_pilot, m_pilotGamerskyValidMask, m_pilotGamerskyEnabled);
    const auto beforeLocations = m_pilot.locationPositiveMask() & m_pilotLocationValidMask;
    const auto beforeGsLocations = pilot::gamerskyLocationMask(m_pilot, m_pilotGsLocationValidMask, m_pilotGsLocationsEnabled);
    const auto beforeTreasures = m_pilot.treasurePositiveMask() & m_pilotTreasureValidMask;
    const auto beforeGsTreasures = pilot::gamerskyTreasureMask(m_pilot, m_pilotGsTreasureValidMask, m_pilotGsTreasuresEnabled);
    const auto beforeFlamingos = m_pilot.flamingoPositiveMask() & m_pilotFlamingoValidMask;
    const auto beforeGsFlamingos = m_pilot.flamingoPositiveMask() & m_pilotGsFlamingoValidMask;
    const auto beforeExploration = m_pilot.explorationPositiveMask() & m_pilotExplorationValidMask;
    const auto beforeGsExploration = m_pilot.explorationPositiveMask() & m_pilotGsExplorationValidMask;
    // Clear opt-in on disable or return to verified-only mode, even when no positive exists.
    if (!snapshot.enabled() || !snapshot.expanded) m_pilotGamerskyEnabled = false;
    if (!pilot::allowGamerskyLocations(snapshot, true)) m_pilotGsLocationsEnabled = false;
    if (!pilot::allowGamerskyTreasures(snapshot, true)) m_pilotGsTreasuresEnabled = false;
    m_pilot = snapshot;
    const auto after = m_pilot.positiveMask() & m_pilotValidMask;
    const auto afterGs = pilot::gamerskyPositiveMask(m_pilot, m_pilotGamerskyValidMask, m_pilotGamerskyEnabled);
    const auto afterLocations = m_pilot.locationPositiveMask() & m_pilotLocationValidMask;
    const auto afterGsLocations = pilot::gamerskyLocationMask(m_pilot, m_pilotGsLocationValidMask, m_pilotGsLocationsEnabled);
    const auto afterTreasures = m_pilot.treasurePositiveMask() & m_pilotTreasureValidMask;
    const auto afterGsTreasures = pilot::gamerskyTreasureMask(m_pilot, m_pilotGsTreasureValidMask, m_pilotGsTreasuresEnabled);
    const auto afterFlamingos = m_pilot.flamingoPositiveMask() & m_pilotFlamingoValidMask;
    const auto afterGsFlamingos = m_pilot.flamingoPositiveMask() & m_pilotGsFlamingoValidMask;
    const auto afterExploration = m_pilot.explorationPositiveMask() & m_pilotExplorationValidMask;
    const auto afterGsExploration = m_pilot.explorationPositiveMask() & m_pilotGsExplorationValidMask;
    if (before == after && beforeGs == afterGs && beforeLocations == afterLocations &&
        beforeGsLocations == afterGsLocations && beforeTreasures == afterTreasures &&
        beforeGsTreasures == afterGsTreasures && beforeFlamingos == afterFlamingos &&
        beforeGsFlamingos == afterGsFlamingos && beforeExploration == afterExploration &&
        beforeGsExploration == afterGsExploration) return false;
    recountPilotEffective();
    return true;
}

bool MapDataStore::setPilotGamerskyEnabled(bool enabled) {
    const bool next = pilot::allowGamersky(m_pilot, enabled);
    if (next == m_pilotGamerskyEnabled) return false;
    m_pilotGamerskyEnabled = next;
    recountPilotEffective();
    return true;
}

unsigned MapDataStore::pilotAppliedCount() const noexcept {
    // Only canonical MG slots, one unique card per hash even in merged mode.
    return static_cast<unsigned>((m_pilot.positiveMask() & m_pilotValidMask).count());
}

unsigned MapDataStore::pilotGamerskyAppliedCount() const noexcept {
    return static_cast<unsigned>(pilot::gamerskyPositiveMask(m_pilot, m_pilotGamerskyValidMask, m_pilotGamerskyEnabled).count());
}

bool MapDataStore::setPilotGsLocationsEnabled(bool enabled) {
    const bool next = pilot::allowGamerskyLocations(m_pilot, enabled);
    if (next == m_pilotGsLocationsEnabled) return false;
    m_pilotGsLocationsEnabled = next;
    recountPilotEffective();
    return true;
}

unsigned MapDataStore::pilotLocationAppliedCount() const noexcept {
    return static_cast<unsigned>((m_pilot.locationPositiveMask() & m_pilotLocationValidMask).count());
}
unsigned MapDataStore::pilotGsLocationAppliedCount() const noexcept {
    return static_cast<unsigned>(pilot::gamerskyLocationMask(m_pilot, m_pilotGsLocationValidMask, m_pilotGsLocationsEnabled).count());
}

bool MapDataStore::setPilotGsTreasuresEnabled(bool enabled) {
    const bool next = pilot::allowGamerskyTreasures(m_pilot, enabled);
    if (next == m_pilotGsTreasuresEnabled) return false;
    m_pilotGsTreasuresEnabled = next;
    recountPilotEffective();
    return true;
}

unsigned MapDataStore::pilotTreasureAppliedCount() const noexcept {
    return static_cast<unsigned>((m_pilot.treasurePositiveMask() & m_pilotTreasureValidMask).count());
}
unsigned MapDataStore::pilotGsTreasureAppliedCount() const noexcept {
    return static_cast<unsigned>(pilot::gamerskyTreasureMask(m_pilot, m_pilotGsTreasureValidMask, m_pilotGsTreasuresEnabled).count());
}

const Marker* MapDataStore::getMarker(const MarkerRef& ref) const {
    if (!ref.valid()) return nullptr;
    const auto& ds = datasetFor(ref.source);
    if (ref.index < 0 || ref.index >= static_cast<int>(ds.markers.size())) return nullptr;
    return &ds.markers[ref.index];
}

const Category* MapDataStore::getCategory(const MarkerRef& ref) const {
    const Marker* m = getMarker(ref);
    if (!m || m->catIndex < 0) return nullptr;
    const auto& ds = datasetFor(ref.source);
    if (m->catIndex >= static_cast<int>(ds.categories.size())) return nullptr;
    return &ds.categories[m->catIndex];
}

void MapDataStore::search(MapSource activeSource, const std::string& utf8Query,
                          double playerWx, double playerWy, bool hideCollected,
                          std::vector<MarkerRef>& outResults, size_t maxResults) const {
    outResults.clear();
    std::string q = toLowerAscii(utf8Query);
    if (q.empty()) return;

    struct Scored {
        MarkerRef ref;
        int score;
        double dist;
    };
    std::vector<Scored> hits;

    auto scanDataset = [&](const Dataset& ds) {
        if (!ds.loaded) return;
        for (int i = 0; i < static_cast<int>(ds.markers.size()); ++i) {
            const auto& m = ds.markers[i];
            if (hideCollected && isCollected(m)) continue;
            int score = 0;
            const std::string titleViLower = MapDataStore::toLowerAscii(m.titleVi);
            const std::string descViLower = MapDataStore::toLowerAscii(m.descVi);
            if (m.titleLower.find(q) != std::string::npos ||
                (!titleViLower.empty() && titleViLower.find(q) != std::string::npos)) {
                score = (m.titleLower.rfind(q, 0) == 0 || (!titleViLower.empty() && titleViLower.rfind(q, 0) == 0)) ? 3 : 2;
            } else if (m.catIndex >= 0 &&
                       (toLowerAscii(ds.categories[m.catIndex].name).find(q) != std::string::npos ||
                        (!ds.categories[m.catIndex].nameVi.empty() && toLowerAscii(ds.categories[m.catIndex].nameVi).find(q) != std::string::npos))) {
                score = 2;
            } else if ((!m.desc.empty() && toLowerAscii(m.desc).find(q) != std::string::npos) ||
                       (!descViLower.empty() && descViLower.find(q) != std::string::npos)) {
                score = 1;
            }
            if (score > 0) {
                double d = std::hypot(m.wx - playerWx, m.wy - playerWy);
                hits.push_back({{ds.source, i}, score, d});
            }
        }
    };

    if (activeSource == MapSource::Gamersky || activeSource == MapSource::Both) scanDataset(gamersky);
    if (activeSource == MapSource::MapGenie || activeSource == MapSource::Both) scanDataset(mapgenie);

    std::sort(hits.begin(), hits.end(), [](const Scored& a, const Scored& b) {
        if (a.score != b.score) return a.score > b.score;
        return a.dist < b.dist;
    });

    if (hits.size() > maxResults) hits.resize(maxResults);
    outResults.reserve(hits.size());
    for (const auto& h : hits) outResults.push_back(h.ref);
}

void MapDataStore::totalsFor(MapSource activeSource, int& outCollected, int& outTotal) const {
    outCollected = 0;
    outTotal = 0;
    auto addDs = [&](const Dataset& ds) {
        for (const auto& c : ds.categories) {
            outTotal += c.totalCount;
            outCollected += c.collectedCount;
        }
    };
    if (activeSource == MapSource::Gamersky || activeSource == MapSource::Both) addDs(gamersky);
    if (activeSource == MapSource::MapGenie || activeSource == MapSource::Both) addDs(mapgenie);
}

}  // namespace lmap
