#include "../src/collectible_pairs.h"
#include <cstdio>
#include <vector>
#include <set>
#include <limits>
#include <stdexcept>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)
using namespace lmap::pilot;

int main() {
    static_assert(kFlamingos.size()==15 && kFlamingoPairs.size()==15 &&
                  kFlamingoCategory==0x66D7B9DDu && kFlamingoSubcategory==0 &&
                  kFlamingoMapCount==125);
    std::set<uint32_t> hashes;
    std::set<int64_t> mgIds, gsIds;
    for (auto& e : kEntries) hashes.insert(e.hash);
    for (auto& e : kLocations) hashes.insert(e.hash);
    for (auto& e : kTreasures) hashes.insert(e.hash);
    for (size_t i=0; i<kFlamingos.size(); ++i) {
        const auto& e=kFlamingos[i];
        CHECK((i<5 ? e.apply : !e.apply) && e.trialAllowed && e.hash != 0 && hashes.insert(e.hash).second && mgIds.insert(e.id).second);
        CHECK(findFlamingo(e.id,e.category,e.progressKey,e.title)==static_cast<int>(i));
        CHECK(findFlamingo(e.id+1,e.category,e.progressKey,e.title)==-1);
        CHECK(findFlamingo(e.id,e.category+1,e.progressKey,e.title)==-1);
        CHECK(findFlamingo(e.id,e.category,"wrong",e.title)==-1);
        CHECK(findFlamingo(e.id,e.category,e.progressKey,"wrong")==-1);
    }
    CHECK(kFlamingos[0].id==1099602 && kFlamingos[0].hash==0x3276D786u);
    CHECK(kFlamingos[1].id==1099607 && kFlamingos[1].hash==0xEE94206Du);
    CHECK(kFlamingos[2].id==1099604 && kFlamingos[2].hash==0x6F3DCA03u);
    CHECK(kFlamingos[3].id==1099542 && kFlamingos[3].hash==0x47CEE11Du);
    CHECK(kFlamingos[4].id==1099561 && kFlamingos[4].hash==0x72DA1C61u);
    const auto* seed124=findFlamingoPair(918149, 10303, "gs:918149", "违禁品火烈鸟");
    const auto* seed119=findFlamingoPair(918472, 10303, "gs:918472", "违禁品火烈鸟");
    CHECK(seed124 && seed124->slot==1 && seed119 && seed119->slot==0);
    FlamingoMask seen;
    for (const auto& p : kFlamingoPairs) {
        CHECK(validFlamingoPairSlot(p) && !seen.test(p.slot) && gsIds.insert(p.gsId).second);
        seen.set(p.slot);
        CHECK(flamingoPairMaxDistance(p)==(p.slot>=2 && p.slot<5?12.0:8.0));
        CHECK(findFlamingoPair(p.gsId,p.gsCategory,p.gsKey,p.gsTitle)==&p);
        CHECK(!findFlamingoPair(p.gsId,p.gsCategory+1,p.gsKey,p.gsTitle));
        CHECK(!findFlamingoPair(p.gsId,p.gsCategory,"wrong",p.gsTitle));
        CHECK(!findFlamingoPair(p.gsId,p.gsCategory,p.gsKey,"wrong"));
        auto bad=p; bad.hash^=1; CHECK(!validFlamingoPairSlot(bad));
        bad=p; bad.slot=kFlamingos.size(); CHECK(!validFlamingoPairSlot(bad));
    }

    Channel ch; Poller poll;
    bool available=true, missing=false, argsOK=true;
    std::array<std::optional<int32_t>,kFlamingos.size()> item{1,1};
    std::array<std::optional<int32_t>,kFlamingoResearch.size()> research{};
    research.fill(0);
    size_t researchReads=0;
    for (const auto& e : kExplorationItems) hashes.insert(e.hash);
    for (const auto& e : kFlamingoResearch) {
        CHECK(hashes.insert(e.hash).second && mgIds.insert(e.id).second);
        CHECK(findFlamingo(e.id,29182,e.progressKey,"unmapped")==-1);
    }
    std::optional<int32_t> group=2;
    size_t calls=0, flameReads=0, groupReads=0, bookReads=0;
    std::vector<uint32_t> queried;
    auto run=[&](uint64_t t,bool ready=true,uint32_t build=kSupportedBuild) {
        return poll.step(ch.read(),t,build,ready,[&]{ return available; },
            [&](uint32_t h)->std::optional<int32_t> {
                ++calls; queried.push_back(h);
                for (size_t i=0;i<kFlamingos.size();++i)
                    if(h==kFlamingos[i].hash) { ++flameReads; return item[i]; }
                for (size_t i=0;i<kFlamingoResearch.size();++i)
                    if(h==kFlamingoResearch[i].hash) { ++researchReads; return research[i]; }
                return missing?std::nullopt:std::optional<int32_t>{1};
            },[&](uint32_t cat,uint32_t sub)->std::optional<int32_t>{
                ++calls;
                if(cat==kFlamingoCategory) { ++groupReads; argsOK &= sub==0; return group; }
                ++bookReads;
                if(cat!=kBookCategory) { argsOK=false; return {}; }
                if(sub==0) return 7;
                if(sub==kAmbientBookSubcategory) return 6;
                if(sub==kSwapBookSubcategory) return 1;
                argsOK=false; return {};
            });
    };
    auto off=ch.read(); CHECK(ch.setFlamingoEnabled(true)==off);
    CHECK(!run(0) && calls==0);
    ch.setEnabled(true);
    auto first=run(1000); CHECK(first && ch.publish(*first) && calls==5);
    auto enabled=ch.setFlamingoEnabled(true);
    CHECK(enabled.status==Status::Ready && enabled.positiveMask()==first->positiveMask());
    CHECK(enabled.flamingoPositiveMask().none() && enabled.flamingosFound()==kUnknown);
    CHECK(!ch.publish(*first) && enabled.scanTargetCount()==6+kFlamingos.size()+kFlamingoResearch.size());
    auto wrong=enabled; wrong.flamingoEnabled=false; CHECK(!ch.publish(wrong));
    CHECK(!run(1001) && calls==5);
    uint64_t t=1000;
    // A full sweep may span multiple batches after catalog expansion.
    auto sweep=[&](uint64_t initialDelay) {
        const auto before=calls;
        const auto expected=ch.read().scanTargetCount();
        t+=initialDelay;
        for (size_t b=0; b<expected+2; ++b) {
            const auto prior=calls;
            auto r=run(t);
            if(calls-prior>kBatchCount) throw std::runtime_error("batch budget exceeded");
            if(r && !ch.publish(*r)) throw std::runtime_error("snapshot rejected");
            if(calls-before==expected && ch.read().status==Status::Ready) return ch.read();
            t+=kBatchMs;
        }
        throw std::runtime_error("sweep incomplete");
    };
    const auto two=sweep(kBatchMs);
    CHECK(calls==5+enabled.scanTargetCount() && flameReads==kFlamingos.size() && researchReads==kFlamingoResearch.size() && groupReads==1);
    CHECK(two.flamingosFound()==2 && two.flamingoPositiveMask().count()==2);
    CHECK(two.positiveMask()==first->positiveMask() && bookReads==0);
    auto refresh=[&] { return sweep(kRefreshMs); };
    CHECK(two.flamingoResearchKnown()==35 && two.flamingoResearchOnes()==0);
    research[0]=1; research[1]=2; research[2]=std::nullopt;
    auto probed=refresh();
    CHECK(probed.flamingoResearchKnown()==33 && probed.flamingoResearchOnes()==1);
    CHECK(probed.flamingoPositiveMask()==two.flamingoPositiveMask());
    CHECK(probed.flamingosFound()==two.flamingosFound());
    research.fill(0);
    // Aggregate count (even all map locations) must never create an item positive.
    group=125; item={0,std::nullopt};
    auto all=refresh(); CHECK(all.flamingosFound()==125 && all.flamingoPositiveMask().none());
    CHECK(all.flamingoCounts[0]==0 && all.flamingoCounts[1]==kUnknown);
    item={1,2}; group=std::nullopt;
    auto partial=refresh(); CHECK(partial.flamingosFound()==kUnknown && partial.flamingoPositiveMask().count()==1);
    CHECK(partial.flamingoPositive(0) && !partial.flamingoPositive(1));
    for (int invalid : {-1,126,std::numeric_limits<int32_t>::max()}) {
        group=invalid; auto p=refresh(); CHECK(p.flamingosFound()==kUnknown && p.flamingoPositiveMask().count()==1);
    }
    group=0; item={0,0}; auto zero=refresh();
    CHECK(zero.flamingosFound()==0 && zero.flamingoPositiveMask().none());
    CHECK(effectiveCollected(true,zero.flamingoPositive(0)));
    item={1,1}; group=2;
    auto recovered=refresh(); CHECK(recovered.flamingoPositiveMask().count()==2);
    auto trial=recovered;
    trial.flamingoCounts.fill(0);
    trial.flamingoCounts[5]=1;
    CHECK(trial.flamingoPositiveMask().count()==1 && trial.flamingoPositive(5));
    trial.flamingoCounts[5]=2; CHECK(trial.flamingoPositiveMask().none());
    trial.flamingoCounts[5]=kUnknown; CHECK(trial.flamingoPositiveMask().none());
    // 7.2V: captured sample identities, exact positive, coherent complete
    // mapped sweep; group-only or research-only positives cannot apply.
    CHECK(kFlamingos[11].id==1099562 && kFlamingos[11].hash==0x33081DAAu);
    CHECK(kFlamingos[12].id==1099563 && kFlamingos[12].hash==0xC8CD460Au);
    CHECK(kFlamingos[13].id==1099564 && kFlamingos[13].hash==0x3EDCB32Fu);
    CHECK(kFlamingos[14].id==1099565 && kFlamingos[14].hash==0xF3499012u);
    const auto* route82=findFlamingoPair(918787,10303,"gs:918787","违禁品火烈鸟");
    CHECK(route82 && route82->slot==14 && route82->hash==0xF3499012u);
    for (size_t i=11;i<15;++i) CHECK(!kFlamingos[i].apply && kFlamingos[i].trialAllowed);
    auto guarded=recovered;
    guarded.flamingoCounts.fill(1); guarded.flamingoResearchCounts.fill(0); guarded.flamingoTotal=15;
    CHECK(guarded.flamingoTrialConsistent() && guarded.flamingoPositiveMask().all());
    guarded.flamingoTotal=20; CHECK(guarded.flamingoPositiveMask().all());
    for(int bad : {0,14,kUnknown,126}) {
        guarded.flamingoTotal=bad;
        CHECK(!guarded.flamingoTrialConsistent() && guarded.flamingoPositiveMask().count()==11);
    }
    guarded.flamingoTotal=15;
    for(int bad : {2,kUnknown}) {
        guarded.flamingoCounts[12]=bad;
        CHECK(guarded.flamingoPositiveMask().count()==11);
    }
    guarded.flamingoCounts[12]=0; CHECK(guarded.flamingoPositiveMask().count()==14 && !guarded.flamingoPositive(12));
    guarded.flamingoCounts[12]=1;
    guarded.flamingoTotal=20;
    guarded.flamingoCounts[14]=0; CHECK(guarded.flamingoPositiveMask().count()==14 && !guarded.flamingoPositive(14));
    guarded.flamingoCounts[14]=kUnknown; CHECK(guarded.flamingoPositiveMask().count()==11);
    guarded.flamingoCounts[14]=1; CHECK(guarded.flamingoPositiveMask().all());
    guarded.flamingoCounts[4]=kUnknown; CHECK(guarded.flamingoPositiveMask().count()==10);
    guarded.flamingoCounts[4]=1; guarded.flamingoResearchCounts.fill(1);
    CHECK(guarded.flamingoPositiveMask().all()); // research cannot modify any mapped bit
    guarded.flamingoCounts.fill(0); guarded.flamingoTotal=125;
    CHECK(guarded.flamingoPositiveMask().none());
    auto disabled=ch.setFlamingoEnabled(false);
    CHECK(disabled.positiveMask()==recovered.positiveMask() && disabled.flamingoPositiveMask().none());
    CHECK(disabled.flamingosFound()==kUnknown && disabled.flamingoResearchKnown()==kUnknown && !ch.publish(recovered));
    for (int n : disabled.flamingoResearchCounts) CHECK(n==kUnknown);

    item.fill(1); group=15;
    // Every mix of other modes: same-tick triplet retained, all calls within budget,
    // each item read once, no GS reads, no partially published new positives.
    for (int expanded=0;expanded<2;++expanded) for (int loc=0;loc<3;++loc)
    for (int treasure=0;treasure<3;++treasure) for(int books=0;books<2;++books) {
        ch.setEnabled(false); ch.setEnabled(true);
        ch.setExpanded(expanded!=0);
        ch.setLocationMode(static_cast<LocationMode>(loc));
        ch.setTreasureMode(static_cast<TreasureMode>(treasure));
        ch.setBookCountEnabled(books!=0);
        ch.setFlamingoEnabled(true);
        const auto req=ch.read();
        const size_t expected=req.scanTargetCount();
        if(expanded && loc==2 && treasure==2 && books) CHECK(expected==618+kFlamingos.size()+kFlamingoResearch.size());
        calls=flameReads=researchReads=groupReads=bookReads=0; queried.clear();
        bool complete=false;
        for (size_t b=0;b<expected+2;++b) {
            t+=kBatchMs;
            const size_t prev=calls, prevBooks=bookReads;
            auto r=run(t);
            CHECK(calls-prev<=kBatchCount && (bookReads-prevBooks==0 || bookReads-prevBooks==3));
            CHECK(!run(t+1));
            if (!r) continue;
            CHECK(ch.publish(*r));
            if(r->status==Status::Ready) {
                CHECK(calls==expected && flameReads==kFlamingos.size() && researchReads==kFlamingoResearch.size() && groupReads==1 && bookReads==(books?3u:0u));
                CHECK(r->scanned==expected && r->flamingoPositiveMask().all() && r->flamingosFound()==15);
                CHECK(std::set<uint32_t>(queried.begin(),queried.end()).size()==req.itemTargetCount());
                CHECK(!books || (r->books.consistent() && r->booksRead()==7));
                complete=true; break;
            }
            CHECK(r->status==Status::Scanning && r->flamingoPositiveMask().none());
        }
        CHECK(complete && argsOK);
        auto before=ch.read();
        auto after=ch.setFlamingoEnabled(false);
        CHECK(after.flamingoPositiveMask().none() && after.flamingosFound()==kUnknown);
        CHECK(after.positiveMask()==before.positiveMask() && after.locationPositiveMask()==before.locationPositiveMask() &&
              after.treasurePositiveMask()==before.treasurePositiveMask() && after.books==before.books);
        CHECK(!ch.publish(before));
    }
    ch.setFlamingoEnabled(true); ch.setBookCountEnabled(false);
    CHECK(ch.read().flamingoEnabled);
    ch.setExpanded(false); ch.setLocationMode(LocationMode::Off); ch.setTreasureMode(TreasureMode::Off);
    CHECK(ch.read().flamingoEnabled && ch.read().scanTargetCount()==6+kFlamingos.size()+kFlamingoResearch.size());
    auto last=sweep(kBatchMs); CHECK(last.flamingoPositiveMask().all());
    const size_t prev=calls;
    auto loading=run(t+1,false); CHECK(loading && ch.publish(*loading) && loading->flamingoPositiveMask().none());
    auto unsupported=run(t+2,true,kSupportedBuild+1);
    CHECK(unsupported && ch.publish(*unsupported) && unsupported->status==Status::Unsupported && calls==prev);
    available=false; t+=kRefreshMs; auto unavailable=run(t);
    CHECK(unavailable && ch.publish(*unavailable) && unavailable->status==Status::Unavailable && calls==prev);
    available=true; missing=true; item={std::nullopt,std::nullopt}; group=std::nullopt; research.fill(1);
    t+=kRefreshMs;
    for (size_t b=0; b<ch.read().scanTargetCount()+2; ++b) {
        auto none=run(t);
        if(none) CHECK(ch.publish(*none));
        if(ch.read().status==Status::Unavailable) break;
        t+=kBatchMs;
    }
    CHECK(ch.read().status==Status::Unavailable);
    CHECK(ch.read().flamingosFound()==kUnknown && ch.read().flamingoPositiveMask().none() && ch.read().flamingoResearchKnown()==kUnknown);
    ch.setEnabled(false);
    CHECK(!ch.read().flamingoEnabled && !ch.publish(last));
    CHECK(!run(t+200));
    std::puts("[PASS] 35 research reads isolated from progression, exact binary normalization and unknown reset");
    std::puts("[PASS] Fifteen MG keys and fixed GS pairs; four guarded probe-backed trials, missing/range guards and manual union");
    std::printf("[PASS] 36 scan-mode combinations, max %zu reads, <=8/200ms, book triplet intact, toggle/generation/build/loading/API isolation\n", 618+kFlamingos.size()+kFlamingoResearch.size());
    return 0;
}
