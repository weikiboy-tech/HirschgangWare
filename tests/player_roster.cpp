#include "../src/player_roster.h"
#include <cassert>
#include <cstdio>
#include <functional>
#include <map>

class Memory final : public Process {
public:
    mutable std::map<uintptr_t,uint8_t> bytes;
    mutable std::map<uintptr_t,unsigned> reads;
    std::function<void(const Memory&,uintptr_t,unsigned)> hook;
    bool attach(const std::string&,std::string&) override {return true;}
    bool read(uintptr_t at,void* target,size_t length) const override {
        const auto number=++reads[at];if(hook)hook(*this,at,number);
        for(size_t i=0;i<length;++i) if(!bytes.count(at+i))return false;
        for(size_t i=0;i<length;++i)static_cast<uint8_t*>(target)[i]=bytes.at(at+i);
        return true;
    }
    bool readable(uintptr_t at) const override {return bytes.count(at)!=0;}
    std::vector<Region> regions(uint64_t) const override {return {};}
    bool alive() const override {return true;}
    template<class T> void put(uintptr_t at,T value) const {
        for(size_t i=0;i<sizeof value;++i)bytes[at+i]=reinterpret_cast<uint8_t*>(&value)[i];
    }
    void row(size_t slot,uint32_t id,const std::string& name,uintptr_t str=0) {
        const uintptr_t object=0x30000+slot*0x1000;
        if(!str)str=0x80000+slot*0x1000;
        put<uint64_t>(0x20000+slot*8,object);put<uint32_t>(object+0x30,id);put<uint64_t>(object+0xf8,str);
        for(size_t i=0;i<80;++i)bytes[str+16+i]=i<name.size() ? uint8_t(name[i]) : 0;
    }
    Memory() {put<uint64_t>(0x1000,0x10000);put<uint64_t>(0x10018,0x20000);put<int>(0x10020,3);row(0,7,"Alpha");row(1,8,"Bravo");row(2,9,"Charlie");}
};
const player_roster::Layout layout{0x18,0x30,0xf8,0x10,256};
auto roster(const Memory& memory) {return player_roster::read(memory,0x1000,layout,[](uint64_t p){return p>=0x10000 && p<0x7fffffffffff;});}

void testClientLocation() {
    constexpr uint32_t configured = 0x10000;
    constexpr uint32_t shifted = configured - 0x20;
    bool configuredReady = false;
    const auto probe = [&](uint32_t rva, uint32_t* member, bool* strong) {
        if (rva == shifted) {
            *member = 8;
            *strong = true;
            return true;
        }
        if (rva == configured && configuredReady) {
            *strong = true;
            return true;
        }
        return false;
    };
    auto client = player_roster::locateClient(configured, configured, probe);
    assert(client.rva == shifted && client.member == 8 && client.strong);
    client = player_roster::locateClient(configured, client.rva, probe);
    assert(client.rva == shifted && client.member == 8 && client.strong);
    configuredReady = true;
    client = player_roster::locateClient(configured, client.rva, probe);
    assert(client.rva == configured && client.member == 0 && client.strong);
    client = player_roster::locateClient(configured, client.rva,
        [](uint32_t, uint32_t*, bool*) { return false; });
    assert(!client.rva && !client.strong);
}

void testResolvedClient() {
    Memory memory;
    constexpr uintptr_t root = 0x1000;
    constexpr uintptr_t link = 0x90000;
    memory.put<uint64_t>(root, link);
    memory.put<uint64_t>(link, 0x10000);
    const auto resolve = [&](uint64_t& client) {
        uint64_t intermediate = 0;
        return memory.read(root, &intermediate, sizeof intermediate) && intermediate == link &&
            memory.read(intermediate, &client, sizeof client);
    };
    const auto read = [&] {
        return player_roster::readWithClient(memory, resolve, layout,
            [](uint64_t pointer) { return pointer >= 0x10000 && pointer < 0x7fffffffffff; });
    };
    for (uintptr_t at = 0x20008; at < 0x20010; ++at) memory.bytes.erase(at);
    auto result = read();
    assert(result.names.size() == 2 && result.names.at(7) == "Alpha" && result.names.at(9) == "Charlie");

    memory.reads.clear();
    memory.hook = [link](const Memory& bytes, uintptr_t at, unsigned count) {
        if (at == link && count == 2) bytes.put<uint64_t>(link, 0x99000);
    };
    result = read();
    assert(result.names.empty() && std::string(result.status) == "root changed/unreadable");
}

