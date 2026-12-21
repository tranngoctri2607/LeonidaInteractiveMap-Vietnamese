#include "../src/collectible_pairs.h"
#include <cstdio>
#include <set>
#include <vector>
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); return 1; } } while (0)
using namespace lmap::pilot;

int main() {
    CHECK(kTreasures.size()==41 && kTreasurePairs.size()==41 && kTreasureSeedCount==2);
    CHECK(kTreasures[0].id==1098851 && kTreasures[0].hash==0x4254A188u);
    CHECK(kTreasures[1].id==1098853 && kTreasures[1].hash==0x6C8870A3u);
    std::set<uint32_t> hashes;
    std::set<int64_t> ids;
    for (const auto& e:kEntries) CHECK(hashes.insert(e.hash).second && ids.insert(e.id).second);
    for (const auto& e:kLocations) CHECK(hashes.insert(e.hash).second && ids.insert(e.id).second);
    for (size_t i=0;i<kTreasures.size();++i) {
        const auto& e=kTreasures[i];
        CHECK(hashes.insert(e.hash).second && ids.insert(e.id).second);
        CHECK(e.apply==(i<kTreasureSeedCount) && e.trialAllowed);
        CHECK(e.category==29149 && findTreasure(e.id,e.category,e.progressKey,e.title)==static_cast<int>(i));
        CHECK(findTreasure(e.id,e.category+1,e.progressKey,e.title)==-1);
        CHECK(findTreasure(e.id,e.category,"mg:wrong",e.title)==-1);
        CHECK(findTreasure(e.id,e.category,e.progressKey,"wrong title")==-1);
        CHECK(findEntry(e.id,e.category,e.progressKey,e.title)==-1);
        CHECK(findLocation(e.id,e.category,e.progressKey,e.title)==-1);
        if (i>kTreasureSeedCount) CHECK(kTreasures[i-1].id<e.id);
    }
    CHECK(hashes.size()==614 && !hashes.count(0x8A82E8D0u) && !hashes.count(0xB52274F2u));
    CHECK(findTreasure(1098867,29149,"mg:1098867","Gold Doubloons")==-1);
    TreasureMask validGs;
    int64_t prior=0;
    for (const auto& p:kTreasurePairs) {
        CHECK(p.gsId>prior && validTreasurePairSlot(p) && !validGs.test(p.slot));
        prior=p.gsId; validGs.set(p.slot);
        CHECK(p.gsCategory==10393 && findTreasurePair(p.gsId,p.gsCategory,p.gsKey,p.gsTitle)==&p);
        CHECK(!findTreasurePair(p.gsId,p.gsCategory+1,p.gsKey,p.gsTitle));
        CHECK(!findTreasurePair(p.gsId,p.gsCategory,p.gsKey,"wrong title"));
        auto wrong=p; wrong.hash^=1; CHECK(!validTreasurePairSlot(wrong));
    }
    CHECK(validGs.count()==41 && kTreasurePairs[14].gsId==920010 && kTreasurePairs[14].mgId==1098851);
    CHECK(nextTreasureMode(TreasureMode::Off)==TreasureMode::Seeds);
    CHECK(nextTreasureMode(TreasureMode::Seeds)==TreasureMode::Trial);
    CHECK(nextTreasureMode(TreasureMode::Trial)==TreasureMode::Off);

    Channel ch; Poller poll; std::vector<uint32_t> calls;
    bool available=true, unknown=false; int seedRaw=1;
    auto run=[&](uint64_t t,bool ready=true,uint32_t build=kSupportedBuild) {
        return poll.step(ch.read(),t,build,ready,[&]{return available;},[&](uint32_t h)->std::optional<int32_t> {
            calls.push_back(h);
            if (unknown) return {};
            return h==kTreasures[0].hash?seedRaw:1;
        });
    };
    CHECK(!ch.setTreasureMode(TreasureMode::Trial).enabled());
    ch.setEnabled(true); CHECK(ch.read().treasureTargetCount()==0);
    ch.setTreasureMode(TreasureMode::Seeds);
    CHECK(ch.read().scanTargetCount()==7);
    auto seed=run(1000); CHECK(seed && ch.publish(*seed));
    CHECK(calls.size()==7 && seed->status==Status::Ready && seed->treasurePositiveMask().count()==2);
    CHECK(seed->positiveMask().count()==3 && seed->locationPositiveMask().none());
    CHECK(seed->treasureCounts[2]==kUnknown && gamerskyTreasureMask(*seed,validGs,true).none());
    seedRaw=0; auto zero=run(3000); CHECK(zero && ch.publish(*zero));
    CHECK(zero->treasurePositiveMask().count()==1 && effectiveCollected(true,zero->treasurePositive(0)));
    seedRaw=1;
    ch.setLocationMode(LocationMode::Trial); CHECK(ch.read().treasureMode==TreasureMode::Seeds);
    ch.setExpanded(true); CHECK(ch.read().treasureMode==TreasureMode::Seeds && ch.read().locationMode==LocationMode::Trial);
    ch.setTreasureMode(TreasureMode::Trial);
    CHECK(ch.read().scanTargetCount()==614 && !ch.publish(*seed));
    auto wrongMode=ch.read(); wrongMode.treasureMode=TreasureMode::Seeds; CHECK(!ch.publish(wrongMode));
    CHECK(!run(3001)); // shared rate cap survives generations
    calls.clear();
    for (size_t b=0;b<77;++b) {
        const auto n=calls.size();
        auto step=run(3200+b*kBatchMs);
        CHECK(step && ch.publish(*step) && calls.size()-n<=kBatchCount);
        if (b<76) {
            CHECK(step->status==Status::Scanning && step->treasurePositiveMask().none());
            CHECK(step->positiveMask().none() && step->locationPositiveMask().none());
            CHECK(!run(3201+b*kBatchMs));
        }
    }
    CHECK(calls.size()==614 && std::set<uint32_t>(calls.begin(),calls.end()).size()==614);
    const auto full=ch.read();
    CHECK(full.status==Status::Ready && full.scanned==614);
    CHECK(full.positiveMask().count()==477 && full.locationPositiveMask().count()==94 && full.treasurePositiveMask().count()==41);
    CHECK(gamerskyTreasureMask(full,validGs,false).none() && gamerskyTreasureMask(full,validGs,true).count()==41);
    auto invalid=full; invalid.treasureCounts[0]=2; invalid.treasureCounts[1]=kUnknown;
    CHECK(invalid.treasurePositiveMask().count()==39 && !invalid.treasurePositive(0) && !invalid.treasurePositive(1));
    CHECK(effectiveCollected(true,invalid.treasurePositive(0)));
    CHECK(!run(33399)); // end 18400 + refresh 15000
    // A normal refresh retains the last complete snapshot until all 614 reads finish.
    seedRaw=0;
    for (size_t b=0;b<77;++b) {
        const auto n=calls.size();
        auto step=run(33400+b*kBatchMs);
        CHECK(calls.size()-n<=kBatchCount);
        if (b<76) CHECK(!step && ch.read()==full);
        else CHECK(step && ch.publish(*step) && step->treasurePositiveMask().count()==40);
    }
    CHECK(calls.size()==1228 && ch.read().treasurePositiveMask().count()==40);
    auto lost=run(48601,false); CHECK(lost && ch.publish(*lost));
    CHECK(lost->treasurePositiveMask().none() && lost->locationPositiveMask().none() && lost->positiveMask().none());
    auto bad=run(48602,true,kSupportedBuild+1); CHECK(bad && ch.publish(*bad) && bad->status==Status::Unsupported && calls.size()==1228);
    ch.setTreasureMode(TreasureMode::Off); CHECK(ch.read().scanTargetCount()==573 && !ch.publish(full));
    ch.setExpanded(false); CHECK(ch.read().scanTargetCount()==99);
    ch.setLocationMode(LocationMode::Off); CHECK(ch.read().scanTargetCount()==5);
    available=false; auto missing=run(48800); CHECK(missing && ch.publish(*missing) && missing->status==Status::Unavailable);
    available=true; unknown=true; ch.setTreasureMode(TreasureMode::Seeds);
    auto absent=run(49000); CHECK(absent && ch.publish(*absent) && absent->status==Status::Unavailable && absent->treasurePositiveMask().none());
    ch.setEnabled(false); CHECK(!ch.publish(full) && ch.read().treasureMode==TreasureMode::Off);
    CHECK(!run(49000));
    ch.setEnabled(true); CHECK(ch.read().treasureTargetCount()==0 && !ch.read().expanded);
    std::puts("[PASS] 41 unique Kenton unlock IDs, 2 seeds, 41 reviewed GS identities, no award hashes or 4 ambiguous markers");
    std::puts("[PASS] 614 reads, shared 8/200ms, independent modes, complete refresh, snapshot rejection, invalid/loading/API failure, manual union");
}
