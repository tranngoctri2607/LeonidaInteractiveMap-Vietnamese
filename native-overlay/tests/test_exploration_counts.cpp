#include "../src/collectible_pairs.h"
#include <cstdio>
#include <limits>
#include <vector>
#include <set>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); return 1; } } while (0)
using namespace lmap::pilot;

int main() {
    static_assert(kExplorationReadCount==4 && kExplorationCategories[0]==0x3C1FF692u &&
                  kExplorationCategories[1]==0x8B41AF94u && kExplorationCategories[2]==0x595A1E75u && kExplorationCategories[3]==0xA79C78FAu);
    static_assert(kExplorationItems.size()==8 && kExplorationPairs.size()==8);
    CHECK(kExplorationItems[0].id==1098957 && kExplorationItems[0].hash==0xE47A0599u);
    CHECK(kExplorationItems[1].id==1091853 && kExplorationItems[1].hash==0xE04D6C7Bu);
    std::set<uint32_t> hashes;
    for(const auto& e:kEntries) hashes.insert(e.hash);
    for(const auto& e:kLocations) hashes.insert(e.hash);
    for(const auto& e:kTreasures) hashes.insert(e.hash);
    for(const auto& e:kFlamingos) hashes.insert(e.hash);
    for(size_t i=0;i<kExplorationItems.size();++i) {
        const auto& e=kExplorationItems[i];
        CHECK((i<2 ? e.apply : !e.apply) && e.trialAllowed && hashes.insert(e.hash).second);
        CHECK(findExplorationItem(e.id,e.category,e.progressKey,e.title)==static_cast<int>(i));
        CHECK(findExplorationItem(e.id,e.category,e.progressKey,"wrong")==-1);
        CHECK(findExplorationItem(e.id,e.category+1,e.progressKey,e.title)==-1);
    }
    CHECK(!hashes.count(0x3561F2ECu));
    ExplorationMask seen;
    for(const auto& p:kExplorationPairs) {
        CHECK(validExplorationPairSlot(p) && !seen.test(p.slot));
        seen.set(p.slot);
        CHECK(findExplorationPair(p.gsId,p.gsCategory,p.gsKey,p.gsTitle)==&p);
        CHECK(!findExplorationPair(p.gsId,p.gsCategory,"wrong",p.gsTitle));
        auto wrong=p; wrong.hash^=1; CHECK(!validExplorationPairSlot(wrong));
    }
    CHECK(seen.all());
    Channel ch; Poller poll;
    std::array<std::optional<int32_t>,4> raw{6,0,4,3};
    std::array<std::optional<int32_t>,kExplorationItems.size()> exact{1,1,1,1,1,1,1,1};
    std::vector<uint32_t> items;
    std::vector<std::pair<uint32_t,uint32_t>> groups;
    bool available=true, missing=false;
    uint64_t t=0;
    auto run=[&](uint64_t now,bool ready=true,uint32_t build=kSupportedBuild) {
        auto result=poll.step(ch.read(),now,build,ready,[&]{return available;},
            [&](uint32_t h)->std::optional<int32_t>{
                items.push_back(h);
                for(size_t i=0;i<exact.size();++i) if(h==kExplorationItems[i].hash) return exact[i];
                return missing?std::nullopt:std::optional<int32_t>{1};
            }, [&](uint32_t cat,uint32_t sub)->std::optional<int32_t>{
                groups.emplace_back(cat,sub);
                for(size_t i=0;i<raw.size();++i) if(cat==kExplorationCategories[i] && sub==0) return raw[i];
                if(cat==kBookCategory) return sub==kAmbientBookSubcategory?6:sub==kSwapBookSubcategory?1:7;
                if(cat==kFlamingoCategory && sub==0) return 5;
                if(cat==kAholCategory && sub==0) return 0;
                return {};
            });
        return !result || ch.publish(*result);
    };
    auto size=[&]{ return items.size()+groups.size(); };
    auto off=ch.read();
    CHECK(ch.setExplorationCountsEnabled(true)==off && run(0) && size()==0);
    ch.setEnabled(true); t=1000;
    CHECK(run(t) && ch.read().status==Status::Ready && ch.read().positiveMask().count()==3);
    const auto initial=ch.read();
    const auto enabled=ch.setExplorationCountsEnabled(true);
    CHECK(enabled.status==Status::Ready && enabled.scanTargetCount()==17 &&
          enabled.positiveMask()==initial.positiveMask() && enabled.explorationPositiveMask().none());
    CHECK(ch.setExplorationCountsEnabled(true)==enabled && !ch.publish(initial));
    auto wrong=enabled; wrong.explorationCountsEnabled=false; CHECK(!ch.publish(wrong));
    CHECK(run(t+1) && size()==5);
    // First batch does not publish partial new positives even when a prior sweep is Ready.
    t+=kBatchMs; CHECK(run(t) && size()==13 && ch.read().explorationPositiveMask().none());
    t+=kBatchMs; CHECK(run(t) && size()==21 && ch.read().explorationPositiveMask().none());
    t+=kBatchMs; CHECK(run(t) && size()==22 && ch.read().explorationPositiveMask().all());
    CHECK(ch.read().explorationFound(0)==6 && ch.read().explorationFound(1)==0 && ch.read().explorationFound(2)==4);
    CHECK(ch.read().explorationFound(3)==3 && ch.read().explorationFound(4)==kUnknown);
    CHECK(groups.size()==4);
    for(size_t i=0;i<4;++i) CHECK(groups[i].first==kExplorationCategories[i] && groups[i].second==0);
    auto sweep=[&](uint64_t delay) {
        t+=delay;
        auto begin=size(), target=ch.read().scanTargetCount();
        size_t batches=0;
        for(;batches<100;++batches,t+=kBatchMs) {
            auto prior=size(), priorGroups=groups.size();
            if(!run(t) || size()-prior>kBatchCount) return size_t{0};
            size_t bookCalls=0;
            for(size_t i=priorGroups;i<groups.size();++i) if(groups[i].first==kBookCategory) ++bookCalls;
            if(bookCalls!=0 && bookCalls!=3) return size_t{0};
            auto after=size();
            if(!run(t+1) || size()!=after) return size_t{0};
            if(size()-begin==target) return batches+1;
            if(ch.read().status!=Status::Ready && ch.read().explorationPositiveMask().any()) return size_t{0};
        }
        return size_t{0};
    };
    for(auto invalid:{std::optional<int32_t>{},std::optional<int32_t>{-1},std::optional<int32_t>{kExplorationSanityLimit+1},std::optional<int32_t>{std::numeric_limits<int32_t>::max()}}) {
        raw={invalid,2,4,3}; exact={invalid,2};
        CHECK(sweep(kRefreshMs)==3 && ch.read().explorationFound(0)==kUnknown && ch.read().explorationFound(1)==2);
        CHECK(ch.read().explorationPositiveMask().none() && ch.read().positiveMask()==initial.positiveMask());
    }
    raw={6,0,4,3}; exact={0,std::nullopt}; missing=true;
    CHECK(sweep(kRefreshMs)==3 && ch.read().status==Status::Ready && ch.read().explorationPositiveMask().none());
    CHECK(ch.read().positiveMask().none() && ch.read().explorationFound(2)==4);
    raw.fill(std::nullopt); exact.fill(std::nullopt);
    CHECK(sweep(kRefreshMs)==3 && ch.read().status==Status::Unavailable);
    auto prior=size();
    CHECK(run(t+1,false) && ch.read().status==Status::Waiting && size()==prior);
    CHECK(run(t+2,true,kSupportedBuild+1) && ch.read().status==Status::Unsupported && size()==prior);
    available=false; t+=kRefreshMs; CHECK(run(t) && ch.read().status==Status::Unavailable && size()==prior);
    available=true; missing=false; exact.fill(1); raw={6,0,4,3};
    const auto all=ch.enableAllSupported();
    CHECK(all.scanTargetCount()==681 && all.itemTargetCount()==672 && all.allSupportedEnabled());
    items.clear(); groups.clear();
    CHECK(sweep(kBatchMs)==86 && items.size()==672 && groups.size()==9);
    CHECK(std::set<uint32_t>(items.begin(),items.end()).size()==672);
    CHECK(groups[0].first==kBookCategory && groups[1].first==kBookCategory && groups[2].first==kBookCategory);
    CHECK(groups[3].first==kFlamingoCategory && groups[8].first==kAholCategory);
    for(size_t i=0;i<4;++i) CHECK(groups[i+4].first==kExplorationCategories[i] && groups[i+4].second==0);
    auto full=ch.read();
    CHECK(full.scanned==681 && full.books.consistent() && full.explorationPositiveMask().all());
    CHECK(full.explorationFound(0)==6 && full.explorationFound(2)==4);
    auto trial=full;
    trial.explorationItemCounts.fill(0);
    trial.explorationItemCounts[2]=1;
    CHECK(trial.explorationPositiveMask().count()==1 && trial.explorationPositive(2));
    trial.explorationItemCounts[2]=2; CHECK(trial.explorationPositiveMask().none());
    trial.explorationItemCounts[2]=kUnknown; CHECK(trial.explorationPositiveMask().none());
    // Newly inferred Sniper 3 and Vault candidates fail closed on group mismatch.
    trial.explorationItemCounts.fill(0);
    trial.explorationItemCounts[4]=1;
    trial.explorationCounts[2]=1;
    CHECK(trial.explorationPositive(4));
    trial.explorationCounts[2]=0; CHECK(!trial.explorationPositive(4));
    trial.explorationCounts[2]=1; trial.explorationItemCounts[1]=kUnknown;
    CHECK(!trial.explorationPositive(4));
    trial.explorationItemCounts[5]=1; trial.explorationCounts[3]=3;
    CHECK(!trial.explorationPositive(5));
    trial.explorationCounts[3]=1; CHECK(trial.explorationPositive(5));
    trial.explorationItemCounts[6]=2; CHECK(!trial.explorationPositive(5));
    trial.explorationItemCounts[6]=0; trial.explorationCounts[3]=kUnknown;
    CHECK(!trial.explorationPositive(5));
    trial.explorationCounts[3]=1; trial.explorationItemCounts[5]=0;
    CHECK(!trial.explorationPositive(5));
    auto disabled=ch.setExplorationCountsEnabled(false);
    CHECK(disabled.status==Status::Ready && disabled.scanTargetCount()==669 && disabled.explorationPositiveMask().none());
    CHECK(disabled.explorationFound(0)==kUnknown && disabled.explorationFound(2)==kUnknown);
    CHECK(disabled.positiveMask()==full.positiveMask() && disabled.locationPositiveMask()==full.locationPositiveMask() &&
          disabled.treasurePositiveMask()==full.treasurePositiveMask() && disabled.flamingoPositiveMask()==full.flamingoPositiveMask());
    CHECK(disabled.books==full.books && disabled.aholFound()==0 && !ch.publish(full));
    CHECK(ch.setExplorationCountsEnabled(true).explorationPositiveMask().none());
    CHECK(sweep(kBatchMs)==86 && ch.read().explorationPositiveMask().all());
    CHECK(ch.setBookCountEnabled(false).explorationPositiveMask().all());
    CHECK(ch.setFlamingoEnabled(false).explorationPositiveMask().all());
    CHECK(ch.setAholEnabled(false).explorationPositiveMask().all());
    CHECK(ch.setExpanded(false).explorationCountsEnabled);
    CHECK(ch.setLocationMode(LocationMode::Verified).explorationCountsEnabled);
    CHECK(ch.setTreasureMode(TreasureMode::Seeds).explorationCountsEnabled);
    CHECK(!ch.setEnabled(false).explorationCountsEnabled && !ch.publish(full));
    CHECK(ch.enableAllSupported().explorationPositiveMask().none());
    std::puts("[PASS] 7.2R eight exploration IDs and pairs, four groups, coherent playlist guard, 681 reads / 86 batches, gates and toggle isolation");
}