void testRosterRequiresCurrentIdentity() {
    using player_roster::ClientLocation;
    const std::array<ClientLocation, 4> candidates{{{0x1000, 0}, {0x1000, 8}, {0x2000, 0}, {0x2000, 0}}};
    const player_roster::EntityIds entities{{0x70000, 7}, {0x80000, 8}};
    unsigned reads = 0;
    bool conflict = false;
    const auto read = [&](ClientLocation source) {
        ++reads;
        player_roster::Result result;
        if (source.member == 8) result.names = {{7, "Alpha"}, {8, "Bravo"}};
        else if (source.rva == 0x2000) result.names = conflict
            ? player_identity::Names{{7, "Wrong"}, {8, "Bravo"}} : player_identity::Names{{77, "Unrelated"}};
        return result;
    };
    auto selected = player_roster::findMatched(candidates, {}, entities, read);
    assert(reads == 3 && selected.source.member == 8 && selected.matches == 2);
    reads = 0;
    selected = player_roster::findMatched(candidates, selected.source, entities, read);
    assert(reads == 1 && selected.matches == 2);
    conflict = true;
    selected = player_roster::findMatched(candidates, {}, entities, read);
    assert(!selected.matches && selected.roster.names.empty() && std::string(selected.roster.status) == "conflicting rosters");
    selected = player_roster::findMatched(candidates, {}, {{0x70000, 7}, {0x80000, 7}}, read);
    assert(!selected.matches);
    reads = 0;
    assert(!player_roster::findMatched(candidates, {}, {}, read).matches && !reads);
}

void testPointerRoster() {
    Memory memory;
    for (uintptr_t i = 0; i < 4; ++i) memory.bytes.erase(0x30030 + i);
    const auto read = [&] {
        return player_roster::readWithClient<uint64_t>(memory, [&](uint64_t& client) {
            return memory.read(0x1000, &client, sizeof client);
        }, layout, [](uint64_t pointer) { return pointer >= 0x10000 && pointer < 0x7fffffffffff; });
    };
    auto result = read();
    assert(result.names.size() == 3);
    const player_roster::IdentityPointers entities{{0x71000, 0x30000}, {0x72000, 0x31000}, {0x73000, 0x40000}};
    const auto matched = player_identity::resolve(result.names, entities);
    assert(matched.size() == 2 && matched.at(0x71000) == "Alpha" && matched.at(0x72000) == "Bravo");
    assert(player_identity::resolve(result.names, player_roster::IdentityPointers{{1, 0x30000}, {2, 0x30000}}).empty());
    memory.reads.clear();
    memory.hook = [](const Memory& mem, uintptr_t address, unsigned count) {
        if (address == 0x20000 && count == 2) mem.put<uint64_t>(address, 0xdeadbeef);
    };
    result = read();
    assert(!result.names.count(0x30000) && result.names.size() == 2);
}

void testFallbackAfterInvalidCount() {
    using player_roster::ClientLocation;
    constexpr ClientLocation primary{0x1100, 0}, fallback{0x1000, 0};
    const std::array candidates{primary, fallback};
    const player_roster::EntityIds entities{{0x70000, 7}, {0x80000, 8}};
    Memory memory;
    memory.put<uint64_t>(primary.rva, 0x11000);
    memory.put<uint64_t>(0x11018, 0x20000);
    memory.put<int>(0x11020, 257);
    const auto read = [&](ClientLocation source) {
        return player_roster::read(memory, source.rva, layout,
            [](uint64_t pointer) { return pointer >= 0x10000 && pointer < 0x7fffffffffff; });
    };
    assert(std::string(read(primary).status) == "roster count out of range");
    auto selection = player_roster::findMatched(candidates, primary, entities, read);
    assert(selection.source.rva == fallback.rva && selection.matches == 2);
    assert(player_identity::resolve(selection.roster.names, entities).at(0x70000) == "Alpha");

    memory.bytes.erase(0x10020);
    assert(std::string(read(fallback).status) == "roster count unreadable");
    selection = player_roster::findMatched(candidates, selection.source, entities, read);
    assert(!selection.matches && selection.roster.names.empty());

    memory.put<int>(0x11020, 3);
    selection = player_roster::findMatched(candidates, primary, entities, read);
    assert(selection.source.rva == primary.rva && selection.matches == 2);
}

void testNameAssociationEvidence() {
    Memory memory;
    constexpr uintptr_t a = 0xa0000, b = 0xb0000;
    memory.put<uint32_t>(a + 0x664, 7);
    memory.put<uint32_t>(b + 0x664, 8);
    memory.put<uint32_t>(a + 0x684, 99);
    memory.put<uint32_t>(b + 0x684, 100);
    const auto idsAt = [&](uintptr_t field) {
        uint32_t first = 0, second = 0;
        assert(memory.read(a + field, &first, sizeof first));
        assert(memory.read(b + field, &second, sizeof second));
        return player_roster::EntityIds{{a, first}, {b, second}};
    };
    const auto names = roster(memory).names;
    player_identity::ResolveCounts counts;
    assert(player_identity::resolve(names, idsAt(0x684), &counts).empty());
    assert(counts.references == 2 && counts.inRoster == 0);
    const auto matched = player_identity::resolve(names, idsAt(0x664), &counts);
    assert(matched.at(a) == "Alpha" && matched.at(b) == "Bravo" && counts.inRoster == 2);
    assert(player_identity::resolve(names, player_roster::EntityIds{{a, 7}, {b, 7}}, &counts).empty());
    assert(counts.sharedIdentity == 2);
}

