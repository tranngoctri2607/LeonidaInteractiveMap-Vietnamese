#include "../src/collectible_pairs.h"
#include <cstdio>
#include <set>
#include <vector>
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); return 1; } } while (0)
using namespace lmap::pilot;

int main() {
    CHECK(kLocations.size() == 94 && kLocationPairs.size() == 89);
    CHECK(kLocations.front().id == 1091637 && kLocations.front().hash == 0x43D79910u);
    CHECK(kLocations.front().apply);
    std::set<uint32_t> hashes;
    std::set<int64_t> ids;
    for (const auto& e : kEntries) {
        CHECK(hashes.insert(e.hash).second && ids.insert(e.id).second);
    }
    for (size_t i=0; i<kLocations.size(); ++i) {
        const auto& e = kLocations[i];
        CHECK(hashes.insert(e.hash).second && ids.insert(e.id).second);
        CHECK(e.apply == (i == 0) && e.trialAllowed);
        CHECK(findLocation(e.id,e.category,e.progressKey,e.title) == static_cast<int>(i));
        CHECK(findLocation(e.id,e.category+1,e.progressKey,e.title) == -1);
        CHECK(findLocation(e.id,e.category,"mg:unknown",e.title) == -1);
        CHECK(findLocation(e.id,e.category,e.progressKey,"wrong title") == -1);
        CHECK(findEntry(e.id,e.category,e.progressKey,e.title) == -1);
        if (i > 1) CHECK(kLocations[i-1].id < e.id);
    }
    LocationMask validGs;
    int64_t prior = 0;
    for (const auto& p : kLocationPairs) {
        CHECK(p.gsId > prior && validLocationPairSlot(p) && !validGs.test(p.slot));
        prior = p.gsId; validGs.set(p.slot);
        CHECK(findLocationPair(p.gsId,p.gsCategory,p.gsKey,p.gsTitle) == &p);
        CHECK(!findLocationPair(p.gsId,p.gsCategory+1,p.gsKey,p.gsTitle));
        CHECK(!findLocationPair(p.gsId,p.gsCategory,p.gsKey,"wrong title"));
        CHECK(!findLocationPair(p.gsId,p.gsCategory,"gs:wrong",p.gsTitle));
        auto wrong = p; wrong.hash ^= 1u;
        CHECK(!validLocationPairSlot(wrong));
    }
    CHECK(validGs.count() == 89 && validGs.test(0));
    CHECK(nextLocationMode(LocationMode::Off) == LocationMode::Verified);
    CHECK(nextLocationMode(LocationMode::Verified) == LocationMode::Trial);
    CHECK(nextLocationMode(LocationMode::Trial) == LocationMode::Off);

    Channel ch; Poller poll;
    std::vector<uint32_t> calls;
    bool seedFound = false, allUnknown = false, available = true;
    auto run = [&](uint64_t t, bool ready=true, uint32_t build=kSupportedBuild) {
        return poll.step(ch.read(),t,build,ready,[&]{return available;},
            [&](uint32_t h)->std::optional<int32_t>{
                calls.push_back(h);
                if (allUnknown) return {};
                return h == kLocations.front().hash ? (seedFound ? 1 : 0) : 1;
            });
    };
    CHECK(!ch.setLocationMode(LocationMode::Trial).enabled());
    ch.setEnabled(true);
    CHECK(ch.read().locationTargetCount()==0);
    ch.setLocationMode(LocationMode::Verified);
    CHECK(ch.read().scanTargetCount()==6);
    auto result=run(1000);
    CHECK(result && ch.publish(*result) && calls.size()==6);
    CHECK(result->status==Status::Ready && result->counts[0]==1 && result->locationCounts[0]==0);
    CHECK(result->positiveMask().count()==3 && result->locationPositiveMask().none());
    CHECK(result->locationCounts[1]==kUnknown);
    CHECK(!gamerskyLocationMask(*result,validGs,true).any());
    seedFound=true;
    result=run(3000);
    CHECK(result && ch.publish(*result) && result->locationPositive(0));
    CHECK(result->locationPositiveMask().count()==1 && calls.size()==12);
    const auto verified=*result;

    // Reconfiguration invalidates both snapshots but not the selected card mode.
    ch.setExpanded(true);
    CHECK(ch.read().locationMode==LocationMode::Verified && !ch.publish(verified));
    ch.setLocationMode(LocationMode::Trial);
    CHECK(ch.read().expanded && ch.read().scanTargetCount()==573);
    CHECK(!run(3001)); // shared floor, despite two successive generation changes
    calls.clear();
    for (size_t b=0; b<72; ++b) {
        const size_t n=calls.size();
        auto step=run(3200+b*kBatchMs);
        CHECK(step && ch.publish(*step) && calls.size()-n<=kBatchCount);
        if (b<71) {
            CHECK(step->status==Status::Scanning && step->positiveMask().none() && step->locationPositiveMask().none());
            CHECK(!run(3201+b*kBatchMs));
        }
    }
    CHECK(calls.size()==573 && std::set<uint32_t>(calls.begin(),calls.end()).size()==573);
    const auto full=ch.read();
    CHECK(full.status==Status::Ready && full.scanned==573);
    CHECK(full.positiveMask().count()==477 && full.locationPositiveMask().count()==94);
    CHECK(gamerskyLocationMask(full,validGs,false).none());
    CHECK(gamerskyLocationMask(full,validGs,true).count()==89);
    CHECK(full.locationCounts[0]==1);
    auto unknown=full; unknown.locationCounts[0]=kUnknown;
    CHECK(!unknown.locationPositive(0) && unknown.locationPositiveMask().count()==93);
    unknown.locationCounts[0]=2;
    CHECK(!unknown.locationPositive(0) && effectiveCollected(true,unknown.locationPositive(0)));
    CHECK(!run(17401)); // completed snapshot persists until refresh
    auto lost=run(17402,false);
    CHECK(lost && ch.publish(*lost) && lost->positiveMask().none() && lost->locationPositiveMask().none());
    auto badBuild=run(17403,true,kSupportedBuild+1);
    CHECK(badBuild && ch.publish(*badBuild) && badBuild->status==Status::Unsupported && calls.size()==573);
    ch.setLocationMode(LocationMode::Off);
    CHECK(!ch.publish(full) && ch.read().expanded && ch.read().locationTargetCount()==0);
    ch.setExpanded(false);
    CHECK(ch.read().scanTargetCount()==5);
    available=false;
    auto missing=run(17600);
    CHECK(missing && ch.publish(*missing) && missing->status==Status::Unavailable && calls.size()==573);
    available=true;
    ch.setLocationMode(LocationMode::Verified);
    allUnknown=true;
    auto absent=run(17800);
    CHECK(absent && ch.publish(*absent) && absent->status==Status::Unavailable &&
          absent->locationPositiveMask().none() && absent->positiveMask().none());
    ch.setEnabled(false);
    CHECK(!ch.publish(full) && ch.read().locationMode==LocationMode::Off);
    CHECK(!run(20000));
    ch.setEnabled(true);
    CHECK(ch.read().locationTargetCount()==0 && !ch.read().expanded);
    std::puts("[PASS] 94 unique MG sites, 89 GS pairs, verified seed, isolated source/mode/identity masks");
    std::puts("[PASS] 573 distinct reads, shared <=8/200ms floor, no partial positives, failure/disable and generation isolation");
}
