#include "server/SharedMap.h"
#include "common/AtomicFile.h"
#include "server/LongPath.h"
#include <algorithm>
#include <charconv>
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace lamium::server {
namespace {
constexpr std::string_view magic = "LSM1", ending = ".lsm";
constexpr std::size_t maxAuthorId = 64, asksRemembered = 16;
constexpr std::size_t chunkHead = 1 + 8 + 8 + 2 + 2 + 2; // In a file, beside its bytes
// `0` is a dimension's surface, `0y-4` a cave layer, `-3.12.lsm` a region in it.
std::string layerName(common::MapRegionAt const& at) {
    auto name = std::to_string(at.dimension);
    return at.band == common::MapRegionAt::noBand ? name : name + "y" + std::to_string(at.band);
}
std::string fileName(common::MapRegionAt const& at) { return std::to_string(at.x) + "." + std::to_string(at.z) + std::string(ending); }
template <class T>
bool takeNumber(std::string_view& text, T& value) {
    auto const [end, problem] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (problem != std::errc{}) return false;
    text.remove_prefix(static_cast<std::size_t>(end - text.data()));
    return true;
}
std::optional<common::MapRegionAt> regionOf(std::string const& layer, std::string const& file) {
    common::MapRegionAt at;
    std::string_view a = layer, b = file;
    if (!takeNumber(a, at.dimension)) return {};
    if (!a.empty()) {
        if (a[0] != 'y') return {};
        a.remove_prefix(1);
        if (!takeNumber(a, at.band)) return {};
    }
    if (!takeNumber(b, at.x) || b.empty() || b[0] != '.') return {};
    b.remove_prefix(1);
    if (!takeNumber(b, at.z)) return {};
    // Only the names given here: no two files stand for one region.
    return sound(at) && layerName(at) == layer && fileName(at) == file ? std::optional(at) : std::nullopt;
}
std::uint64_t costOf(std::size_t bytes) { return std::max<std::uint64_t>(bytes, SharedMap::leastFile); }
std::size_t sizeOf(MapRegion const& region) {
    std::size_t size = MapRegion::headBytes + 4;
    for (auto const& author : region.authors) size += 4 + author.id.size() + author.name.size();
    for (auto const& chunk : region.chunks) if (chunk.change) size += chunkHead + chunk.bytes.size();
    return size;
}
}
bool MapRegion::anyHere() const { return std::ranges::any_of(chunks, &Chunk::here); }
std::string MapRegion::encode() const {
    common::WireWriter out;
    for (char const c : magic) out.number(c);
    out.number(latest);
    out.number(static_cast<std::uint16_t>(anyHere()));
    // Who has nothing here any more is not named any more.
    std::vector<std::uint16_t> numbers(authors.size(), 0);
    std::vector<Author const*> named;
    std::uint16_t count = 0;
    for (auto const& chunk : chunks) {
        if (!chunk.change) continue;
        ++count;
        if (!chunk.here() || numbers[chunk.author]) continue;
        named.push_back(&authors[chunk.author]);
        numbers[chunk.author] = static_cast<std::uint16_t>(named.size());
    }
    out.number(static_cast<std::uint16_t>(named.size()));
    for (auto const* author : named) {
        out.text(author->id, maxAuthorId);
        out.text(author->name, common::maxPlayerName);
    }
    out.number(count);
    for (std::size_t i = 0; i < chunks.size(); ++i) {
        auto const& chunk = chunks[i];
        if (!chunk.change) continue;
        out.number(static_cast<std::uint8_t>(i));
        out.number(chunk.change);
        out.number(chunk.recorded);
        out.number(chunk.revision);
        out.number(static_cast<std::uint16_t>(chunk.here() ? numbers[chunk.author] - 1 : 0));
        out.text(chunk.bytes, common::maxMapChunk);
    }
    return out.take();
}
std::optional<MapRegion::Head> MapRegion::head(std::string_view bytes) {
    if (bytes.size() < headBytes || !bytes.starts_with(magic)) return {};
    common::WireReader in(bytes.substr(magic.size(), headBytes - magic.size()));
    auto const latest = in.number<std::uint64_t>();
    return latest ? std::optional(Head{latest, in.number<std::uint16_t>() != 0}) : std::nullopt;
}
std::optional<MapRegion> MapRegion::decode(std::string_view bytes) {
    auto const start = head(bytes);
    if (!start) return {};
    common::WireReader in(bytes.substr(headBytes));
    MapRegion region;
    region.latest = start->latest;
    std::size_t const names = in.number<std::uint16_t>();
    if (names > region.chunks.size()) return {};
    for (std::size_t i = 0; i < names && in.ok(); ++i) {
        Author author{in.text(maxAuthorId), {}};
        author.name = in.text(common::maxPlayerName);
        if (!common::plainText(author.name)) return {};
        region.authors.push_back(std::move(author));
    }
    std::size_t const count = in.number<std::uint16_t>();
    if (count > region.chunks.size()) return {};
    for (std::size_t i = 0; i < count && in.ok(); ++i) {
        auto& chunk = region.chunks[in.number<std::uint8_t>()];
        if (chunk.change) return {}; // Twice
        chunk.change = in.number<std::uint64_t>();
        chunk.recorded = in.number<std::int64_t>();
        chunk.revision = in.number<std::uint16_t>();
        chunk.author = in.number<std::uint16_t>();
        chunk.bytes = in.text(common::maxMapChunk);
        if (!chunk.change || chunk.change > region.latest || (chunk.here() && chunk.author >= names)) return {};
    }
    return in.finished() ? std::optional(std::move(region)) : std::nullopt;
}

std::filesystem::path SharedMap::pathOf(At const& at) const { return folder / layerName(at) / fileName(at); }
void SharedMap::open(std::filesystem::path const& where) {
    std::scoped_lock whole(writing);
    auto const at = longPath(where);
    std::map<At, Known> found;
    std::map<std::uint64_t, At> changes;
    std::uint64_t sum = 0;
    int bad = 0;
    if (std::filesystem::exists(at))
        for (auto const& layer : std::filesystem::directory_iterator(at)) {
            if (!layer.is_directory()) continue;
            for (auto const& entry : std::filesystem::directory_iterator(layer.path())) {
                // Not one of these: left alone. u8: a name that is no text here must not throw.
                auto const text = [](std::filesystem::path const& name) {
                    auto const bytes = name.u8string();
                    return std::string(bytes.begin(), bytes.end());
                };
                auto const region = regionOf(text(layer.path().filename()), text(entry.path().filename()));
                if (!region || !entry.is_regular_file()) continue;
                std::string first(MapRegion::headBytes, '\0');
                std::ifstream in(entry.path(), std::ios::binary);
                if (!in) throw std::runtime_error("a region's file could not be opened");
                in.read(first.data(), static_cast<std::streamsize>(first.size()));
                auto const head = MapRegion::head(std::string_view(first).substr(0, static_cast<std::size_t>(in.gcount())));
                in.close();
                std::error_code ignored;
                if (head && !head->anyHere) { // All taken back: no client is here that has it.
                    std::filesystem::remove(entry.path(), ignored);
                    continue;
                }
                if (!head || !changes.emplace(head->latest, *region).second) {
                    ++bad;
                    auto aside = entry.path();
                    std::filesystem::rename(entry.path(), aside += ".damaged", ignored);
                    continue;
                }
                auto const cost = costOf(static_cast<std::size_t>(entry.file_size()));
                found[*region] = {head->latest, cost};
                sum += cost;
            }
        }
    std::scoped_lock guard(lock);
    folder = at;
    known = std::move(found);
    byChange = std::move(changes);
    loaded.clear();
    takingBack.clear();
    tookBack.clear();
    freedFor.clear();
    total = sum;
    lastChange = byChange.empty() ? 0 : byChange.rbegin()->first;
    noSaveBefore = noFreeBefore = {};
    damaged += bad;
    opened = true;
}
void SharedMap::close() {
    std::scoped_lock both(writing, lock);
    opened = false;
    known.clear();
    byChange.clear();
    loaded.clear();
    takingBack.clear();
    tookBack.clear();
    total = lastChange = 0;
}
bool SharedMap::ready() {
    std::scoped_lock guard(lock);
    return opened;
}
std::uint64_t SharedMap::latest() {
    std::scoped_lock guard(lock);
    return lastChange;
}
std::uint64_t SharedMap::bytes() {
    std::scoped_lock guard(lock);
    return total;
}
std::size_t SharedMap::regions() {
    std::scoped_lock guard(lock);
    return known.size();
}
int SharedMap::takeDamaged() {
    std::scoped_lock guard(lock);
    return std::exchange(damaged, 0);
}
SharedMap::Loaded& SharedMap::load(At const& at) {
    if (auto const here = loaded.find(at); here != loaded.end()) {
        here->second.used = ++uses;
        return here->second;
    }
    forgetSome();
    Loaded one;
    if (auto const file = known.find(at); file != known.end()) {
        std::ifstream in(pathOf(at), std::ios::binary);
        std::error_code failed;
        if (!in && std::filesystem::exists(pathOf(at), failed)) throw std::runtime_error("a region's file could not be opened");
        std::string const bytes{std::istreambuf_iterator<char>(in), {}};
        if (in.bad()) throw std::runtime_error("a region's file could not be read to its end");
        in.close();
        if (auto region = MapRegion::decode(bytes)) one.region = std::move(*region);
        else { // Put aside, so that what is shared from now on is kept.
            auto aside = pathOf(at);
            std::filesystem::rename(pathOf(at), aside += ".damaged", failed);
            ++damaged;
            byChange.erase(file->second.latest);
            total -= file->second.bytes;
            known.erase(file);
        }
    }
    one.used = ++uses;
    return loaded.emplace(at, std::move(one)).first->second;
}
void SharedMap::forgetSome() {
    while (loaded.size() >= mostInMemory) {
        auto oldest = loaded.end();
        for (auto it = loaded.begin(); it != loaded.end(); ++it)
            if (!it->second.unsaved() && (oldest == loaded.end() || it->second.used < oldest->second.used)) oldest = it;
        if (oldest == loaded.end()) return;
        loaded.erase(oldest);
    }
}
std::size_t SharedMap::unsaved() const {
    return static_cast<std::size_t>(std::ranges::count_if(loaded, [](auto const& one) { return one.second.unsaved(); }));
}
// The time, so that after a crash no number stands for something else again.
std::uint64_t SharedMap::nextChange(Time now) {
    return lastChange = std::max(lastChange + 1, static_cast<std::uint64_t>(std::max<std::int64_t>(now.unixMilliseconds, 1)));
}
void SharedMap::changed(At const& at, Loaded& one, Time now) {
    if (!one.unsaved()) one.changedAt = now.steady;
    ++one.version;
    auto& entry = known[at];
    if (entry.latest) byChange.erase(entry.latest);
    byChange[one.region.latest] = at;
    total -= entry.bytes;
    entry = {one.region.latest, costOf(sizeOf(one.region))};
    total += entry.bytes;
}
common::MapReply SharedMap::answer(MapRegion::Author const& player, common::MapRequest const& request, bool mayPut, Time now) {
    std::scoped_lock guard(lock);
    common::MapReply reply;
    reply.id = request.id;
    reply.ask = request.ask;
    reply.region = request.region;
    if (!opened) {
        reply.status = common::MapStatus::Refused;
        return reply;
    }
    switch (request.ask) {
    case common::MapAsk::Put: reply.status = mayPut ? put(player, request, now) : common::MapStatus::Refused; break;
    case common::MapAsk::List: list(request.after, reply); break;
    case common::MapAsk::Get: get(request, reply, now); break;
    case common::MapAsk::TakeBack: reply.status = takeBack(player.id, request.after); break; // Also of who may no longer share
    default: reply.status = common::MapStatus::Refused;
    }
    return reply;
}
common::MapReply SharedMap::news(std::uint64_t after) {
    std::scoped_lock guard(lock);
    common::MapReply reply;
    if (opened) list(after, reply);
    return reply;
}
void SharedMap::list(std::uint64_t after, common::MapReply& reply) const {
    for (auto it = byChange.upper_bound(after); it != byChange.end(); ++it) {
        if (reply.regions.size() == common::mapRegionsPerMessage) {
            reply.more = true;
            return;
        }
        reply.regions.push_back({it->second, it->first});
    }
}
common::MapStatus SharedMap::put(MapRegion::Author const& player, common::MapRequest const& request, Time now) {
    if (request.chunks.empty()) return common::MapStatus::Done;
    auto& one = load(request.region);
    if (!one.unsaved() && unsaved() >= mostUnsaved) return common::MapStatus::Busy;
    auto& region = one.region;
    auto const seconds = now.unixMilliseconds / 1000;
    struct Taken { common::MapChunk const* chunk; std::int64_t recorded; };
    std::vector<Taken> taken;
    std::int64_t more = 0;
    for (auto const& chunk : request.chunks) {
        auto const& old = region.chunks[chunk.index];
        auto const recorded = chunk.age == common::unknownAge ? 0 : std::max<std::int64_t>(seconds - chunk.age, 1);
        if (old.here()) {
            // Colors made by a newer way to record win over a later time.
            if (chunk.revision < old.revision || (chunk.revision == old.revision && recorded <= old.recorded)) continue;
            // Sent once more: its age is in whole seconds, so it may seem a little newer.
            if (chunk.revision == old.revision && chunk.bytes == old.bytes && old.recorded && recorded - old.recorded <= 5) continue;
        }
        more += static_cast<std::int64_t>(chunk.bytes.size() + (old.change ? 0 : chunkHead)) - static_cast<std::int64_t>(old.bytes.size());
        taken.push_back({&chunk, recorded});
    }
    if (taken.empty()) return common::MapStatus::Done;
    auto const entry = known.find(request.region);
    auto const before = entry == known.end() ? 0 : entry->second.bytes;
    auto const after = costOf(static_cast<std::size_t>(static_cast<std::int64_t>(sizeOf(region)) + more));
    if (after > before && total - before + after > most) return common::MapStatus::Full;
    auto author = std::ranges::find(region.authors, player.id, &MapRegion::Author::id);
    if (author == region.authors.end()) author = region.authors.insert(author, player);
    else author->name = player.name;
    for (auto const& [chunk, recorded] : taken)
        region.chunks[chunk->index] = {region.latest = nextChange(now), recorded, chunk->revision,
                                       static_cast<std::uint16_t>(author - region.authors.begin()), chunk->bytes};
    changed(request.region, one, now);
    return common::MapStatus::Done;
}
void SharedMap::get(common::MapRequest const& request, common::MapReply& reply, Time now) {
    auto const entry = known.find(request.region);
    if (entry == known.end()) return;
    reply.latest = entry->second.latest;
    if (reply.latest <= request.after) return;
    auto const& region = load(request.region).region;
    reply.latest = region.latest;
    std::vector<std::size_t> newer;
    for (std::size_t i = 0; i < region.chunks.size(); ++i) {
        auto const& chunk = region.chunks[i];
        // One who has nothing yet needs no word of what was taken back.
        if (chunk.change > request.after && (chunk.here() || request.after)) newer.push_back(i);
    }
    std::ranges::sort(newer, {}, [&](std::size_t i) { return region.chunks[i].change; });
    std::vector<std::uint16_t> named; // The authors in `names`
    std::size_t size = 0;
    for (auto const i : newer) {
        auto const& chunk = region.chunks[i];
        std::size_t by = 0;
        std::size_t add = common::mapChunkHead + chunk.bytes.size();
        if (chunk.here()) {
            by = static_cast<std::size_t>(std::ranges::find(named, chunk.author) - named.begin());
            if (by == named.size()) add += 2 + region.authors[chunk.author].name.size();
        }
        if (size + add > common::mapBody || by == 255) {
            reply.more = true;
            return;
        }
        size += add;
        if (chunk.here() && by == named.size()) {
            named.push_back(chunk.author);
            reply.names.push_back(region.authors[chunk.author].name);
        }
        auto const age = std::clamp<std::int64_t>(now.unixMilliseconds / 1000 - chunk.recorded, 0, common::unknownAge - 1);
        reply.chunks.push_back({static_cast<std::uint8_t>(i), chunk.change, chunk.recorded ? static_cast<std::uint32_t>(age) : common::unknownAge,
                                chunk.revision, static_cast<std::uint8_t>(by), chunk.bytes});
    }
}
common::MapStatus SharedMap::takeBack(std::string const& player, std::uint64_t ask) {
    auto const remember = [](std::vector<std::uint64_t>& asks, std::uint64_t one) {
        if (asks.size() >= asksRemembered) asks.erase(asks.begin());
        asks.push_back(one);
    };
    auto const has = [ask](std::vector<std::uint64_t> const& asks) { return std::ranges::find(asks, ask) != asks.end(); };
    if (auto const done = tookBack.find(player); done != tookBack.end() && has(done->second)) return common::MapStatus::Done;
    auto job = takingBack.find(player);
    if (job != takingBack.end() && has(job->second.asks)) return common::MapStatus::Working;
    if (known.empty()) {
        remember(tookBack[player], ask);
        return common::MapStatus::Done;
    }
    // Asked anew meanwhile, from another device say: also what was shared until now.
    if (job == takingBack.end()) job = takingBack.emplace(player, TakingBack{}).first;
    job->second.upTo = lastChange;
    job->second.left.clear();
    for (auto const& [at, entry] : known) job->second.left.push_back(at);
    remember(job->second.asks, ask);
    return common::MapStatus::Working;
}
// Done only once the files say so: after a crash the land would be back, and nobody would ask again.
void SharedMap::finishTakingBack() {
    std::erase_if(takingBack, [&](auto& one) {
        auto& [player, job] = one;
        if (!job.left.empty() || !job.unwritten.empty()) return false;
        auto& done = tookBack[player];
        done.insert(done.end(), job.asks.begin(), job.asks.end());
        if (done.size() > asksRemembered) done.erase(done.begin(), done.end() - asksRemembered);
        return true;
    });
}
bool SharedMap::freeOne(Time now) {
    if (unsaved() >= manyUnsaved) return false;
    // In turns: a file that cannot be read holds up nobody else's.
    auto const due = [](auto const& one) { return !one.second.left.empty(); };
    auto job = std::find_if(takingBack.upper_bound(freedFor), takingBack.end(), due);
    if (job == takingBack.end()) job = std::find_if(takingBack.begin(), takingBack.end(), due);
    if (job == takingBack.end()) return false;
    freedFor = job->first;
    auto const at = job->second.left.back();
    if (known.contains(at)) {
        // One that cannot be read is tried again after the others.
        std::ranges::rotate(job->second.left, job->second.left.end() - 1);
        auto& one = load(at);
        std::ranges::rotate(job->second.left, job->second.left.begin() + 1);
        auto& region = one.region;
        bool any = false;
        for (auto& chunk : region.chunks) {
            if (!chunk.here() || chunk.change > job->second.upTo || region.authors[chunk.author].id != job->first) continue;
            chunk = {};
            chunk.change = region.latest = nextChange(now);
            any = true;
        }
        if (any) changed(at, one, now);
        // Also without any: the file may still have one that somebody else's has replaced here.
        if (one.unsaved()) job->second.unwritten[at] = one.version;
    }
    job->second.left.pop_back();
    finishTakingBack();
    return true;
}
bool SharedMap::saveOne(Time now, bool any) {
    At at;
    std::string bytes;
    std::filesystem::path path;
    unsigned version = 0;
    {
        std::scoped_lock guard(lock);
        if (!opened) return false;
        // At once when many wait, when a player's taking back waits for it, or with `any`.
        bool const all = any || unsaved() >= manyUnsaved;
        auto due = loaded.end();
        for (auto it = loaded.begin(); it != loaded.end(); ++it) {
            auto const& one = it->second;
            if (!one.unsaved() || (due != loaded.end() && one.changedAt >= due->second.changedAt)) continue;
            if (all || now.steady - one.changedAt >= restBeforeSave
                || std::ranges::any_of(takingBack, [&](auto const& job) { return job.second.unwritten.contains(it->first); })) due = it;
        }
        if (due == loaded.end()) return false;
        at = due->first;
        path = pathOf(at);
        version = due->second.version;
        bytes = due->second.region.encode();
    }
    // Not forgotten meanwhile: it is unsaved. One that fails waits behind the others.
    auto const wrote = [&](bool done) {
        std::scoped_lock guard(lock);
        auto& one = loaded.at(at);
        if (done) one.saved = version;
        one.changedAt = now.steady;
        if (!done) return;
        for (auto& [player, job] : takingBack)
            if (auto const freed = job.unwritten.find(at); freed != job.unwritten.end() && freed->second <= version) job.unwritten.erase(freed);
        finishTakingBack();
    };
    try { writeFileReplacing(path, bytes, "the shared map"); }
    catch (...) {
        wrote(false);
        throw;
    }
    wrote(true);
    return true;
}
bool SharedMap::work(Time now) {
    std::scoped_lock whole(writing);
    // What fails rests for a while, and does not hold up the other.
    std::exception_ptr problem;
    bool saves = false;
    {
        std::scoped_lock guard(lock);
        if (!opened) return false;
        if (now.steady >= noFreeBefore) {
            try {
                if (freeOne(now)) return true;
            } catch (...) {
                noFreeBefore = now.steady + waitAfterFailure;
                problem = std::current_exception();
            }
        }
        saves = now.steady >= noSaveBefore;
    }
    bool saved = false;
    if (saves) {
        try { saved = saveOne(now, false); }
        catch (...) {
            std::scoped_lock guard(lock);
            noSaveBefore = now.steady + waitAfterFailure;
            throw;
        }
    }
    if (problem) std::rethrow_exception(problem);
    return saved;
}
void SharedMap::saveAll(Time now) {
    std::scoped_lock whole(writing);
    std::size_t left = 0;
    {
        std::scoped_lock guard(lock);
        left = unsaved();
    }
    std::exception_ptr problem;
    for (; left > 0; --left) {
        now.steady += std::chrono::milliseconds(1); // So that one that failed is behind the rest
        try { saveOne(now, true); } catch (...) { problem = std::current_exception(); }
    }
    if (problem) std::rethrow_exception(problem);
}
}
