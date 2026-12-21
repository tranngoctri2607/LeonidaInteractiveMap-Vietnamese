#pragma once
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>
#include "config.h"
#include "collectible_pairs.h"

namespace lmap {

struct IconRect {
    int x = 0, y = 0, w = 0, h = 0;
    bool valid() const { return w > 0 && h > 0; }
};

struct Category {
    int id = 0;
    int groupIndex = 0;
    MapSource source = MapSource::Gamersky;
    std::string name;
    std::wstring wname;
    std::string nameVi;
    std::wstring wnameVi;
    uint32_t rgb = 0x38E8FF;
    IconRect iconRect;
    bool enabled = false;
    int totalCount = 0;
    int collectedCount = 0;
};

struct CategoryGroup {
    int id = 0;
    MapSource source = MapSource::Gamersky;
    std::string name;
    std::wstring wname;
    std::string nameVi;
    std::wstring wnameVi;
    uint32_t rgb = 0x38E8FF;
    bool expanded = false;
    std::vector<int> categoryIndices;  // indices into Dataset::categories
};

struct RegionLabel {
    std::string name;
    std::wstring wname;
    std::string nameVi;
    std::wstring wnameVi;
    double tx = 0.0;
    double ty = 0.0;
};

struct Marker {
    int64_t id = 0;
    MapSource source = MapSource::Gamersky;
    int catId = 0;
    int catIndex = -1;     // index into Dataset::categories
    std::string progressKey;
    std::string title;
    std::wstring wtitle;
    std::string titleLower;
    std::string titleVi;
    std::wstring wtitleVi;
    std::string desc;
    std::wstring wdesc;
    std::string descVi;
    std::wstring wdescVi;

    const std::wstring& titleFor(UiLanguage language) const {
        return language == UiLanguage::Vi && !wtitleVi.empty() ? wtitleVi : wtitle;
    }
    const std::wstring& descFor(UiLanguage language) const {
        return language == UiLanguage::Vi && !wdescVi.empty() ? wdescVi : wdesc;
    }
    double tx = 0.0;       // normalized [0,1] in z=8 tile (127,127)
    double ty = 0.0;
    double wx = 0.0;       // calibrated GTA VI world coords
    double wy = 0.0;
};

struct Dataset {
    static constexpr int kGridN = 64;
    MapSource source = MapSource::Gamersky;
    bool loaded = false;
    std::vector<CategoryGroup> groups;
    std::vector<Category> categories;
    std::unordered_map<int, int> catIdToIndex;
    std::vector<RegionLabel> regions;
    std::vector<Marker> markers;
    std::vector<int> grid[kGridN * kGridN];

    bool loadFromJson(const std::filesystem::path& path, MapSource src, const ProgressStore& progress);
    void applyPresetCoreCollectibles();
    void setAllCategories(bool enabled);
    void toggleGroup(int groupIdx);
    void recountCollected(const ProgressStore& progress);
    void queryRect(double minTx, double minTy, double maxTx, double maxTy, std::vector<int>& outIndices) const;
};

struct MarkerRef {
    MapSource source = MapSource::Gamersky;
    int index = -1;
    bool valid() const { return index >= 0; }
    bool operator==(const MarkerRef& o) const { return source == o.source && index == o.index; }
    bool operator!=(const MarkerRef& o) const { return !(*this == o); }
};

// Coverage describes verified identity binding, not a completion state.
// "Mapped" may be an offline trial; only the existing positive mask hides markers.
enum class SyncCoverage { ManualOnly, GroupCountOnly, DiagnosticOnly, Mapped };

class MapDataStore {
public:
    Dataset gamersky;
    Dataset mapgenie;
    ProgressStore progress;
    std::filesystem::path progressPath;

