#pragma once
#include <array>
#include <algorithm>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string_view>

namespace lmap::pilot {

// Verified seeds first, followed by exact offline catalog candidates sorted by ID.
struct Entry {
    int64_t id;
    int category;
    std::string_view progressKey;
    std::string_view title;
    uint32_t hash;
    bool apply; // verified runtime seed
    bool trialAllowed; // false for known unresolved runtime contradictions
};
inline constexpr std::array<Entry, 479> kEntries{{
#include "collectible_catalog.inc"
}};
inline constexpr std::array<Entry, 94> kLocations{{
#include "location_catalog.inc"
}};
inline constexpr std::array<Entry, 41> kTreasures{{
#include "treasure_catalog.inc"
}};
// 7.2J: size follows the reviewed catalog; no inferred hashes or runtime imports.
inline constexpr auto kFlamingos = std::to_array<Entry>({
#include "flamingo_catalog.inc"
});
using FlamingoMask = std::bitset<kFlamingos.size()>;
// Research has no Entry flags, pair slot, findFlamingo binding or progress mask.
struct FlamingoResearchEntry {
    int64_t id;
    std::string_view progressKey;
    uint32_t hash;
};
inline constexpr auto kFlamingoResearch = std::to_array<FlamingoResearchEntry>({
#include "flamingo_research.inc"
});
inline constexpr size_t kFlamingoLegacyCount = 11;
static_assert(kFlamingos.size() == 15 && kFlamingoResearch.size() == 35);
inline constexpr auto kExplorationItems = std::to_array<Entry>({
#include "exploration_catalog.inc"
});
using ExplorationMask = std::bitset<kExplorationItems.size()>;
inline constexpr uint32_t kFlamingoCategory = 0x66D7B9DDu;
inline constexpr uint32_t kFlamingoSubcategory = 0u;
inline constexpr int kFlamingoMapCount = 125; // dataset size, not a verified game maximum
static_assert(kFlamingos.size() >= 2 && kFlamingos.size() <= kFlamingoMapCount);
inline constexpr size_t kTreasureSeedCount = 2;
enum class TreasureMode { Off, Seeds, Trial };
inline constexpr TreasureMode nextTreasureMode(TreasureMode m) noexcept {
    return m == TreasureMode::Off ? TreasureMode::Seeds :
           m == TreasureMode::Seeds ? TreasureMode::Trial : TreasureMode::Off;
}
using TreasureMask = std::bitset<kTreasures.size()>;
inline constexpr size_t kCoreCount = 5;
enum class LocationMode { Off, Verified, Trial };
inline constexpr LocationMode nextLocationMode(LocationMode m) noexcept {
    return m == LocationMode::Off ? LocationMode::Verified :
           m == LocationMode::Verified ? LocationMode::Trial : LocationMode::Off;
}
using LocationMask = std::bitset<kLocations.size()>;
inline constexpr size_t kBatchCount = 8;
inline constexpr uint64_t kBatchMs = 200;
inline constexpr uint64_t kRefreshMs = 15000;
using Mask = std::bitset<kEntries.size()>;
inline constexpr uint64_t kGetter = 0xB2C37E9607C2C225ull;
// 7.2H live console cross-check: category 0xA224761E with subcategories
// 0, 0xF00DFD81, 0x8C65C9C9 returned 7, 6, 1 respectively.
// These are group counts, NOT individual collectible identities.
inline constexpr uint64_t kBookGetter = 0x2FF01EA5AB9E37DEull;
inline constexpr uint32_t kBookCategory = 0xA224761Eu;
inline constexpr uint32_t kBookTotalSubcategory = 0u;
inline constexpr uint32_t kAmbientBookSubcategory = 0xF00DFD81u;
inline constexpr uint32_t kSwapBookSubcategory = 0x8C65C9C9u;
inline constexpr int kAmbientBookTotal = 27;
inline constexpr int kSwapBookTotal = 7;
inline constexpr int kBookTotal = kAmbientBookTotal + kSwapBookTotal;
inline constexpr size_t kBookReadCount = 3;
// 7.2L: named category IDs corroborated by catalog + ViceTrace(3)/(4).
// Raw group counts only; no confirmed game denominator or per-marker identity.
inline constexpr std::array<uint32_t, 4> kExplorationCategories{0x3C1FF692u, 0x8B41AF94u, 0x595A1E75u, 0xA79C78FAu};
inline constexpr int kExplorationSanityLimit = 4096; // defensive bound, NOT game maximum
inline constexpr size_t kExplorationReadCount = kExplorationCategories.size();
// 7.2M: StreetArtAholTrash; canonical sign-extended category observed in trace.
inline constexpr uint32_t kAholCategory = 0x9179D7B0u;
inline constexpr uint32_t kAholSubcategory = 0u;
static_assert(kBookReadCount <= kBatchCount);
// Supported build from the baseline native camera/reference. Never bypass
// this gate for a different or unknown build; obtain evidence first.
inline constexpr uint32_t kSupportedBuild = 1794606036u;
inline constexpr uint64_t kPollMs = 2000;
inline constexpr int kUnknown = -1;

enum class Status { Off, Waiting, Unsupported, Unavailable, Ready, Scanning };
struct BookCounts {
    int total = kUnknown;
    int ambient = kUnknown;
    int swaps = kUnknown;
    bool complete() const noexcept {
        return total >= 0 && total <= kBookTotal &&
            ambient >= 0 && ambient <= kAmbientBookTotal &&
            swaps >= 0 && swaps <= kSwapBookTotal;
    }
    bool consistent() const noexcept { return complete() && total == ambient + swaps; }
    bool mismatch() const noexcept { return complete() && !consistent(); }
    bool operator==(const BookCounts&) const = default;
};
struct Snapshot {
    uint64_t generation = 0;
    Status status = Status::Off;
    uint32_t reportedBuild = 0;
    bool expanded = false;
    LocationMode locationMode = LocationMode::Off;
    TreasureMode treasureMode = TreasureMode::Off;
    bool bookCountEnabled = false;
    BookCounts books;
    bool flamingoEnabled = false;
    int flamingoTotal = kUnknown;
    std::array<int, kFlamingos.size()> flamingoCounts = [] {
        std::array<int, kFlamingos.size()> a{}; a.fill(kUnknown); return a;
    }();
    std::array<int, kFlamingoResearch.size()> flamingoResearchCounts = [] {
        std::array<int, kFlamingoResearch.size()> a{}; a.fill(kUnknown); return a;
    }();
    bool explorationCountsEnabled = false;
    std::array<int, kExplorationReadCount> explorationCounts = [] {
        std::array<int, kExplorationReadCount> a{}; a.fill(kUnknown); return a;
    }();
    std::array<int, kExplorationItems.size()> explorationItemCounts = [] {
        std::array<int, kExplorationItems.size()> a{}; a.fill(kUnknown); return a;
    }();
    bool aholEnabled = false;
    int aholTotal = kUnknown;
    size_t scanned = 0;
    std::array<int, kEntries.size()> counts = [] {
        std::array<int, kEntries.size()> a{}; a.fill(kUnknown); return a;
    }();
    std::array<int, kLocations.size()> locationCounts = [] {
        std::array<int, kLocations.size()> a{}; a.fill(kUnknown); return a;
    }();
    std::array<int, kTreasures.size()> treasureCounts = [] {
        std::array<int, kTreasures.size()> a{}; a.fill(kUnknown); return a;
    }();
    bool enabled() const noexcept { return status != Status::Off; }
    bool allSupportedEnabled() const noexcept {
        return enabled() && expanded && locationMode == LocationMode::Trial &&
            treasureMode == TreasureMode::Trial && bookCountEnabled && flamingoEnabled && explorationCountsEnabled && aholEnabled;
    }
    size_t targetCount() const noexcept { return expanded ? kEntries.size() : kCoreCount; }
    size_t locationTargetCount() const noexcept {
        return !enabled() || locationMode == LocationMode::Off ? 0 :
            locationMode == LocationMode::Verified ? 1 : kLocations.size();
    }
    size_t treasureTargetCount() const noexcept {
        return !enabled() || treasureMode == TreasureMode::Off ? 0 :
            treasureMode == TreasureMode::Seeds ? kTreasureSeedCount : kTreasures.size();
    }
    size_t bookTargetCount() const noexcept { return enabled() && bookCountEnabled ? kBookReadCount : 0; }
    size_t flamingoTargetCount() const noexcept { return enabled() && flamingoEnabled ? kFlamingos.size() : 0; }
    size_t flamingoResearchTargetCount() const noexcept {
        return flamingoTargetCount() ? kFlamingoResearch.size() : 0;
    }
    size_t flamingoGroupTargetCount() const noexcept { return flamingoTargetCount() ? 1 : 0; }
    size_t explorationItemTargetCount() const noexcept { return enabled() && explorationCountsEnabled ? kExplorationItems.size() : 0; }
    size_t itemTargetCount() const noexcept { return targetCount() + locationTargetCount() + treasureTargetCount() + flamingoTargetCount() + flamingoResearchTargetCount() + explorationItemTargetCount(); }
    // Both groups require explicit opt-in; trace-only candidates still need an exact live 1.
    bool explorationPositive(size_t i) const noexcept {
        if (status != Status::Ready || i >= explorationItemTargetCount() ||
            !(kExplorationItems[i].apply || kExplorationItems[i].trialAllowed) ||
            explorationItemCounts[i] != 1) return false;
        // Preserve previously accepted slots. Inferred playlist identities must
        // additionally have a coherent complete group of exact binary reads.
        if (i < 4) return true;
        const size_t first = i == 4 ? 1 : 5;
        const size_t end = i == 4 ? 5 : 8;
        const size_t group = i == 4 ? 2 : 3;
        int sum = 0;
        for (size_t j = first; j < end; ++j) {
            const int n = explorationItemCounts[j];
            if (n != 0 && n != 1) return false;
            sum += n;
        }
        return explorationCounts[group] == sum;
    }
    ExplorationMask explorationPositiveMask() const noexcept {
        ExplorationMask mask;
        for (size_t i = 0; i < explorationItemTargetCount(); ++i)
            if (explorationPositive(i)) mask.set(i);
        return mask;
    }
    size_t explorationTargetCount() const noexcept { return enabled() && explorationCountsEnabled ? kExplorationReadCount : 0; }
    size_t aholTargetCount() const noexcept { return enabled() && aholEnabled ? 1 : 0; }
    size_t scanTargetCount() const noexcept { return itemTargetCount() + bookTargetCount() + flamingoGroupTargetCount() + explorationTargetCount() + aholTargetCount(); }
    int aholFound() const noexcept {
        return status == Status::Ready && aholTargetCount() &&
            aholTotal >= 0 && aholTotal <= kExplorationSanityLimit ? aholTotal : kUnknown;
    }
    int explorationFound(size_t i) const noexcept {
        return status == Status::Ready && i < explorationTargetCount() &&
            explorationCounts[i] >= 0 && explorationCounts[i] <= kExplorationSanityLimit
            ? explorationCounts[i] : kUnknown;
    }
    int flamingosFound() const noexcept {
        return status == Status::Ready && flamingoTargetCount() && flamingoTotal >= 0
            ? flamingoTotal : kUnknown;
    }
    int flamingoResearchKnown() const noexcept {
        if (status != Status::Ready || !flamingoResearchTargetCount()) return kUnknown;
        return static_cast<int>(std::count_if(flamingoResearchCounts.begin(), flamingoResearchCounts.end(),
            [](int n) { return n == 0 || n == 1; }));
    }
    int flamingoResearchOnes() const noexcept {
        return flamingoResearchKnown() == kUnknown ? kUnknown :
            static_cast<int>(std::count(flamingoResearchCounts.begin(), flamingoResearchCounts.end(), 1));
    }
    // 7.2V: the four probe-backed keys remain trial until persistence is
    // confirmed in game. On every sweep, require exact binary reads of all
    // mapped flamingos and a category total that covers these positives.
    // The group may exceed the mapped sum (unmapped collectibles exist).
    // Never derive individual positives from the group or research values.
    bool flamingoTrialConsistent() const noexcept {
        if (status != Status::Ready || !flamingoTargetCount() ||
            flamingoTotal < 0 || flamingoTotal > kFlamingoMapCount) return false;
        int sum = 0;
        for (int n : flamingoCounts) {
            if (n != 0 && n != 1) return false;
            sum += n;
        }
        return flamingoTotal >= sum;
    }
    bool flamingoPositive(size_t i) const noexcept {
        if (status != Status::Ready || i >= flamingoTargetCount() ||
            !(kFlamingos[i].apply || kFlamingos[i].trialAllowed) || flamingoCounts[i] != 1)
            return false;
        return i < kFlamingoLegacyCount || flamingoTrialConsistent();
    }
    FlamingoMask flamingoPositiveMask() const noexcept {
        FlamingoMask mask;
        for (size_t i = 0; i < flamingoTargetCount(); ++i)
            if (flamingoPositive(i)) mask.set(i);
        return mask;
    }
    bool booksVerified() const noexcept {
        return status == Status::Ready && bookTargetCount() && books.consistent();
    }
    int booksRead() const noexcept { return booksVerified() ? books.total : kUnknown; }
    int ambientBooksRead() const noexcept { return booksVerified() ? books.ambient : kUnknown; }
    int swapBooksRead() const noexcept { return booksVerified() ? books.swaps : kUnknown; }
    bool treasurePositive(size_t i) const noexcept {
        return status == Status::Ready && i < treasureTargetCount() &&
               (kTreasures[i].apply || (treasureMode == TreasureMode::Trial && kTreasures[i].trialAllowed)) &&
               treasureCounts[i] == 1;
    }
    TreasureMask treasurePositiveMask() const noexcept {
        TreasureMask mask;
        for (size_t i = 0; i < treasureTargetCount(); ++i)
            if (treasurePositive(i)) mask.set(i);
        return mask;
    }
    bool locationPositive(size_t i) const noexcept {
        return status == Status::Ready && i < locationTargetCount() &&
               (kLocations[i].apply || (locationMode == LocationMode::Trial && kLocations[i].trialAllowed)) &&
               locationCounts[i] == 1;
    }
    LocationMask locationPositiveMask() const noexcept {
        LocationMask mask;
        for (size_t i = 0; i < locationTargetCount(); ++i)
            if (locationPositive(i)) mask.set(i);
        return mask;
    }
    bool operator==(const Snapshot&) const = default;
    bool positive(size_t i) const noexcept {
        return status == Status::Ready && i < targetCount() &&
               (kEntries[i].apply || (expanded && kEntries[i].trialAllowed)) && counts[i] == 1;
    }
    Mask positiveMask() const noexcept {
        Mask mask;
        for (size_t i = 0; i < targetCount(); ++i)
            if (positive(i)) mask.set(i);
        return mask;
    }
};
inline int normalizeCount(std::optional<int32_t> n) noexcept {
    // Unique card/location, only 0 or 1 validated on current evidence.
    // Zero is a raw observation, not proof of absent/never collected.
    return n && (*n == 0 || *n == 1) ? static_cast<int>(*n) : kUnknown;
}
inline int normalizeBookCount(std::optional<int32_t> n, int maximum) noexcept {
    return n && *n >= 0 && *n <= maximum ? static_cast<int>(*n) : kUnknown;
}
inline int findEntry(int64_t id, int cat, std::string_view key, std::string_view title) noexcept {
    auto matches = [&](const Entry& e) {
        return id == e.id && cat == e.category && key == e.progressKey && title == e.title;
    };
    for (size_t i = 0; i < kCoreCount; ++i)
        if (matches(kEntries[i])) return static_cast<int>(i);
    auto it = std::lower_bound(kEntries.begin() + kCoreCount, kEntries.end(), id,
        [](const Entry& e, int64_t value) { return e.id < value; });
    return it != kEntries.end() && matches(*it) ? static_cast<int>(it - kEntries.begin()) : -1;
}
inline int findLocation(int64_t id, int cat, std::string_view key, std::string_view title) noexcept {
    const auto matches = [&](const Entry& e) {
        return id == e.id && cat == e.category && key == e.progressKey && title == e.title;
    };
    if (matches(kLocations.front())) return 0;
    auto it = std::lower_bound(kLocations.begin() + 1, kLocations.end(), id,
        [](const Entry& e, int64_t value) { return e.id < value; });
    return it != kLocations.end() && matches(*it) ? static_cast<int>(it - kLocations.begin()) : -1;
}
inline int findTreasure(int64_t id, int cat, std::string_view key, std::string_view title) noexcept {
    const auto matches = [&](const Entry& e) {
        return id == e.id && cat == e.category && key == e.progressKey && title == e.title;
    };
    for (size_t i = 0; i < kTreasureSeedCount; ++i)
        if (matches(kTreasures[i])) return static_cast<int>(i);
    auto it = std::lower_bound(kTreasures.begin() + kTreasureSeedCount, kTreasures.end(), id,
        [](const Entry& e, int64_t value) { return e.id < value; });
    return it != kTreasures.end() && matches(*it) ? static_cast<int>(it - kTreasures.begin()) : -1;
}
inline int findFlamingo(int64_t id, int cat, std::string_view key, std::string_view title) noexcept {
    for (size_t i = 0; i < kFlamingos.size(); ++i) {
        const auto& e = kFlamingos[i];
        if (id == e.id && cat == e.category && key == e.progressKey && title == e.title)
            return static_cast<int>(i);
    }
    return -1;
}
inline int findExplorationItem(int64_t id, int cat, std::string_view key, std::string_view title) noexcept {
    for (size_t i = 0; i < kExplorationItems.size(); ++i) {
        const auto& e = kExplorationItems[i];
        if (id == e.id && cat == e.category && key == e.progressKey && title == e.title)
            return static_cast<int>(i);
    }
    return -1;
}
inline bool effectiveCollected(bool manual, bool gamePositive) noexcept {
    return manual || gamePositive;
}

// A request generation prevents results from an earlier session from appearing
// after disable/re-enable. Only the script thread calls natives.
class Channel {
public:
    Snapshot read() const {
        std::lock_guard<std::mutex> lk(m_mutex);
        return m_value;
    }
    Snapshot setEnabled(bool enabled) {
        std::lock_guard<std::mutex> lk(m_mutex);
        if (m_value.enabled() == enabled) return m_value;
        const auto next = m_value.generation + 1;
        m_value = {};
        m_value.generation = next;
        m_value.status = enabled ? Status::Waiting : Status::Off;
        return m_value;
    }
    // One explicit opt-in, one generation, no intermediate partially enabled request.
    Snapshot enableAllSupported() {
        std::lock_guard<std::mutex> lk(m_mutex);
        if (m_value.allSupportedEnabled()) return m_value;
        const auto next = m_value.generation + 1;
        m_value = {};
        m_value.generation = next;
        m_value.status = Status::Waiting;
        m_value.expanded = true;
        m_value.locationMode = LocationMode::Trial;
        m_value.treasureMode = TreasureMode::Trial;
        m_value.bookCountEnabled = true;
        m_value.flamingoEnabled = true;
        m_value.explorationCountsEnabled = true;
        m_value.aholEnabled = true;
        return m_value;
    }
    Snapshot setExpanded(bool expanded) {
        std::lock_guard<std::mutex> lk(m_mutex);
        if (!m_value.enabled() || m_value.expanded == expanded) return m_value;
        const auto next = m_value.generation + 1;
        const auto locationMode = m_value.locationMode;
        const auto treasureMode = m_value.treasureMode;
        const bool books = m_value.bookCountEnabled;
        const bool flamingos = m_value.flamingoEnabled;
        const bool exploration = m_value.explorationCountsEnabled;
        const bool ahol = m_value.aholEnabled;
        m_value = {};
        m_value.aholEnabled = ahol;
        m_value.explorationCountsEnabled = exploration;
        m_value.flamingoEnabled = flamingos;
        m_value.generation = next;
        m_value.bookCountEnabled = books;
        m_value.expanded = expanded;
        m_value.locationMode = locationMode;
        m_value.treasureMode = treasureMode;
        m_value.status = Status::Waiting;
        return m_value;
    }
    Snapshot setLocationMode(LocationMode mode) {
        std::lock_guard<std::mutex> lk(m_mutex);
        if (!m_value.enabled() || m_value.locationMode == mode) return m_value;
        const auto next = m_value.generation + 1;
        const bool expanded = m_value.expanded;
        const auto treasureMode = m_value.treasureMode;
        const bool books = m_value.bookCountEnabled;
        const bool flamingos = m_value.flamingoEnabled;
        const bool exploration = m_value.explorationCountsEnabled;
        const bool ahol = m_value.aholEnabled;
        m_value = {};
        m_value.aholEnabled = ahol;
        m_value.explorationCountsEnabled = exploration;
        m_value.flamingoEnabled = flamingos;
        m_value.generation = next;
        m_value.bookCountEnabled = books;
        m_value.expanded = expanded;
        m_value.locationMode = mode;
        m_value.treasureMode = treasureMode;
        m_value.status = Status::Waiting;
        return m_value;
    }
    Snapshot setTreasureMode(TreasureMode mode) {
        std::lock_guard<std::mutex> lk(m_mutex);
        if (!m_value.enabled() || m_value.treasureMode == mode) return m_value;
        const auto next = m_value.generation + 1;
        const bool expanded = m_value.expanded;
        const auto locationMode = m_value.locationMode;
        const bool books = m_value.bookCountEnabled;
        const bool flamingos = m_value.flamingoEnabled;
        const bool exploration = m_value.explorationCountsEnabled;
        const bool ahol = m_value.aholEnabled;
        m_value = {};
        m_value.aholEnabled = ahol;
        m_value.explorationCountsEnabled = exploration;
        m_value.flamingoEnabled = flamingos;
        m_value.generation = next;
        m_value.bookCountEnabled = books;
        m_value.expanded = expanded;
        m_value.locationMode = locationMode;
        m_value.treasureMode = mode;
        m_value.status = Status::Waiting;
        return m_value;
    }
    Snapshot setBookCountEnabled(bool enabled) {
        std::lock_guard<std::mutex> lk(m_mutex);
        if (!m_value.enabled() || m_value.bookCountEnabled == enabled) return m_value;
        ++m_value.generation;
        m_value.bookCountEnabled = enabled;
        m_value.books = {};
        // This mode only adds/removes group counts. Preserve completed item masks
        // during the rescan, so already-hidden markers do not flash back.
        if (m_value.status == Status::Ready) {
            m_value.scanned = std::min(m_value.scanned, m_value.itemTargetCount() + m_value.flamingoGroupTargetCount() + m_value.explorationTargetCount() + m_value.aholTargetCount());
        } else {
            m_value.status = Status::Waiting;
            m_value.scanned = 0;
        }
        return m_value;
    }
    Snapshot setFlamingoEnabled(bool enabled) {
        std::lock_guard<std::mutex> lk(m_mutex);
        if (!m_value.enabled() || m_value.flamingoEnabled == enabled) return m_value;
        ++m_value.generation;
        m_value.flamingoEnabled = enabled;
        m_value.flamingoCounts.fill(kUnknown);
        m_value.flamingoResearchCounts.fill(kUnknown);
        m_value.flamingoTotal = kUnknown;
        // Only this group loses its results. Retain other completed masks.
        if (m_value.status == Status::Ready) {
            m_value.scanned = std::min(m_value.scanned,
                m_value.itemTargetCount() + m_value.bookTargetCount() + m_value.explorationTargetCount() + m_value.aholTargetCount());
        } else {
            m_value.status = Status::Waiting;
            m_value.scanned = 0;
        }
        return m_value;
    }
    Snapshot setExplorationCountsEnabled(bool enabled) {
        std::lock_guard<std::mutex> lk(m_mutex);
        if (!m_value.enabled() || m_value.explorationCountsEnabled == enabled) return m_value;
        ++m_value.generation;
        m_value.explorationCountsEnabled = enabled;
        m_value.explorationCounts.fill(kUnknown);
        m_value.explorationItemCounts.fill(kUnknown);
        // Invalidate only exploration; preserve other completed item masks.
        if (m_value.status == Status::Ready) {
            m_value.scanned = std::min(m_value.scanned,
                m_value.scanTargetCount() - m_value.explorationTargetCount() - m_value.explorationItemTargetCount());
        } else {
            m_value.status = Status::Waiting;
            m_value.scanned = 0;
        }
        return m_value;
    }
    Snapshot setAholEnabled(bool enabled) {
        std::lock_guard<std::mutex> lk(m_mutex);
        if (!m_value.enabled() || m_value.aholEnabled == enabled) return m_value;
        ++m_value.generation;
        m_value.aholEnabled = enabled;
        m_value.aholTotal = kUnknown;
        // Count-only: retain other completed results during the rescan.
        if (m_value.status == Status::Ready) {
            m_value.scanned = std::min(m_value.scanned, m_value.scanTargetCount() - m_value.aholTargetCount());
        } else {
            m_value.status = Status::Waiting;
            m_value.scanned = 0;
        }
        return m_value;
    }
    bool publish(const Snapshot& value) {
        std::lock_guard<std::mutex> lk(m_mutex);
        if (!m_value.enabled() || !value.enabled() ||
            value.generation != m_value.generation || value.expanded != m_value.expanded ||
            value.locationMode != m_value.locationMode || value.treasureMode != m_value.treasureMode ||
            value.bookCountEnabled != m_value.bookCountEnabled ||
            value.flamingoEnabled != m_value.flamingoEnabled ||
            value.explorationCountsEnabled != m_value.explorationCountsEnabled ||
            value.aholEnabled != m_value.aholEnabled) return false;
        m_value = value;
        return true;
    }
private:
    mutable std::mutex m_mutex;
    Snapshot m_value;
};

// Portable scheduler. Unavailable/loading/mismatched build always clear game
// state, never call the getter. Rate limit even failed reads.
class Poller {
public:
    // Retain the item-only interface for legacy policy integrations/tests.
    template<class Available, class Read>
    std::optional<Snapshot> step(const Snapshot& request, uint64_t nowMs, uint32_t build,
                                 bool playerReady, Available&& available, Read&& read) {
        return step(request, nowMs, build, playerReady, available, read,
                    [](uint32_t, uint32_t) -> std::optional<int32_t> { return std::nullopt; });
    }

