#include "../src/collectible_pilot.h"
#include <cstdio>
#include <limits>
#include <vector>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); return 1; } } while (0)
using namespace lmap::pilot;

int main() {
    static_assert(kAholCategory==0x9179D7B0u && kAholSubcategory==0);
    Channel ch;
    Poller poll;
    std::optional<int32_t> raw=0;
    size_t items=0, total=0, aholReads=0;
    bool available=true, itemPositive=true, wrongArgs=false;
    auto step=[&](uint64_t t, bool ready=true, uint32_t build=kSupportedBuild) {
        auto result=poll.step(ch.read(),t,build,ready,[&]{return available;},
            [&](uint32_t)->std::optional<int32_t>{ ++items; ++total; return itemPositive?std::optional<int32_t>{1}:std::nullopt; },
            [&](uint32_t cat,uint32_t sub)->std::optional<int32_t>{
                ++total;
                if(cat==kAholCategory) { ++aholReads; if(sub!=0) wrongArgs=true; return raw; }
                if(cat==kBookCategory) return sub==kAmbientBookSubcategory?6:sub==kSwapBookSubcategory?1:7;
                if(cat==kFlamingoCategory) return 2;
                if(cat==kExplorationCategories[0]) return 4;
                if(cat==kExplorationCategories[1]) return 0;
                if(cat==kExplorationCategories[2]) return 4;
                if(cat==kExplorationCategories[3]) return 3;
                wrongArgs=true; return {};
            });
        return !result || ch.publish(*result);
    };
    const auto off=ch.read();
    CHECK(ch.setAholEnabled(true)==off && step(0) && total==0);
    ch.setEnabled(true);
    CHECK(step(1000) && ch.read().positiveMask().count()==3 && aholReads==0);
    const auto initial=ch.read();
    const auto enabled=ch.setAholEnabled(true);
    CHECK(enabled.status==Status::Ready && enabled.scanTargetCount()==kCoreCount+1 &&
        enabled.positiveMask()==initial.positiveMask() && enabled.aholFound()==kUnknown);
    CHECK(ch.setAholEnabled(true)==enabled && !ch.publish(initial));
    auto wrong=enabled; wrong.aholEnabled=false; CHECK(!ch.publish(wrong));
    CHECK(step(1001) && aholReads==0);
    CHECK(step(1200) && aholReads==1 && ch.read().aholFound()==0 && !wrongArgs);
    CHECK(ch.read().positiveMask()==initial.positiveMask());
    uint64_t t=1200;
    for(auto invalid:{std::optional<int32_t>{},std::optional<int32_t>{-1},
        std::optional<int32_t>{kExplorationSanityLimit+1}, std::optional<int32_t>{std::numeric_limits<int32_t>::max()}}) {
        raw=invalid; t+=kPollMs; CHECK(step(t));
        CHECK(ch.read().aholFound()==kUnknown && ch.read().positiveMask()==initial.positiveMask());
    }
    raw=4; itemPositive=false; t+=kPollMs; CHECK(step(t));
    CHECK(ch.read().aholFound()==4 && ch.read().positiveMask().none() &&
        ch.read().locationPositiveMask().none() && ch.read().treasurePositiveMask().none() &&
        ch.read().flamingoPositiveMask().none());
    raw=std::nullopt; t+=kPollMs; CHECK(step(t) && ch.read().status==Status::Unavailable);
    const auto before=total;
    CHECK(step(t+1,false) && ch.read().status==Status::Waiting && total==before);
    CHECK(step(t+2,true,kSupportedBuild+1) && ch.read().status==Status::Unsupported && total==before);
    available=false; t+=kPollMs; CHECK(step(t) && ch.read().status==Status::Unavailable && total==before);
    available=true; itemPositive=true; raw=3;
    const auto all=ch.enableAllSupported();
    CHECK(all.allSupportedEnabled() && all.scanTargetCount()==681);
    total=items=aholReads=0; t+=kBatchMs;
    size_t batches=0;
    for(;batches<100;) {
        size_t start=total;
        CHECK(step(t) && total-start<=kBatchCount);
        size_t after=total;
        CHECK(step(t+1) && after==total);
        ++batches;
        if(ch.read().status==Status::Ready) break;
        CHECK(ch.read().aholFound()==kUnknown && ch.read().positiveMask().none());
        t+=kBatchMs;
    }
    CHECK(batches==86 && total==681 && items==672 && aholReads==1 && !wrongArgs);
    const auto full=ch.read();
    CHECK(full.aholFound()==3 && full.scanned==681 && full.books.consistent() &&
        full.flamingosFound()==2 && full.explorationFound(0)==4 && full.explorationFound(1)==0);
    const auto disabled=ch.setAholEnabled(false);
    CHECK(disabled.status==Status::Ready && disabled.scanTargetCount()==680 &&
        disabled.aholFound()==kUnknown && !ch.publish(full) &&
        disabled.positiveMask()==full.positiveMask() &&
        disabled.locationPositiveMask()==full.locationPositiveMask() &&
        disabled.treasurePositiveMask()==full.treasurePositiveMask() &&
        disabled.flamingoPositiveMask()==full.flamingoPositiveMask() &&
        disabled.books==full.books && disabled.flamingoTotal==full.flamingoTotal &&
        disabled.explorationCounts==full.explorationCounts && disabled.explorationPositiveMask()==full.explorationPositiveMask());
    CHECK(ch.setAholEnabled(true).positiveMask()==full.positiveMask());
    CHECK(ch.setBookCountEnabled(false).aholEnabled);
    CHECK(ch.setFlamingoEnabled(false).aholEnabled);
    CHECK(ch.setExplorationCountsEnabled(false).aholEnabled);
    CHECK(ch.setExpanded(false).aholEnabled);
    CHECK(ch.setLocationMode(LocationMode::Verified).aholEnabled);
    CHECK(ch.setTreasureMode(TreasureMode::Seeds).aholEnabled);
    CHECK(!ch.setEnabled(false).aholEnabled && !ch.publish(full));
    std::puts("[PASS] 7.2M Ahol exact category, zero vs unknown, invalid results, gates, 681 reads / 86 batches, independent toggle, stale rejection and no derived marker masks");
}
