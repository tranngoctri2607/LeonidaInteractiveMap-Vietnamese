#include "../src/collectible_pilot.h"
#include <cstdio>
#include <limits>
#include <vector>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); return 1; } } while (0)
using namespace lmap::pilot;

int main() {
    static_assert(kBookGetter == 0x2FF01EA5AB9E37DEull && kBookCategory == 0xA224761Eu &&
                  kBookTotalSubcategory == 0 && kAmbientBookSubcategory == 0xF00DFD81u &&
                  kSwapBookSubcategory == 0x8C65C9C9u && kAmbientBookTotal == 27 &&
                  kSwapBookTotal == 7 && kBookTotal == 34 && kBookReadCount == 3);
    for (int maximum : {kAmbientBookTotal,kSwapBookTotal,kBookTotal}) {
        CHECK(normalizeBookCount({}, maximum) == kUnknown);
        CHECK(normalizeBookCount(-1, maximum) == kUnknown && normalizeBookCount(maximum+1,maximum) == kUnknown);
        CHECK(normalizeBookCount(std::numeric_limits<int32_t>::max(),maximum)==kUnknown);
        for (int n=0;n<=maximum;++n) CHECK(normalizeBookCount(n,maximum)==n);
    }
    CHECK(normalizeCount(6) == kUnknown && normalizeCount(27) == kUnknown);
    for (int a=0;a<=27;++a) for (int s=0;s<=7;++s) {
        const BookCounts good{a+s,a,s};
        CHECK(good.complete() && good.consistent() && !good.mismatch());
        const BookCounts bad{(a+s+1)%35,a,s};
        CHECK(bad.complete() && !bad.consistent() && bad.mismatch());
    }
    const BookCounts invalid{35,27,7};
    CHECK(!invalid.complete() && !invalid.consistent() && !invalid.mismatch());

    Channel ch; Poller poll;
    std::vector<uint32_t> itemCalls;
    std::vector<uint32_t> bookCalls;
    bool itemAvailable=true, missingItems=false, bookArgsOK=true;
    std::array<std::optional<int32_t>,3> rawBooks{7,6,1};
    constexpr std::array<uint32_t,3> expectedSubcategories{
        kBookTotalSubcategory,kAmbientBookSubcategory,kSwapBookSubcategory};
    auto run = [&](uint64_t t, bool ready=true, uint32_t build=kSupportedBuild) {
        return poll.step(ch.read(), t, build, ready, [&]{return itemAvailable;},
            [&](uint32_t hash)->std::optional<int32_t> {
                itemCalls.push_back(hash);
                if (missingItems) return {};
                return 1;
            }, [&](uint32_t category,uint32_t subcategory)->std::optional<int32_t> {
                const size_t i=bookCalls.size()%expectedSubcategories.size();
                bookArgsOK = bookArgsOK && category==kBookCategory && subcategory==expectedSubcategories[i];
                bookCalls.push_back(subcategory);
                return rawBooks[i];
            });
    };
    auto known = [](const Snapshot& p, int a, int s) {
        return p.booksVerified() && p.ambientBooksRead()==a && p.swapBooksRead()==s && p.booksRead()==a+s;
    };
    auto unknown = [](const Snapshot& p) {
        return !p.booksVerified() && p.booksRead()==kUnknown && p.ambientBooksRead()==kUnknown && p.swapBooksRead()==kUnknown;
    };
    auto before = ch.read();
    CHECK(ch.setBookCountEnabled(true)==before);
    CHECK(!run(0) && itemCalls.empty() && bookCalls.empty());
    ch.setEnabled(true);
    CHECK(!ch.read().bookCountEnabled && unknown(ch.read()));
    auto initial=run(1000); CHECK(initial && ch.publish(*initial));
    CHECK(initial->scanned==5 && itemCalls.size()==5 && bookCalls.empty() && initial->positiveMask().count()==3);
    const auto requested=ch.setBookCountEnabled(true);
    CHECK(requested.status==Status::Ready && requested.positiveMask()==initial->positiveMask());
    CHECK(unknown(requested) && requested.scanTargetCount()==8 && !ch.publish(*initial));
    CHECK(ch.setBookCountEnabled(true)==requested);
    auto wrongMode=requested; wrongMode.bookCountEnabled=false;
    CHECK(!ch.publish(wrongMode));
    CHECK(!run(1001) && bookCalls.empty());
    auto seven=run(1200); CHECK(seven && ch.publish(*seven) && known(*seven,6,1));
    CHECK(seven->positiveMask()==initial->positiveMask());
    CHECK(seven->scanned==8 && itemCalls.size()==10 && bookCalls.size()==3 && bookArgsOK);
    rawBooks={8,6,2};
    CHECK(!run(3199));
    auto eight=run(3200); CHECK(eight && ch.publish(*eight) && known(*eight,6,2));
    CHECK(eight->positiveMask()==seven->positiveMask());

    uint64_t t=3200;
    auto readNext=[&] { t+=kPollMs; auto r=run(t); if(r) ch.publish(*r); return ch.read(); };
    // Reject a mismatching sum rather than subtracting 1 or fabricating a split.
    rawBooks={7,6,2};
    auto mismatch=readNext();
    CHECK(mismatch.status==Status::Ready && mismatch.books.mismatch() && unknown(mismatch));
    CHECK(mismatch.positiveMask()==seven->positiveMask() && mismatch.books.total==7);
    // Missing or out-of-range in any group: other item masks remain intact.
    for (size_t i=0;i<3;++i) {
        rawBooks={7,6,1}; rawBooks[i]=std::nullopt;
        auto missing=readNext();
        CHECK(missing.status==Status::Ready && !missing.books.complete() && unknown(missing));
        CHECK(missing.positiveMask()==seven->positiveMask());
        rawBooks={7,6,1}; rawBooks[i]=std::array<int,3>{35,28,8}[i];
        auto bad=readNext();
        CHECK(bad==missing); // Same normalized snapshot, no spurious update.
    }
    rawBooks={0,0,0}; CHECK(known(readNext(),0,0));
    rawBooks={34,27,7}; const auto all=readNext(); CHECK(known(all,27,7));
    CHECK(ch.setBookCountEnabled(false).positiveMask()==all.positiveMask());
    CHECK(unknown(ch.read()) && !ch.publish(all));
    const size_t beforeOff=bookCalls.size();
    CHECK(!run(t+1));
    const size_t itemsBeforeOff=itemCalls.size();
    CHECK(!run(t+200) && bookCalls.size()==beforeOff && itemCalls.size()==itemsBeforeOff+5 && ch.read().scanned==5);

    // Max expansion: 614 item reads, then a same-tick triplet.
    ch.setBookCountEnabled(true); ch.setExpanded(true);
    ch.setLocationMode(LocationMode::Trial); ch.setTreasureMode(TreasureMode::Trial);
    CHECK(ch.read().bookCountEnabled && ch.read().scanTargetCount()==617 && ch.read().itemTargetCount()==614);
    itemCalls.clear(); bookCalls.clear(); rawBooks={7,6,1};
    const uint64_t start=t+400;
    constexpr size_t batches=78;
    for (size_t b=0;b<batches;++b) {
        const size_t prev=itemCalls.size()+bookCalls.size();
        auto next=run(start+b*kBatchMs);
        CHECK(next && ch.publish(*next));
        CHECK(itemCalls.size()+bookCalls.size()-prev==(b<76?8u:b==76?6u:3u));
        CHECK(!run(start+1+b*kBatchMs));
        if (b<77) {
            CHECK(next->status==Status::Scanning && unknown(*next) && bookCalls.empty());
            CHECK(next->positiveMask().none() && next->locationPositiveMask().none() && next->treasurePositiveMask().none());
            
        }
    }
    const auto full=ch.read();
    CHECK(full.status==Status::Ready && full.scanned==617 && itemCalls.size()==614 && bookCalls.size()==3);
    CHECK(known(full,6,1) && bookArgsOK && full.positiveMask().count()==477);
    CHECK(full.locationPositiveMask().count()==94 && full.treasurePositiveMask().count()==41);
    const uint64_t refresh=start+77*kBatchMs+kRefreshMs;
    CHECK(!run(refresh-1));
    rawBooks={34,27,7};
    for (size_t b=0;b<batches;++b) {
        const size_t prev=itemCalls.size()+bookCalls.size();
        auto next=run(refresh+b*kBatchMs);
        CHECK(itemCalls.size()+bookCalls.size()-prev==(b<76?8u:b==76?6u:3u));
        if (b<77) CHECK(!next && ch.read()==full);
        else CHECK(next && ch.publish(*next) && known(*next,27,7));
    }
    CHECK(ch.read().positiveMask()==full.positiveMask() && ch.read().locationPositiveMask()==full.locationPositiveMask());
    CHECK(ch.read().treasurePositiveMask()==full.treasurePositiveMask() && bookCalls.size()==6);
    auto fullOff=ch.setBookCountEnabled(false);
    CHECK(unknown(fullOff) && fullOff.positiveMask()==full.positiveMask());
    CHECK(fullOff.locationPositiveMask()==full.locationPositiveMask() && fullOff.treasurePositiveMask()==full.treasurePositiveMask());
    CHECK(fullOff.expanded && fullOff.locationMode==LocationMode::Trial && fullOff.treasureMode==TreasureMode::Trial);
    ch.setBookCountEnabled(true);
    CHECK(!ch.publish(full) && unknown(ch.read()));
    const uint64_t finish=refresh+77*kBatchMs;
    auto loading=run(finish+1,false); CHECK(loading && ch.publish(*loading));
    CHECK(loading->status==Status::Waiting && unknown(*loading) && loading->positiveMask().none());
    auto unsupported=run(finish+2,true,kSupportedBuild+1);
    CHECK(unsupported && ch.publish(*unsupported) && unsupported->status==Status::Unsupported);
    CHECK(itemCalls.size()==1228 && bookCalls.size()==6);
    ch.setExpanded(false); ch.setLocationMode(LocationMode::Off); ch.setTreasureMode(TreasureMode::Off);
    CHECK(ch.read().bookCountEnabled && ch.read().scanTargetCount()==8);
    itemAvailable=false;
    auto unavailable=run(finish+200); CHECK(unavailable && ch.publish(*unavailable));
    CHECK(unavailable->status==Status::Unavailable && unknown(*unavailable) && bookCalls.size()==6);
    itemAvailable=true; missingItems=true; rawBooks={7,6,1};
    auto booksOnly=run(finish+2200); CHECK(booksOnly && ch.publish(*booksOnly));
    CHECK(booksOnly->status==Status::Ready && known(*booksOnly,6,1) && booksOnly->positiveMask().none());
    CHECK(booksOnly->locationPositiveMask().none() && booksOnly->treasurePositiveMask().none());
    rawBooks={std::nullopt,std::nullopt,std::nullopt};
    auto none=run(finish+4200); CHECK(none && ch.publish(*none) && none->status==Status::Unavailable && unknown(*none));
    ch.setEnabled(false);
    CHECK(!ch.read().bookCountEnabled && unknown(ch.read()) && !ch.publish(*booksOnly));
    CHECK(!run(finish+4400));
    ch.setEnabled(true); CHECK(!ch.read().bookCountEnabled);

    // Generation change while a sweep is incomplete: no stale triplet.
    itemAvailable=true; missingItems=false; rawBooks={7,6,1};
    ch.setExpanded(true); ch.setBookCountEnabled(true);
    auto partial=run(finish+4600); CHECK(partial && ch.publish(*partial) && partial->status==Status::Scanning);
    ch.setBookCountEnabled(false); ch.setExpanded(false); ch.setBookCountEnabled(true);
    CHECK(!ch.publish(*partial) && unknown(ch.read()));
    CHECK(!run(finish+4601));
    rawBooks={8,7,1};
    auto restarted=run(finish+4800); CHECK(restarted && ch.publish(*restarted) && known(*restarted,7,1));
    CHECK(bookArgsOK);
    std::puts("[PASS] 3 exact book subcategories, all 224 valid partitions, mismatch/missing/range guards, real zero and 34/34");
    std::puts("[PASS] 617-call sweep (614 items + same-tick triplet), <=8/200ms, complete refresh and mode/generation/build/loading isolation");
    return 0;
}
