#include "../src/collectible_pairs.h"
#include <cstdio>
#include <vector>
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); return 1; } } while (0)
using namespace lmap::pilot;
int main() {
    Channel channel;
    Poller poller;
    std::vector<uint32_t> calls;
    unsigned availCalls = 0;
    bool available = true;
    std::array<std::optional<int32_t>, 5> values{1, 1, 1, 1, 1};
    auto canRead = [&] { ++availCalls; return available; };
    auto read = [&](uint32_t h) -> std::optional<int32_t> {
        calls.push_back(h);
        for (size_t i = 0; i < kCoreCount; ++i)
            if (kEntries[i].hash == h) return values[i];
        return {};
    };
    auto step = [&](uint64_t time, uint32_t build, bool ready) {
        return poller.step(channel.read(), time, build, ready, canRead, read);
    };

    CHECK(!channel.read().enabled());
    CHECK(!step(0, kSupportedBuild, true));
    CHECK(calls.empty() && availCalls == 0);
    auto request = channel.setEnabled(true);
    CHECK(request.status == Status::Waiting && request.positiveMask().to_ulong() == 0);
    auto unsupported = step(1, 0, true);
    CHECK(unsupported && unsupported->status == Status::Unsupported);
    CHECK(channel.publish(*unsupported));
    auto nonmatching = step(2, kSupportedBuild + 1, true);
    CHECK(nonmatching && nonmatching->reportedBuild == kSupportedBuild + 1 && channel.publish(*nonmatching));
    CHECK(calls.empty() && availCalls == 0);
    auto waiting = step(3, kSupportedBuild, false);
    CHECK(waiting && waiting->status == Status::Waiting && channel.publish(*waiting));
    CHECK(calls.empty() && availCalls == 0);

    auto first = step(4, kSupportedBuild, true);
    CHECK(first && first->status == Status::Ready && first->positiveMask().to_ulong() == 7);
    CHECK(channel.publish(*first) && calls.size() == 5 && availCalls == 1);
    CHECK(!first->positive(3) && !first->positive(4));
    CHECK(first->counts[3] == 1 && first->counts[4] == 1);
    for (size_t i = 0; i < kCoreCount; ++i) CHECK(calls[i] == kEntries[i].hash);
    CHECK(!step(2003, kSupportedBuild, true) && calls.size() == 5);

    // Null, zero, negative and nonsensical counts cannot become positive.
    values = {0, std::nullopt, -1, 2, 1};
    auto partial = step(2004, kSupportedBuild, true);
    CHECK(partial && partial->status == Status::Ready && partial->positiveMask().to_ulong() == 0);
    CHECK(partial->counts[0] == 0 && partial->counts[1] == kUnknown &&
          partial->counts[2] == kUnknown && partial->counts[3] == kUnknown);
    CHECK(channel.publish(*partial));
    CHECK(effectiveCollected(true, partial->positive(0)));
    CHECK(!effectiveCollected(false, partial->positive(0)));
    CHECK(effectiveCollected(false, true));
    CHECK(effectiveCollected(true, true));

    available = false;
    auto missing = step(4004, kSupportedBuild, true);
    CHECK(missing && missing->status == Status::Unavailable && missing->positiveMask().to_ulong() == 0);
    CHECK(channel.publish(*missing) && calls.size() == 10);
    CHECK(!step(4005, kSupportedBuild, true) && calls.size() == 10);
    available = true;
    values = {std::nullopt, std::nullopt, std::nullopt, std::nullopt, std::nullopt};
    CHECK(!step(6004, kSupportedBuild, true) && calls.size() == 15); // same unavailable state

    // Re-enable immediately; in-flight old generation must not republish.
    CHECK(!channel.setEnabled(false).enabled());
    CHECK(!channel.publish(*first));
    auto reenabled = channel.setEnabled(true);
    CHECK(reenabled.generation != first->generation && !channel.publish(*first));
    values = {1, 0, 0, 1, 0};
    CHECK(!step(6005, kSupportedBuild, true)); // generation change cannot bypass shared rate floor
    auto fresh = step(6204, kSupportedBuild, true);
    CHECK(fresh && fresh->positiveMask().to_ulong() == 1 && channel.publish(*fresh));
    auto loading = step(6205, kSupportedBuild, false);
    CHECK(loading && loading->status == Status::Waiting && loading->positiveMask().to_ulong() == 0 && channel.publish(*loading));
    CHECK(calls.size() == 20);
    CHECK(!step(6206, kSupportedBuild, false));
    CHECK(!step(6207, kSupportedBuild, true) && calls.size() == 20);
    auto resumed = step(8204, kSupportedBuild, true);
    CHECK(resumed && resumed->positiveMask().to_ulong() == 1 && channel.publish(*resumed));
    auto wrong = step(8205, kSupportedBuild+1, true);
    CHECK(wrong && wrong->status == Status::Unsupported && wrong->positiveMask().to_ulong() == 0);
    CHECK(channel.publish(*wrong) && calls.size() == 25);

    for (size_t i=0; i<kEntries.size(); ++i) {
        const auto& e=kEntries[i];
        CHECK(findEntry(e.id,e.category,e.progressKey,e.title) == static_cast<int>(i));
        CHECK(findEntry(e.id+1,e.category,e.progressKey,e.title) == -1);
        CHECK(findEntry(e.id,e.category+1,e.progressKey,e.title) == -1);
        CHECK(findEntry(e.id,e.category,"gs:918925",e.title) == -1);
        CHECK(findEntry(e.id,e.category,e.progressKey,"wrong variant") == -1);
        for (size_t j=i+1;j<kEntries.size();++j) CHECK(e.hash != kEntries[j].hash);
    }
    CHECK(kEntries.size() == 479);
    for (size_t i = kCoreCount + 1; i < kEntries.size(); ++i) CHECK(kEntries[i-1].id < kEntries[i].id);
    size_t george = kEntries.size(), aimie = kEntries.size();
    for (size_t i=0; i<kEntries.size(); ++i) {
        if (kEntries[i].id == 1098175) george = i;
        if (kEntries[i].id == 1091917) aimie = i;
    }
    CHECK(george < kEntries.size() && aimie < kEntries.size());
    CHECK(!kEntries[george].trialAllowed && !kEntries[aimie].trialAllowed);
    const auto green = findEntry(1098182,29173,"mg:1098182","Junior Taufua - Green");
    const auto silver = findEntry(1098183,29173,"mg:1098183","Junior Taufua - Silver");
    CHECK(green >= 0 && silver >= 0);
    CHECK(kEntries[green].hash==0x7324880Eu && !kEntries[green].apply && kEntries[green].trialAllowed);
    CHECK(kEntries[silver].hash==0x841CCEB8u && !kEntries[silver].apply && kEntries[silver].trialAllowed);
    const auto* gsGreen = findPair(918778,10377,"gs:918778","图西·陶富阿-绿");
    const auto* gsSilver = findPair(918434,10377,"gs:918434","图西·陶富阿-银");
    CHECK(gsGreen && gsSilver && gsGreen->slot==static_cast<size_t>(green) && gsSilver->slot==static_cast<size_t>(silver));
    CHECK(findEntry(1091905,29113,"mg:1091905","Jason - Standard") == -1);
    Channel expanded;
    Poller batch;
    CHECK(!expanded.setExpanded(true).enabled());
    expanded.setEnabled(true);
    const auto old = expanded.read();
    expanded.setExpanded(true);
    CHECK(!expanded.publish(old));
    size_t reads = 0;
    auto readAll = [&](uint32_t h) -> std::optional<int32_t> {
        (void)h; ++reads; return 1;
    };
    auto run = [&](uint64_t tick, bool ready=true, bool availableNow=true) {
        return batch.step(expanded.read(), tick, kSupportedBuild, ready,
            [&] { return availableNow; }, readAll);
    };
    auto scan = run(0);
    CHECK(scan && scan->status == Status::Scanning && scan->scanned == kBatchCount);
    CHECK(scan->positiveMask().none() && expanded.publish(*scan));
    CHECK(!run(1) && reads == kBatchCount);
    // Interrupt initial scan; never publish a partial positive.
    auto interrupted = run(2, false);
    CHECK(interrupted && interrupted->status == Status::Waiting && expanded.publish(*interrupted));
    reads = 0;
    for (size_t i=0; i<60; ++i) {
        const auto before = reads;
        auto next = run(200 + i * kBatchMs);
        CHECK(next && expanded.publish(*next));
        CHECK(reads-before <= kBatchCount);
        if (i<59) CHECK(next->status == Status::Scanning && next->positiveMask().none());
    }
    CHECK(reads == 479 && expanded.read().status == Status::Ready);
    CHECK(expanded.read().positiveMask().count() == 477);
    CHECK(!expanded.read().positive(george) && !expanded.read().positive(aimie));
    auto readySnapshot = expanded.read();
    CHECK(!run(12001) && reads == 479);
    CHECK(!run(27000) && reads == 487); // preserve complete previous sweep
    CHECK(expanded.read() == readySnapshot);
    auto lost = run(27001,false);
    CHECK(lost && lost->positiveMask().none() && expanded.publish(*lost));
    auto reset = expanded.setExpanded(false);
    CHECK(!reset.expanded && reset.status == Status::Waiting && !expanded.publish(readySnapshot));
    CHECK(!run(27002));
    auto safe = run(27200);
    CHECK(safe && safe->positiveMask().count() == 3 && expanded.publish(*safe));
    CHECK(!expanded.setEnabled(false).enabled());
    CHECK(!expanded.publish(*safe));
    // Same 479 native slots are reused for all 474 paired GS markers.
    Mask pairMask;
    int64_t lastGsId = 0;
    for (const auto& p : kPairs) {
        CHECK(p.gsId > lastGsId);
        lastGsId = p.gsId;
        CHECK(validPairSlot(p));
        CHECK(!pairMask.test(p.slot));
        pairMask.set(p.slot);
        CHECK(findPair(p.gsId,p.gsCategory,p.gsKey,p.gsTitle) == &p);
        CHECK(!findPair(p.gsId,p.gsCategory+1,p.gsKey,p.gsTitle));
        CHECK(!findPair(p.gsId,p.gsCategory,"gs:wrong",p.gsTitle));
        CHECK(!findPair(p.gsId,p.gsCategory,p.gsKey,"wrong variant"));
        auto wrongPair = p; wrongPair.hash ^= 1u;
        CHECK(!validPairSlot(wrongPair));
    }
    CHECK(pairMask.count() == 474);
    CHECK(pairMask.test(george) && pairMask.test(aimie));
    CHECK(gamerskyPositiveMask(readySnapshot,pairMask,false).none());
    CHECK(gamerskyPositiveMask(readySnapshot,pairMask,true).count() == 472);
    CHECK(!gamerskyPositiveMask(readySnapshot,pairMask,true).test(george));
    CHECK(!gamerskyPositiveMask(readySnapshot,pairMask,true).test(aimie));
    CHECK(gamerskyPositiveMask(*safe,pairMask,true).none());
    CHECK(gamerskyPositiveMask(*scan,pairMask,true).none());
    CHECK(gamerskyPositiveMask(*lost,pairMask,true).none());
    auto gsUnknown = readySnapshot;
    gsUnknown.counts[0] = kUnknown;
    CHECK(gamerskyPositiveMask(gsUnknown,pairMask,true).count() == 471);
    // A source switch/GS opt-in only derives a mask, never changes the shared counts.
    CHECK(readySnapshot.positiveMask().count() == 477);
    CHECK(reads == 492);
    // All-group opt-in is atomic, read-only and idempotent. No stale publish.
    Channel bulk;
    const auto off = bulk.read();
    const auto all = bulk.enableAllSupported();
    CHECK(all.allSupportedEnabled() && all.generation == off.generation + 1);
    CHECK(all.status == Status::Waiting && all.scanTargetCount() == 681);
    CHECK(all.positiveMask().none() && all.locationPositiveMask().none() &&
        all.treasurePositiveMask().none() && all.flamingoPositiveMask().none());
    CHECK(bulk.enableAllSupported() == all);
    CHECK(!bulk.publish(off));
    bulk.setExpanded(false);
    CHECK(!bulk.read().allSupportedEnabled() && !bulk.publish(all));
    const auto restored = bulk.enableAllSupported();
    CHECK(restored.allSupportedEnabled() && restored.generation == all.generation + 2);
    CHECK(!bulk.setEnabled(false).enabled() && !bulk.publish(restored));
    std::puts("[PASS] Atomic all-supported opt-in, generation and idempotence");
    std::puts("[PASS] Gamersky pairs: 474 unique canonical slots; 472 eligible, mode/build/result isolation, exact identities; 479 native reads per full sweep");
    std::puts("[PASS] Pilot: build/readiness gates, session generations, rate limit, exact mappings, positive-only union, raw diagnostic observations and failure handling");
}