void testLargeRoster() {
    Memory memory;
    constexpr int entries = 319;
    memory.put<int>(0x10020, entries);
    memory.row(entries - 1, 42, "Last player", 0x900000);
    auto productionLayout = layout;
    productionLayout.maximum = player_roster::kMaxEntries;
    const auto read = [&] {
        return player_roster::read(memory, 0x1000, productionLayout,
            [](uint64_t pointer) { return pointer >= 0x10000 && pointer < 0x7fffffffffff; });
    };
    auto result = read();
    assert(result.count == entries && result.names.at(42) == "Last player");
    const auto matched = player_identity::resolve(result.names, player_roster::EntityIds{{0x70000, 42}});
    assert(matched.at(0x70000) == "Last player");
    memory.put<int>(0x10020, player_roster::kMaxEntries + 1);
    result = read();
    assert(result.names.empty() && std::string(result.status) == "roster count out of range");
}

int main() {
    testClientLocation();
    testResolvedClient();
    testRosterRequiresCurrentIdentity();
    testPointerRoster();
    testFallbackAfterInvalidCount();
    testNameAssociationEvidence();
    testLargeRoster();
    Memory m;auto result=roster(m);assert(result.names.size()==3 && result.stable==3);
    // A gap in one array slot used to reject the entire contiguous array read.
    m=Memory();for(int i=0;i<8;++i)m.bytes.erase(0x20008+i);
    result=roster(m);assert(result.names.size()==2 && result.names.count(7) && result.names.count(9));
    m=Memory();m.row(1,7,"Alpha");result=roster(m);assert(result.names.size()==2 && result.names.at(7)=="Alpha");
    m=Memory();m.row(1,7,"Wrong person");result=roster(m);assert(!result.names.count(7) && result.conflicts==1);
    // Existing entity ambiguity checks still reject two entities claiming one ID.
    assert(player_identity::resolve({{7,"Alpha"}},{{0x30000,7},{0x40000,7}}).empty());
    m=Memory();m.row(0,7,"Edge",0x80fe8);
    for(uintptr_t at=0x81000;at<0x81050;++at)m.bytes.erase(at);
    result=roster(m);assert(result.names.at(7)=="Edge");
    m=Memory();m.row(0,7,std::string(80,'A'));result=roster(m);assert(!result.names.count(7));
    m=Memory();m.row(0,7,"M\xc3\xbcller");result=roster(m);assert(result.names.at(7)=="M\xc3\xbcller");
    m=Memory();m.row(0,7,std::string("Bad\xc3\x28"));result=roster(m);assert(!result.names.count(7));
    m=Memory();m.hook=[](const Memory& x,uintptr_t at,unsigned n){if(at==0x20000 && n==2)x.put<uint64_t>(at,0xdeadbeef);};
    result=roster(m);assert(!result.names.count(7) && result.names.size()==2);
    m=Memory();m.hook=[](const Memory& x,uintptr_t at,unsigned n){if(at==0x30030 && n==2)x.put<uint32_t>(at,99);};
    result=roster(m);assert(!result.names.count(7) && result.names.size()==2);
    m=Memory();m.hook=[](const Memory& x,uintptr_t at,unsigned n){if(at==0x300f8 && n==2)x.put<uint64_t>(at,0x99000);};
    result=roster(m);assert(!result.names.count(7));
    m=Memory();m.hook=[](const Memory& x,uintptr_t at,unsigned n){if(at==0x1000 && n==2)x.put<uint64_t>(at,0x99000);};
    result=roster(m);assert(result.names.empty());
    m=Memory();m.hook=[](const Memory& x,uintptr_t at,unsigned n){if(at==0x10020 && n==2)x.put<int>(at,2);};
    result=roster(m);assert(result.names.size()==2 && !result.names.count(9));
    m=Memory();m.hook=[](const Memory& x,uintptr_t at,unsigned n){if(at==0x10020 && n==2)x.put<int>(at,4);};
    result=roster(m);assert(result.names.size()==3); // Stable old slots, no invented new row.
    m=Memory();m.put<int>(0x10020,257);assert(roster(m).names.empty());
    m.put<int>(0x10020,0);assert(roster(m).names.empty());
    m=Memory();assert(roster(m).names.size()==3); // No stale failure latch after recovery.
    puts("PASS player roster: partial tables, verified membership, changing counts, page-edge strings, UTF-8, duplicates/conflicts, identity reuse and recovery");
}
