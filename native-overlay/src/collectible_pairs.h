#pragma once
#include "collectible_pilot.h"

namespace lmap::pilot {
// Candidate identities, not runtime-verified GS item mappings. Both original
// datasets must pass exact identity, uniqueness and distance checks at load.
struct Pair {
    int64_t gsId;
    int gsCategory;
    std::string_view gsKey;
    std::string_view gsTitle;
    int64_t mgId;
    size_t slot;
    uint32_t hash;
};
inline constexpr std::array<Pair, 474> kPairs{{
#include "collectible_pairs.inc"
}};
inline constexpr double kPairMaxDistance = 20.0;

inline bool validPairSlot(const Pair& p) noexcept {
    return p.slot < kEntries.size() && kEntries[p.slot].id == p.mgId &&
        kEntries[p.slot].hash == p.hash;
}
inline const Pair* findPair(int64_t id, int cat, std::string_view key, std::string_view title) noexcept {
    auto it = std::lower_bound(kPairs.begin(), kPairs.end(), id,
        [](const Pair& p, int64_t value) { return p.gsId < value; });
    if (it == kPairs.end() || it->gsId != id || it->gsCategory != cat ||
        it->gsKey != key || it->gsTitle != title || !validPairSlot(*it)) return nullptr;
    return &*it;
}
// A separate overlay-local opt-in: never requests or triggers extra native reads.
inline bool allowGamersky(const Snapshot& snapshot, bool requested) noexcept {
    return requested && snapshot.enabled() && snapshot.expanded;
}
inline Mask gamerskyPositiveMask(const Snapshot& snapshot, const Mask& validPairs, bool requested) noexcept {
    return allowGamersky(snapshot, requested) ? snapshot.positiveMask() & validPairs : Mask{};
}
// Locations have their own slot namespace. GS uses reviewed offline identities
// and the MG read, never additional native calls. All GS location states are trial.
inline constexpr std::array<Pair, 89> kLocationPairs{{
#include "location_pairs.inc"
}};
inline bool validLocationPairSlot(const Pair& p) noexcept {
    return p.slot < kLocations.size() && kLocations[p.slot].id == p.mgId &&
        kLocations[p.slot].hash == p.hash;
}
inline const Pair* findLocationPair(int64_t id, int cat, std::string_view key, std::string_view title) noexcept {
    auto it = std::lower_bound(kLocationPairs.begin(), kLocationPairs.end(), id,
        [](const Pair& p, int64_t value) { return p.gsId < value; });
    if (it == kLocationPairs.end() || it->gsId != id || it->gsCategory != cat ||
        it->gsKey != key || it->gsTitle != title || !validLocationPairSlot(*it)) return nullptr;
    return &*it;
}
inline bool allowGamerskyLocations(const Snapshot& snapshot, bool requested) noexcept {
    return requested && snapshot.enabled() && snapshot.locationMode == LocationMode::Trial;
}
inline LocationMask gamerskyLocationMask(const Snapshot& snapshot, const LocationMask& validPairs, bool requested) noexcept {
    return allowGamerskyLocations(snapshot, requested) ? snapshot.locationPositiveMask() & validPairs : LocationMask{};
}
// Kenton GS pairs are explicit reviewed matches, never nearest-only.
inline constexpr std::array<Pair, 41> kTreasurePairs{{
#include "treasure_pairs.inc"
}};
inline bool validTreasurePairSlot(const Pair& p) noexcept {
    return p.slot < kTreasures.size() && kTreasures[p.slot].id == p.mgId &&
        kTreasures[p.slot].hash == p.hash;
}
inline const Pair* findTreasurePair(int64_t id, int cat, std::string_view key, std::string_view title) noexcept {
    auto it = std::lower_bound(kTreasurePairs.begin(), kTreasurePairs.end(), id,
        [](const Pair& p, int64_t value) { return p.gsId < value; });
    if (it == kTreasurePairs.end() || it->gsId != id || it->gsCategory != cat ||
        it->gsKey != key || it->gsTitle != title || !validTreasurePairSlot(*it)) return nullptr;
    return &*it;
}
inline bool allowGamerskyTreasures(const Snapshot& snapshot, bool requested) noexcept {
    return requested && snapshot.enabled() && snapshot.treasureMode == TreasureMode::Trial;
}
inline TreasureMask gamerskyTreasureMask(const Snapshot& snapshot, const TreasureMask& validPairs, bool requested) noexcept {
    return allowGamerskyTreasures(snapshot, requested) ? snapshot.treasurePositiveMask() & validPairs : TreasureMask{};
}
// 7.2J: fixed, reviewed GS candidates. No dynamic nearest search.
inline constexpr auto kFlamingoPairs = std::to_array<Pair>({
#include "flamingo_pairs.inc"
});
static_assert(kFlamingoPairs.size() >= 2 && kFlamingoPairs.size() <= kFlamingos.size());
inline constexpr double kFlamingoPairMaxDistance = 8.0;
inline constexpr double flamingoPairMaxDistance(const Pair& p) noexcept {
    return ((p.mgId == 1099604 && p.gsId == 918097) ||
            (p.mgId == 1099542 && p.gsId == 918148) ||
            (p.mgId == 1099561 && p.gsId == 918628)) ? 12.0 : kFlamingoPairMaxDistance;
}
inline bool validFlamingoPairSlot(const Pair& p) noexcept {
    return p.slot < kFlamingos.size() && kFlamingos[p.slot].id == p.mgId &&
        kFlamingos[p.slot].hash == p.hash;
}
inline const Pair* findFlamingoPair(int64_t id, int cat, std::string_view key, std::string_view title) noexcept {
    for (const auto& p : kFlamingoPairs)
        if (id == p.gsId && cat == p.gsCategory && key == p.gsKey &&
            title == p.gsTitle && validFlamingoPairSlot(p)) return &p;
    return nullptr;
}
inline constexpr auto kExplorationPairs = std::to_array<Pair>({
#include "exploration_pairs.inc"
});
static_assert(kExplorationPairs.size() <= kExplorationItems.size());
inline constexpr double kExplorationPairMaxDistance = 12.0;
inline bool validExplorationPairSlot(const Pair& p) noexcept {
    return p.slot < kExplorationItems.size() && kExplorationItems[p.slot].id == p.mgId &&
        kExplorationItems[p.slot].hash == p.hash;
}
inline const Pair* findExplorationPair(int64_t id, int cat, std::string_view key, std::string_view title) noexcept {
    for (const auto& p : kExplorationPairs)
        if (id == p.gsId && cat == p.gsCategory && key == p.gsKey &&
            title == p.gsTitle && validExplorationPairSlot(p)) return &p;
    return nullptr;
}
} // namespace lmap::pilot