    template<class Available, class Read, class ReadBooks>
    std::optional<Snapshot> step(const Snapshot& request, uint64_t nowMs, uint32_t build,
                                 bool playerReady, Available&& available, Read&& read, ReadBooks&& readBooks) {
        if (!request.enabled()) {
            m_generation = request.generation;
            m_next = 0;
            m_cursor = 0;
            return std::nullopt;
        }
        if (m_generation != request.generation) {
            m_generation = request.generation;
            m_next = 0;
            m_cursor = 0;
        }
        Snapshot next;
        next.generation = request.generation;
        next.expanded = request.expanded;
        next.locationMode = request.locationMode;
        next.treasureMode = request.treasureMode;
        next.bookCountEnabled = request.bookCountEnabled;
        next.flamingoEnabled = request.flamingoEnabled;
        next.explorationCountsEnabled = request.explorationCountsEnabled;
        next.aholEnabled = request.aholEnabled;
        next.reportedBuild = build;
        const auto transition = [&](Status status) -> std::optional<Snapshot> {
            m_cursor = 0;
            next.status = status;
            if (request == next) return std::nullopt;
            return next;
        };
        if (build != kSupportedBuild) return transition(Status::Unsupported);
        if (!playerReady) return transition(Status::Waiting);
        // The shared 200ms floor survives changes of mode/generation. This
        // prevents rapid toggles from issuing overlapping native batches.
        if (nowMs < m_next || nowMs < m_batchUntil) return std::nullopt;
        const bool batch = request.scanTargetCount() > kBatchCount;
        m_next = nowMs + (batch ? kBatchMs : kPollMs);
        if (!available()) return transition(Status::Unavailable);
        m_batchUntil = nowMs + kBatchMs;
        if (m_cursor == 0) {
            m_pending.fill(kUnknown);
            m_pendingLocations.fill(kUnknown);
            m_pendingTreasures.fill(kUnknown);
            m_pendingBooks = {};
            m_pendingFlamingos.fill(kUnknown);
            m_pendingFlamingoResearch.fill(kUnknown);
            m_pendingFlamingoTotal = kUnknown;
            m_pendingExploration.fill(kUnknown);
            m_pendingExplorationItems.fill(kUnknown);
            m_pendingAhol = kUnknown;
        }
        const size_t cardCount = request.targetCount();
        const size_t locationEnd = cardCount + request.locationTargetCount();
        const size_t treasureEnd = locationEnd + request.treasureTargetCount();
        const size_t flamingoItemEnd = treasureEnd + request.flamingoTargetCount();
        const size_t flamingoResearchEnd = flamingoItemEnd + request.flamingoResearchTargetCount();
        const size_t itemEnd = request.itemTargetCount();
        const size_t bookEnd = itemEnd + request.bookTargetCount();
        const size_t flamingoEnd = bookEnd + request.flamingoGroupTargetCount();
        const size_t explorationEnd = flamingoEnd + request.explorationTargetCount();
        size_t end = std::min(request.scanTargetCount(), m_cursor + kBatchCount);
        // Read all three book counters together on the same script tick.
        // If insufficient capacity remains, finish items and defer the entire
        // triplet until the next batch (never exceed 8 calls per 200ms).
        if (request.bookTargetCount() && m_cursor < itemEnd &&
            end > itemEnd && end < bookEnd) end = itemEnd;
        for (; m_cursor < end; ++m_cursor) {
            if (m_cursor < cardCount) {
                m_pending[m_cursor] = normalizeCount(read(kEntries[m_cursor].hash));
            } else if (m_cursor < locationEnd) {
                const size_t i = m_cursor - cardCount;
                m_pendingLocations[i] = normalizeCount(read(kLocations[i].hash));
            } else if (m_cursor < treasureEnd) {
                const size_t i = m_cursor - locationEnd;
                m_pendingTreasures[i] = normalizeCount(read(kTreasures[i].hash));
            } else if (m_cursor < flamingoItemEnd) {
                const size_t i = m_cursor - treasureEnd;
                m_pendingFlamingos[i] = normalizeCount(read(kFlamingos[i].hash));
            } else if (m_cursor < flamingoResearchEnd) {
                const size_t i = m_cursor - flamingoItemEnd;
                m_pendingFlamingoResearch[i] = normalizeCount(read(kFlamingoResearch[i].hash));
            } else if (m_cursor < itemEnd) {
                const size_t i = m_cursor - flamingoResearchEnd;
                m_pendingExplorationItems[i] = normalizeCount(read(kExplorationItems[i].hash));
            } else if (m_cursor < bookEnd) {
                switch (m_cursor - itemEnd) {
                case 0:
                    m_pendingBooks.total = normalizeBookCount(
                        readBooks(kBookCategory, kBookTotalSubcategory), kBookTotal);
                    break;
                case 1:
                    m_pendingBooks.ambient = normalizeBookCount(
                        readBooks(kBookCategory, kAmbientBookSubcategory), kAmbientBookTotal);
                    break;
                case 2:
                    m_pendingBooks.swaps = normalizeBookCount(
                        readBooks(kBookCategory, kSwapBookSubcategory), kSwapBookTotal);
                    break;
                }
            } else if (m_cursor < flamingoEnd) {
                // Group count is independent from item identities. Reject implausible
                // values outside the known dataset; do not infer further completions.
                m_pendingFlamingoTotal = normalizeBookCount(
                    readBooks(kFlamingoCategory, kFlamingoSubcategory), kFlamingoMapCount);
            } else if (m_cursor < explorationEnd) {
                const size_t i = m_cursor - flamingoEnd;
                m_pendingExploration[i] = normalizeBookCount(
                    readBooks(kExplorationCategories[i], 0u), kExplorationSanityLimit);
            } else {
                m_pendingAhol = normalizeBookCount(readBooks(kAholCategory, kAholSubcategory), kExplorationSanityLimit);
            }
        }
        if (m_cursor < request.scanTargetCount()) {
            // A completed prior sweep stays visible during a normal refresh.
            // No partial positives on initial scan; loading/API loss clears everything.
            if (request.status == Status::Ready) return std::nullopt;
            next.status = Status::Scanning;
            next.scanned = m_cursor;
            if (request == next) return std::nullopt;
            return next;
        }
        next.counts = m_pending;
        next.locationCounts = m_pendingLocations;
        next.treasureCounts = m_pendingTreasures;
        next.books = m_pendingBooks;
        next.flamingoCounts = m_pendingFlamingos;
        next.flamingoResearchCounts = m_pendingFlamingoResearch;
        next.flamingoTotal = m_pendingFlamingoTotal;
        next.explorationCounts = m_pendingExploration;
        next.explorationItemCounts = m_pendingExplorationItems;
        next.aholTotal = m_pendingAhol;
        next.scanned = request.scanTargetCount();
        m_cursor = 0;
        if (batch) m_next = nowMs + kRefreshMs;
        const auto known = [](int n) { return n != kUnknown; };
        const bool hasValue = std::any_of(next.counts.begin(), next.counts.end(), known) ||
            std::any_of(next.locationCounts.begin(), next.locationCounts.end(), known) ||
            std::any_of(next.treasureCounts.begin(), next.treasureCounts.end(), known) ||
            (next.bookCountEnabled && next.books.consistent()) ||
            std::any_of(next.flamingoCounts.begin(), next.flamingoCounts.end(), known) ||
            (next.flamingoEnabled && known(next.flamingoTotal)) ||
            (next.explorationCountsEnabled &&
                std::any_of(next.explorationCounts.begin(), next.explorationCounts.end(), known)) ||
            std::any_of(next.explorationItemCounts.begin(), next.explorationItemCounts.end(), known) ||
            (next.aholEnabled && known(next.aholTotal));
        if (!hasValue) {
            next.scanned = 0;
            next.flamingoResearchCounts.fill(kUnknown);
            next.status = Status::Unavailable;
        } else next.status = Status::Ready;
        if (request == next) return std::nullopt;
        return next;
    }
private:
    uint64_t m_generation = 0;
    uint64_t m_next = 0;
    uint64_t m_batchUntil = 0;
    size_t m_cursor = 0;
    std::array<int, kEntries.size()> m_pending{};
    std::array<int, kLocations.size()> m_pendingLocations{};
    std::array<int, kTreasures.size()> m_pendingTreasures{};
    BookCounts m_pendingBooks;
    std::array<int, kFlamingos.size()> m_pendingFlamingos{};
    std::array<int, kFlamingoResearch.size()> m_pendingFlamingoResearch{};
    int m_pendingFlamingoTotal = kUnknown;
    std::array<int, kExplorationReadCount> m_pendingExploration{};
    std::array<int, kExplorationItems.size()> m_pendingExplorationItems{};
    int m_pendingAhol = kUnknown;

};

} // namespace lmap::pilot