    bool loadAll(const std::filesystem::path& baseDir);
    bool toggleCollected(const MarkerRef& ref);
    bool isCollected(const MarkerRef& ref) const;
    bool isCollected(const Marker& marker) const;
    bool isGameCollected(const Marker& marker) const;
    SyncCoverage syncCoverage(const Marker& marker) const;
    int pilotEntryFor(const Marker& marker) const;
    int pilotLocationFor(const Marker& marker) const;
    unsigned pilotLocationAppliedCount() const noexcept;
    unsigned pilotGsLocationAppliedCount() const noexcept;
    bool pilotGsLocationsEnabled() const noexcept { return m_pilotGsLocationsEnabled; }
    bool setPilotGsLocationsEnabled(bool enabled);
    pilot::LocationMask pilotLocationValidMask() const noexcept { return m_pilotLocationValidMask; }
    pilot::LocationMask pilotGsLocationValidMask() const noexcept { return m_pilotGsLocationValidMask; }
    int pilotTreasureFor(const Marker& marker) const;
    unsigned pilotTreasureAppliedCount() const noexcept;
    unsigned pilotGsTreasureAppliedCount() const noexcept;
    bool pilotGsTreasuresEnabled() const noexcept { return m_pilotGsTreasuresEnabled; }
    bool setPilotGsTreasuresEnabled(bool enabled);
    pilot::TreasureMask pilotTreasureValidMask() const noexcept { return m_pilotTreasureValidMask; }
    pilot::TreasureMask pilotGsTreasureValidMask() const noexcept { return m_pilotGsTreasureValidMask; }
    int pilotFlamingoFor(const Marker& marker) const;
    unsigned pilotFlamingoAppliedCount() const noexcept;
    unsigned pilotGsFlamingoAppliedCount() const noexcept;
    pilot::FlamingoMask pilotFlamingoValidMask() const noexcept { return m_pilotFlamingoValidMask; }
    pilot::FlamingoMask pilotGsFlamingoValidMask() const noexcept { return m_pilotGsFlamingoValidMask; }
    int pilotExplorationFor(const Marker& marker) const;
    unsigned pilotExplorationAppliedCount() const noexcept;
    unsigned pilotGsExplorationAppliedCount() const noexcept;
    pilot::ExplorationMask pilotExplorationValidMask() const noexcept { return m_pilotExplorationValidMask; }
    pilot::ExplorationMask pilotGsExplorationValidMask() const noexcept { return m_pilotGsExplorationValidMask; }
    bool applyPilotSnapshot(const pilot::Snapshot& snapshot);
    const pilot::Snapshot& pilotSnapshot() const noexcept { return m_pilot; }
    unsigned pilotAppliedCount() const noexcept;
    unsigned pilotGamerskyAppliedCount() const noexcept;
    bool pilotGamerskyEnabled() const noexcept { return m_pilotGamerskyEnabled; }
    bool setPilotGamerskyEnabled(bool enabled);
    pilot::Mask pilotGamerskyValidMask() const noexcept { return m_pilotGamerskyValidMask; }
    pilot::Mask pilotValidMask() const noexcept { return m_pilotValidMask; }

    const Dataset& datasetFor(MapSource src) const {
        return src == MapSource::MapGenie ? mapgenie : gamersky;
    }
    Dataset& datasetFor(MapSource src) {
        return src == MapSource::MapGenie ? mapgenie : gamersky;
    }

    const Marker* getMarker(const MarkerRef& ref) const;
    const Category* getCategory(const MarkerRef& ref) const;

    void search(MapSource activeSource, const std::string& utf8Query,
                double playerWx, double playerWy, bool hideCollected,
                std::vector<MarkerRef>& outResults, size_t maxResults = 120) const;

    void totalsFor(MapSource activeSource, int& outCollected, int& outTotal) const;

    static std::wstring utf8ToWide(const std::string& s);
    static std::string wideToUtf8(const std::wstring& w);
    static std::string toLowerAscii(const std::string& s);

private:
    mutable std::mutex m_saveMtx;
    pilot::Snapshot m_pilot{};
    pilot::Mask m_pilotValidMask{};
    pilot::Mask m_pilotGamerskyValidMask{};
    bool m_pilotGamerskyEnabled = false;
    pilot::LocationMask m_pilotLocationValidMask{};
    pilot::LocationMask m_pilotGsLocationValidMask{};
    bool m_pilotGsLocationsEnabled = false;
    void validateLocationMappings();
    pilot::TreasureMask m_pilotTreasureValidMask{};
    pilot::TreasureMask m_pilotGsTreasureValidMask{};
    bool m_pilotGsTreasuresEnabled = false;
    void validateTreasureMappings();
    pilot::FlamingoMask m_pilotFlamingoValidMask{};
    pilot::FlamingoMask m_pilotGsFlamingoValidMask{};
    void validateFlamingoMappings();
    pilot::ExplorationMask m_pilotExplorationValidMask{};
    pilot::ExplorationMask m_pilotGsExplorationValidMask{};
    void validateExplorationMappings();
    void validatePilotMappings();
    void recountPilotEffective();
};

}  // namespace lmap
