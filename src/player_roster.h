#pragma once
#include "process.h"
#include "player_identity.h"
#include <algorithm>
#include <array>
#include <cstring>

namespace player_roster {
inline constexpr int kMaxEntries = 512;

struct Layout {
    uint32_t table, id, name, text;
    int maximum;
};
struct ClientLocation {
    uint32_t rva = 0, member = 0;
    bool strong = false;
};

template<class Probe>
ClientLocation locateClient(uint32_t configured, uint32_t previous, Probe probe) {
    const auto check = [&](uint32_t rva) {
        ClientLocation candidate{rva};
        if (!probe(rva, &candidate.member, &candidate.strong)) return ClientLocation{};
        return candidate;
    };
    const auto preferred = check(configured);
    if (preferred.strong) return preferred;
    if (previous && previous != configured) {
        const auto current = check(previous);
        if (current.strong || (!preferred.rva && current.rva)) return current;
    }
    if (preferred.rva) return preferred;

    for (int displacement = -0x4000; displacement <= 0x4000; displacement += 8) {
        const uint32_t rva = uint32_t(int64_t(configured) + displacement);
        if (rva == configured || rva == previous) continue;
        const auto candidate = check(rva);
        if (candidate.strong) return candidate;
    }
    return {};
}

template<class Key>
struct ReadResult {
    player_identity::NameMap<Key> names;
    const char* status = "root unavailable";
    int count = -1;
    unsigned slots = 0, fields = 0, texts = 0, stable = 0, conflicts = 0;
};
using Result = ReadResult<uint32_t>;

using EntityIds = std::unordered_map<uint64_t, uint32_t>;
using IdentityPointers = std::unordered_map<uint64_t, uint64_t>;
using IdentityNames = std::unordered_map<uint64_t, std::string>;

struct MatchedRoster {
    Result roster;
    ClientLocation source;
    size_t matches = 0;
};

// Map metadata and the scoreboard need not come from the same object.
template<size_t Count, class ReadRoster>
MatchedRoster findMatched(const std::array<ClientLocation, Count>& candidates, ClientLocation previous,
                         const EntityIds& entities, ReadRoster read) {
    if (entities.empty()) {
        MatchedRoster result;
        result.roster.status = "no current entity identities";
        return result;
    }
    const auto same = [](ClientLocation a, ClientLocation b) { return a.rva == b.rva && a.member == b.member; };
    const auto check = [&](ClientLocation source) {
        MatchedRoster candidate{read(source), source};
        candidate.matches = player_identity::resolve(candidate.roster.names, entities).size();
        return candidate;
    };
    MatchedRoster best;
    if (previous.rva) {
        best = check(previous);
        if (best.matches) return best;
    }
    for (size_t i = 0; i < candidates.size(); ++i) {
        const auto source = candidates[i];
        if (!source.rva || same(source, previous) ||
            std::any_of(candidates.begin(), candidates.begin() + i, [&](ClientLocation other) { return same(source, other); })) continue;
        auto candidate = check(source);
        if (!candidate.matches) {
            if (!best.matches && (!best.source.rva || candidate.roster.slots > best.roster.slots)) best = std::move(candidate);
            continue;
        }
        if (best.matches && candidate.roster.names != best.roster.names) {
            best = {};
            best.roster.status = "conflicting rosters";
            return best;
        }
        if (!best.matches) best = std::move(candidate);
    }
    if (!best.matches && !best.roster.names.empty()) best.roster.status = "no uniquely matched identities";
    return best;
}

// Called at roster cadence, not by drawing/HTTP. Only verified current rows are
// returned; an inaccessible array page cannot invalidate unrelated readable rows.
template<class Key = uint32_t, class ResolveClient, class ValidPointer>
ReadResult<Key> readWithClient(const Process& process, ResolveClient resolveClient, Layout layout, ValidPointer valid) {
    static_assert(sizeof(Key) == 4 || sizeof(Key) == 8);
    constexpr bool numericId = sizeof(Key) == 4;
    constexpr bool readId = numericId;
    const size_t fieldCount = readId ? 2 : 1;
    const size_t checkCount = fieldCount + 1;
    ReadResult<Key> result;
    uint64_t client=0,array=0;
    if (!resolveClient(client) || !valid(client)) return result;
    if (!process.read(uintptr_t(client+layout.table),array) || !valid(array)) {
        result.status="roster table unavailable";
        return result;
    }
    if (!process.read(uintptr_t(client+layout.table+8),result.count)) {
        result.status="roster count unreadable";return result;
    }
    if (result.count<0 || result.count>layout.maximum) {
        result.status="roster count out of range";return result;
    }
    struct Row {
        uint64_t object=0,string=0,objectAgain=0,stringAgain=0;
        uint32_t id=0,idAgain=0;
        std::array<uint8_t,80> text{};
        size_t used=0,requested=0;
        bool fields=false,idRead=false,done=false,failed=false;
        std::string name;
    };
    std::vector<Row> rows(size_t(result.count));
    std::vector<Process::ReadReq> requests;
    for (size_t i=0;i<rows.size();++i) requests.push_back({uintptr_t(array+i*8),&rows[i].object,8});
    process.readMany(requests);
    std::vector<size_t> live;
    for (size_t i=0;i<rows.size();++i) if (requests[i].ok && valid(rows[i].object)) {live.push_back(i);++result.slots;}
    requests.clear();
    for (size_t i:live) {
        if (readId) requests.push_back({uintptr_t(rows[i].object+layout.id),&rows[i].id,4});
        requests.push_back({uintptr_t(rows[i].object+layout.name),&rows[i].string,8});
    }
    process.readMany(requests);
    for (size_t n=0;n<live.size();++n) {
        auto& row=rows[live[n]];
        row.fields=requests[fieldCount*n+fieldCount-1].ok && valid(row.string);
        row.idRead = readId && requests[fieldCount*n].ok && row.id;
        if constexpr (numericId) row.fields = row.fields && row.idRead;
        if (row.fields) ++result.fields;
    }
    // Stop at a proven terminator. Do not require unrelated bytes after a short
    // string to be readable, and never accept an unterminated/truncated prefix.
    for (unsigned pass=0;pass<80;++pass) {
        requests.clear();std::vector<size_t> pending;
        for (size_t i:live) {
            auto& row=rows[i];
            if (!row.fields || row.done || row.failed) continue;
            const uintptr_t address=uintptr_t(row.string+layout.text+row.used);
            row.requested=std::min({size_t(16),row.text.size()-row.used,size_t(4096-(address&4095))});
            if (!row.requested) {row.failed=true;continue;}
            pending.push_back(i);requests.push_back({address,row.text.data()+row.used,row.requested});
        }
        if (requests.empty()) break;
        process.readMany(requests);
        for (size_t n=0;n<pending.size();++n) {
            auto& row=rows[pending[n]];
            if (!requests[n].ok) {row.failed=true;continue;}
            const auto begin=row.text.begin()+row.used;
            row.done=std::find(begin,begin+row.requested,uint8_t(0))!=begin+row.requested;
            row.used+=row.requested;
            if (row.done) {row.name=player_identity::text(row.text.data(),row.used);if (!row.name.empty()) ++result.texts;}
            else if (row.used==row.text.size()) row.failed=true;
        }
    }
    requests.clear();
    for (size_t i:live) {
        auto& row=rows[i];
        requests.push_back({uintptr_t(array+i*8),&row.objectAgain,8});
        if (readId) requests.push_back({uintptr_t(row.object+layout.id),&row.idAgain,4});
        requests.push_back({uintptr_t(row.object+layout.name),&row.stringAgain,8});
    }
    process.readMany(requests);
    uint64_t clientAgain=0,arrayAgain=0;
    int countAgain=-1;
    if (!resolveClient(clientAgain) || clientAgain!=client ||
        !process.read(uintptr_t(client+layout.table),arrayAgain) || arrayAgain!=array ||
        !process.read(uintptr_t(client+layout.table+8),countAgain) || countAgain<0 || countAgain>layout.maximum) {
        result.status="root changed/unreadable";return result;
    }
    std::unordered_set<Key> conflicts;
    std::unordered_set<uint64_t> objects;
    for (size_t n=0;n<live.size();++n) {
        const size_t i=live[n];const auto& row=rows[i];
        if (i>=size_t(countAgain) || !row.fields || row.failed || row.name.empty() ||
            !requests[checkCount*n].ok || !requests[checkCount*n+checkCount-1].ok ||
            row.objectAgain!=row.object || row.stringAgain!=row.string) continue;
        const bool stableId = row.idRead && requests[checkCount*n+1].ok && row.idAgain == row.id;
        if constexpr (numericId) { if (!stableId) continue; }
        if (!objects.insert(row.object).second) continue;
        ++result.stable;
        if constexpr (numericId) player_identity::insert(result.names,conflicts,Key(row.id),row.name);
        else player_identity::insert(result.names,conflicts,Key(row.object),row.name);
    }
    result.conflicts=unsigned(conflicts.size());
    result.status=result.names.empty() ? (result.count ? "no validated identities" : "empty roster") : "ready";
    return result;
}

template<class ValidPointer>
Result read(const Process& process, uintptr_t root, Layout layout, ValidPointer valid) {
    return readWithClient(process, [&](uint64_t& client) { return process.read(root, client); }, layout, valid);
}
}
