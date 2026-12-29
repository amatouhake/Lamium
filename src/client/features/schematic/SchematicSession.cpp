#include "features/schematic/SchematicSession.h"
#include "features/schematic/SharedSchematicFiles.h"
#include "features/schematic/StructureInflate.h"
#include "features/information/ServerSupport.h"
#include "features/map/WaypointSession.h"
#include "features/sharing/FileLink.h"
#include "features/sharing/SharedLink.h"
#include "app/Runtime.h"
#include "app/SessionIds.h"
#include <algorithm>
#include <chrono>
#include <deque>
#include <format>
#include <fstream>
#include <future>
#include <map>
#include <mutex>
#include <set>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>

namespace lamium::schematic::session {
namespace {
std::mutex mutex;
PlacementSet own; // As saved
PlacementSet set; // With the shared ones, for everything outside this file
std::string savedText;
std::optional<std::filesystem::path> destination;
unsigned world = 0;
bool loadFailed = false; // Never overwrite a file that could not be read.
std::uint64_t revision = 1;
std::uint64_t worldGeneration = 0; // world join / session stop, for view state
std::uint64_t nextId = 1; // never reset: ids are not reused within the session
struct Cached {
    std::optional<std::filesystem::file_time_type> modified;
    std::chrono::steady_clock::time_point checked;
    std::shared_ptr<Structure const> structure;
    std::string error;
};
std::map<std::string, Cached> cache;
// ---- Shared placements, under the same mutex ----
auto& link = lamium::sharing::schematics;
namespace carried = lamium::sharing::files;
using Clock = std::chrono::steady_clock;
using End = lamium::sharing::SharedEnd;
using Act = common::SharedAct;
std::vector<std::pair<std::uint64_t, common::SharedSchematic>> toldLast;
std::uint64_t linkRevision = 0;
bool stale = true; // `set` is to be put together again.
std::set<std::uint64_t> unlocked;
lamium::sharing::Moves moves;
std::map<std::uint64_t, SharedInfo> sent; // What an own one on its way will stand for, once packed
std::optional<std::string_view> sharedProblem;
std::optional<std::uint64_t> copied;
Sides sidesLast;
// The file of a shared placement: read from this computer, or received first.
struct SharedFile {
    enum class State { Reading, Coming, Here, Unreadable, NoRoom, Waiting } state = State::Reading;
    std::shared_ptr<Structure const> structure{};
    std::size_t memory = 0; // What the structure keeps
    std::string error{};
    Clock::time_point again{}; // Waiting: when to ask once more
    bool arrived = false;
};
std::map<std::string, SharedFile> sharedFiles;
// Work on files goes one after another off the frame; what each returns is run on it, under the mutex.
using Finish = std::function<void()>;
std::deque<std::function<Finish()>> jobs;
std::future<Finish> working;

constexpr size_t maxFiles = 2000;
constexpr std::uintmax_t maxFileSize = 256ull * 1024 * 1024;
// All shared structures together: other players share them, and they are here without being asked for.
constexpr std::size_t sharedMemoryMost = 1024ull * 1024 * 1024;

void log(std::string const& text) {
    try { Runtime::instance().self().getLogger().info("Schematics: {}", text); } catch (...) {}
}
// The next ones are called with the lock held.
void leaveShared() {
    toldLast.clear();
    unlocked.clear();
    moves.clear();
    sent.clear();
    jobs.clear();
    sharedFiles.clear(); // With the jobs that were to read them
    sharedProblem.reset();
    copied.reset();
    stale = true;
}
std::vector<SavedPlacement> told() {
    std::vector<SavedPlacement> out;
    toldLast.clear();
    for (auto& item : link.items()) {
        if (item.deleted) continue;
        toldLast.emplace_back(item.id, item.thing);
        out.push_back(placementFrom(item.id, item.thing, std::move(item.by)));
    }
    return out;
}
void putTogether() {
    stale = false;
    linkRevision = link.revision();
    set = merged(own, told());
    ++revision;
}
// Follows the joined world: reloads placements when it changes.
void followWorld() {
    auto place = map::waypoints::place();
    if (place.world == world && (place.active || own.placements.empty())) return;
    world = place.world;
    ++worldGeneration;
    own = {};
    leaveShared();
    savedText = encodePlacements(own);
    destination.reset();
    loadFailed = false;
    if (!place.active) return;
    destination = place.schematicFile;
    if (!destination || !std::filesystem::exists(*destination)) return;
    try {
        own = readPlacements(*destination);
        assignSessionIds(own.placements, nextId);
        savedText = encodePlacements(own);
    }
    catch (std::exception const& error) {
        loadFailed = true;
        log(std::string("could not load placements: ") + error.what());
    }
}
void follow() {
    followWorld();
    if (stale) putTogether();
}
bool saveOwn(PlacementSet candidate) {
    normalize(candidate);
    assignSessionIds(candidate.placements, nextId);
    if (auto text = encodePlacements(candidate); text != savedText) {
        if (loadFailed) return false;
        if (destination) {
            try { writePlacements(*destination, candidate); }
            catch (std::exception const& error) { log(std::string("could not save placements: ") + error.what()); return false; }
        }
        savedText = std::move(text);
    }
    own = std::move(candidate);
    stale = true;
    return true;
}
bool heldInPlace(std::uint64_t id) { return common::isSharedId(id) ? !unlocked.contains(id) : moves.underWay(id); }
bool commit(PlacementSet candidate) {
    auto split = splitChange(own, set, std::move(candidate), heldInPlace);
    if (!saveOwn(std::move(split.own))) return false;
    for (auto& op : split.ops) link.queue(std::move(op));
    putTogether();
    return true;
}
SharedFile const* sharedFile(std::string const& path) {
    auto const name = sharedFileOf(path);
    auto const found = name ? sharedFiles.find(*name) : sharedFiles.end();
    return found == sharedFiles.end() ? nullptr : &found->second;
}
std::shared_ptr<Structure const> load(std::string const& relative, std::string* error) {
    if (relative.starts_with(sharedFilePrefix)) {
        auto const* file = sharedFile(relative);
        if (error) *error = file ? file->error : std::string{};
        return file ? file->structure : nullptr;
    }
    auto now = std::chrono::steady_clock::now();
    auto found = cache.find(relative);
    auto cached = [&]() {
        if (error) *error = found->second.error;
        return found->second.structure;
    };
    // Snapshots run every frame: look at the file's time at most every two seconds.
    if (found != cache.end() && now - found->second.checked < std::chrono::seconds(2)) return cached();
    std::optional<std::filesystem::file_time_type> modified;
    auto fail = [&](std::string const& why, bool parsed = false) -> std::shared_ptr<Structure const> {
        if (found == cache.end() || found->second.error != why) log(relative + ": " + why);
        cache[relative] = {parsed ? modified : std::nullopt, now, nullptr, why};
        if (error) *error = why;
        return nullptr;
    };
    if (!safeSchematicPath(relative)) return fail("unsafe path");
    auto path = folder() / std::filesystem::u8path(relative);
    std::error_code code;
    auto time = std::filesystem::last_write_time(path, code);
    if (code) return fail("file not found");
    modified = time;
    if (found != cache.end() && found->second.modified == modified) {
        found->second.checked = now;
        return cached();
    }
    auto size = std::filesystem::file_size(path, code);
    if (code) return fail("could not read the file");
    if (size > maxFileSize) return fail("file too large");
    std::ifstream file(path, std::ios::binary);
    std::vector<std::uint8_t> bytes(static_cast<size_t>(size));
    if (!file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) return fail("could not read the file");
    try {
        auto structure = std::make_shared<Structure const>(parseStructure(bytes, &inflateStructureBody));
        // How long a large file takes, read and parsed, to set where the
        // Files tab asks first (confirmFileBytes, 2026-11-29).
        if (size >= 1024 * 1024) {
            auto const took = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - now).count();
            log(std::format("{}: {:.1f} MB loaded in {} ms", relative, static_cast<double>(size) / (1024 * 1024), took));
        }
        cache[relative] = {modified, now, structure, {}};
        if (error) error->clear();
        return structure;
    } catch (std::exception const& problem) {
        return fail(problem.what(), true);
    }
}
// The error a file is known to have, without reading anything.
std::string knownError(std::string const& file) {
    if (auto const* shared = sharedFile(file)) return shared->error;
    auto found = cache.find(file);
    return found == cache.end() ? std::string{} : found->second.error;
}
Sides sidesNow() {
    auto const settings = Runtime::instance().snapshot();
    return {link.seeing() == information::Support::Works, settings->schematic.shared, settings->schematic.mine};
}
bool roomFor(std::size_t memory) {
    std::size_t kept = 0;
    for (auto const& [name, file] : sharedFiles) kept += file.memory;
    return kept + memory <= sharedMemoryMost;
}
void take(std::string const& name, shared_files::Result result) {
    auto const at = sharedFiles.find(name);
    if (at == sharedFiles.end()) return; // No longer shared
    auto& file = at->second;
    file.structure.reset();
    file.memory = 0;
    if (result.absent) { file.state = SharedFile::State::Coming; return; }
    if (result.structure && !roomFor(result.memory)) {
        file.error = "the shared schematics together take too much memory";
        file.state = SharedFile::State::NoRoom;
    } else {
        file.structure = std::move(result.structure);
        file.memory = result.memory;
        file.error = std::move(result.error);
        file.state = file.structure ? SharedFile::State::Here : SharedFile::State::Unreadable;
    }
    if (!file.error.empty()) log("a shared file: " + file.error);
    ++revision;
}
// Reads, asks for and forgets the files the shared placements stand for.
void stepFiles(Clock::time_point now) {
    std::map<std::string, std::uint32_t> wanted;
    for (auto const& [id, thing] : toldLast) wanted[thing.file] = thing.bytes;
    for (auto const& [id, info] : sent) wanted[info.file] = info.bytes;
    auto const readFile = [](std::string const& name) {
        jobs.push_back([name]() -> Finish { return [name, result = shared_files::read(name)] { take(name, result); }; });
    };
    if (std::erase_if(sharedFiles, [&](auto const& one) { return !wanted.contains(one.first); }))
        for (auto& [name, file] : sharedFiles)
            if (file.state == SharedFile::State::NoRoom) { // There may be room now.
                file.state = SharedFile::State::Reading;
                readFile(name);
            }
    std::vector<std::string> coming;
    for (auto const& [name, size] : wanted) {
        auto const [at, isNew] = sharedFiles.try_emplace(name);
        auto& file = at->second;
        if (isNew) readFile(name);
        if (file.state == SharedFile::State::Waiting && now >= file.again) file.state = SharedFile::State::Coming;
        if (file.state != SharedFile::State::Coming) continue;
        coming.push_back(name);
        carried::get(name, size);
    }
    carried::keepGets(coming);
}
void stopSharing(std::uint64_t id, std::string_view problem) {
    if (auto const shared = moves.to(id); shared) return;
    sent.erase(id);
    moves.drop(id);
    sharedProblem = problem;
}
void takeCarried(lamium::sharing::FileQueue::Ended ended, Clock::time_point now) {
    using Carried = lamium::sharing::FileQueue::End;
    if (ended.ask == common::FileAsk::Get) {
        auto const at = sharedFiles.find(ended.name);
        if (at == sharedFiles.end()) return;
        if (ended.end != Carried::Done) {
            at->second.state = SharedFile::State::Waiting;
            at->second.again = now + std::chrono::seconds(30);
            at->second.error = "the file could not be received";
            return;
        }
        at->second.state = SharedFile::State::Reading;
        at->second.arrived = true;
        jobs.push_back([name = std::move(ended.name), bytes = std::move(ended.bytes)]() -> Finish {
            return [name, result = shared_files::keep(name, bytes)] { take(name, result); };
        });
        return;
    }
    for (auto const& [id, info] : std::map(sent)) {
        if (info.file != ended.name || moves.isAsked(id)) continue;
        int const index = indexOfId(own.placements, id);
        auto const as = moves.sharedId(id);
        if (ended.end != Carried::Done) stopSharing(id, ended.end == Carried::Full ? "schematic.shareNoRoom" : "schematic.shareFileFailed");
        else if (index >= 0 && as && link.queue({Act::Add, *as, sharedForm(own.placements[static_cast<size_t>(index)], info)})) moves.ask(id);
        else { // Deleted meanwhile, or no longer to be shared
            sent.erase(id);
            moves.drop(id);
        }
    }
}
// The server has it: it leaves the player's own, and looks to them as it did.
void moveOver(std::uint64_t id, std::uint64_t as) {
    sent.erase(id);
    int const index = indexOfId(own.placements, id);
    if (index < 0) return;
    auto candidate = own;
    auto const at = static_cast<size_t>(index);
    keepView(candidate.sharedViews, as, candidate.placements[at]);
    bool const chosen = candidate.selected == index;
    removePlacementAt(candidate, index);
    if (chosen) candidate.selectedShared = as;
    if (!saveOwn(std::move(candidate))) sharedProblem = "schematic.saveError";
}
void stepJobs() {
    if (working.valid()) {
        if (working.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        try { if (auto finish = working.get()) finish(); }
        catch (std::exception const& error) { log(std::string("work on a shared file failed: ") + error.what()); }
    }
    if (jobs.empty()) return;
    working = std::async(std::launch::async, std::move(jobs.front()));
    jobs.pop_front();
}
}

std::filesystem::path folder() { return Runtime::instance().self().getModDir() / "schematics"; }

std::vector<FileEntry> files() {
    std::vector<FileEntry> out;
    std::error_code code;
    auto root = folder();
    std::filesystem::create_directories(root, code);
    std::filesystem::recursive_directory_iterator it(root, std::filesystem::directory_options::skip_permission_denied, code), end;
    for (; !code && it != end && out.size() < maxFiles; it.increment(code)) {
        if (it.depth() > 4) { it.disable_recursion_pending(); continue; }
        if (!it->is_regular_file(code) || it->path().extension() != ".mcstructure") continue;
        auto relative = std::filesystem::relative(it->path(), root, code).generic_u8string();
        std::string text(relative.begin(), relative.end());
        if (!safeSchematicPath(text)) continue;
        out.push_back({std::move(text), it->file_size(code)});
    }
    std::sort(out.begin(), out.end(), [](auto const& a, auto const& b) { return a.relative < b.relative; });
    return out;
}

bool openFolder() {
    std::error_code code;
    auto root = folder();
    std::filesystem::create_directories(root, code);
    auto result = reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", root.c_str(), nullptr, nullptr, SW_SHOWNORMAL));
    if (result <= 32) log("could not open the schematics folder");
    return result > 32;
}

std::shared_ptr<Structure const> structure(std::string const& relative, std::string* error) {
    std::lock_guard lock(mutex);
    return load(relative, error);
}

std::shared_ptr<Structure const> loaded(std::string const& relative) {
    std::lock_guard lock(mutex);
    if (relative.starts_with(sharedFilePrefix)) return load(relative, nullptr);
    auto found = cache.find(relative);
    return found == cache.end() ? nullptr : found->second.structure;
}

std::string loadError(std::string const& relative) {
    std::lock_guard lock(mutex);
    return knownError(relative);
}

std::vector<Unreadable> unreadable() {
    std::lock_guard lock(mutex);
    std::vector<Unreadable> out;
    for (auto const& p : set.placements)
        if (auto error = knownError(p.file); !error.empty())
            out.push_back({p.id, p.name, p.shared ? p.shared->fileName + ".mcstructure" : p.file, std::move(error)});
    return out;
}

PlacementSet current() {
    std::lock_guard lock(mutex);
    follow();
    return set;
}

std::uint64_t generation() {
    std::lock_guard lock(mutex);
    follow();
    return worldGeneration;
}

bool change(std::function<bool(PlacementSet&)> const& mutation) {
    std::lock_guard lock(mutex);
    follow();
    auto candidate = set;
    if (!mutation(candidate)) return false;
    return commit(std::move(candidate));
}

bool place(std::string const& relative, Point feet, int dimension, std::string* error) {
    std::lock_guard lock(mutex);
    follow();
    if (!load(relative, error)) return false;
    if (own.placements.size() >= maxPlacements) { if (error) *error = "too many placements"; return false; }
    auto candidate = set;
    SavedPlacement added;
    added.file = relative;
    auto slash = relative.find_last_of('/');
    added.name = relative.substr(slash == std::string::npos ? 0 : slash + 1);
    if (added.name.ends_with(".mcstructure")) added.name.resize(added.name.size() - std::string_view(".mcstructure").size());
    added.dimension = dimension;
    added.placement.origin = feet;
    candidate.placements.push_back(std::move(added));
    candidate.selected = static_cast<int>(candidate.placements.size()) - 1;
    return commit(std::move(candidate));
}

Snapshot snapshot() {
    std::lock_guard lock(mutex);
    follow();
    auto const sides = sidesNow();
    if (sides != std::exchange(sidesLast, sides)) ++revision;
    Snapshot out{revision, set.selected, {}};
    for (auto const& p : set.placements) {
        auto& shown = out.placements.emplace_back(Shown{p, load(p.file, nullptr), p.visible, sides.shown(p)});
        shown.placement.visible = shown.switchedOn && shown.sideShown;
    }
    return out;
}

// ---- Shared placements ----
Sides sides() { return sidesNow(); }
void sharedFrame() {
    link.frame();
    auto const works = link.seeing() == information::Support::Works;
    if (works) carried::frame();
    auto const ended = link.takeEnded();
    auto files = carried::takeEnded();
    auto const now = Clock::now();
    std::lock_guard lock(mutex);
    followWorld();
    if (!works) {
        moves.dropUnasked();
        std::erase_if(sent, [](auto const& one) { return !moves.underWay(one.first); });
    }
    stepJobs();
    for (auto& one : files) takeCarried(std::move(one), now);
    for (auto const& [op, end] : ended) {
        if (op.act == Act::Add)
            if (auto const id = moves.end(op.id, end == End::Done)) {
                if (end == End::Done) moveOver(*id, op.id);
                else sent.erase(*id);
            }
        switch (end) {
        case End::Done: break;
        case End::NotAllowed: sharedProblem = "schematic.shareNotAllowed"; break;
        case End::Gone: sharedProblem = "schematic.shareGone"; break;
        case End::Full: sharedProblem = "schematic.shareFull"; break;
        case End::NoFile: sharedProblem = "schematic.shareFileFailed"; break;
        case End::NoAnswer: sharedProblem = "schematic.shareNoAnswer"; break;
        }
    }
    // What the player saw of those gone for good needs no remembering.
    if (!ended.empty() && link.complete()) {
        std::set<std::uint64_t> known;
        for (auto const& item : link.items()) known.insert(item.id);
        auto candidate = own;
        std::erase_if(candidate.sharedViews, [&](SharedView const& view) { return !known.contains(view.id); });
        if (!known.contains(candidate.selectedShared)) candidate.selectedShared = 0;
        if (candidate.sharedViews.size() != own.sharedViews.size() || candidate.selectedShared != own.selectedShared) saveOwn(std::move(candidate));
    }
    if (stale) putTogether();
    else if (link.revision() != linkRevision) {
        // Most answers change nothing that is drawn: then the ghosts and the check go on with what they have.
        auto const before = toldLast;
        auto shared = told();
        linkRevision = link.revision();
        set = merged(own, std::move(shared));
        if (toldLast != before) ++revision;
    }
    stepFiles(now);
}
std::string_view cannotShare() { return information::unusableReason(link.changing()); }
bool canShare() { return link.changing() == information::Support::Works; }
void share(std::uint64_t id) {
    std::lock_guard lock(mutex);
    follow();
    int const index = indexOfId(own.placements, id);
    if (index < 0 || !canShare() || moves.underWay(id)) return;
    moves.begin(id, lamium::sharing::newId());
    auto const& p = own.placements[static_cast<size_t>(index)];
    auto const slash = p.file.find_last_of('/');
    auto title = p.file.substr(slash == std::string::npos ? 0 : slash + 1);
    if (title.ends_with(".mcstructure")) title.resize(title.size() - std::string_view(".mcstructure").size());
    jobs.push_back([id, title = common::fittedFileName(title), path = folder() / std::filesystem::u8path(p.file)]() -> Finish {
        return [id, title, packed = std::make_shared<shared_files::Packed>(shared_files::pack(path))] {
            if (!moves.underWay(id)) return;
            if (packed->name.empty()) {
                if (!packed->error.empty()) log("sharing failed: " + packed->error);
                return stopSharing(id, packed->tooLarge ? "schematic.shareTooLarge" : "schematic.shareFileFailed");
            }
            // The others would find no room for it either. One shared already is counted.
            if (auto const known = sharedFiles.find(packed->name); (known == sharedFiles.end() || !known->second.structure) && !roomFor(packed->memory)) {
                log("sharing failed: the shared schematics together would take too much memory");
                return stopSharing(id, "schematic.shareNoMemory");
            }
            auto& file = sharedFiles[packed->name];
            file.state = SharedFile::State::Here;
            file.structure = packed->structure;
            file.memory = packed->memory;
            file.error.clear();
            sent[id] = {{}, packed->name, title, static_cast<std::uint32_t>(packed->bytes.size()), packed->structure->size};
            carried::put(packed->name, std::move(packed->bytes));
        };
    });
}
bool sharing(std::uint64_t id) {
    std::lock_guard lock(mutex);
    return moves.underWay(id);
}
std::optional<std::uint64_t> movedTo(std::uint64_t id) {
    std::lock_guard lock(mutex);
    return moves.to(id);
}
std::optional<int> receiving(std::string const& path) {
    std::lock_guard lock(mutex);
    auto const* file = sharedFile(path);
    if (!file || file->structure || !file->error.empty()) return std::nullopt;
    return file->arrived ? 100 : static_cast<int>(carried::progress(*sharedFileOf(path)) * 100);
}
std::optional<int> sending(std::uint64_t id) {
    std::lock_guard lock(mutex);
    if (!moves.underWay(id)) return std::nullopt;
    auto const at = sent.find(id);
    return at == sent.end() ? 0 : static_cast<int>(carried::progress(at->second.file) * 100);
}
bool locked(SavedPlacement const& p) {
    std::lock_guard lock(mutex);
    return heldInPlace(p.id);
}
void setLocked(std::uint64_t id, bool on) {
    std::lock_guard lock(mutex);
    if (!common::isSharedId(id)) return;
    if (on) unlocked.erase(id);
    else unlocked.insert(id);
}
void copyToMine(std::uint64_t id) {
    std::lock_guard lock(mutex);
    follow();
    int const index = indexOfId(set.placements, id);
    if (index < 0) return;
    auto const& p = set.placements[static_cast<size_t>(index)];
    if (!p.shared || !load(p.file, nullptr)) return;
    if (own.placements.size() >= maxPlacements) {
        sharedProblem = "schematic.copyFull";
        return;
    }
    jobs.push_back([p, to = folder(), generation = worldGeneration]() -> Finish {
        return [p, generation, relative = shared_files::copyOut(p.shared->file, p.shared->fileName, to)] {
            if (generation != worldGeneration) return; // Another world meanwhile
            auto candidate = own;
            auto mine = p;
            mine.id = 0;
            mine.shared.reset();
            mine.file = relative;
            candidate.placements.push_back(std::move(mine));
            if (relative.empty() || own.placements.size() >= maxPlacements || !saveOwn(std::move(candidate))) sharedProblem = "schematic.copyFailed";
            else copied = own.placements.back().id;
        };
    });
}
std::optional<std::uint64_t> takeCopied() {
    std::lock_guard lock(mutex);
    return std::exchange(copied, std::nullopt);
}
std::vector<DeletedPlacement> recentlyDeleted() {
    auto items = link.items();
    std::erase_if(items, [](auto const& item) { return !item.deleted; });
    std::ranges::stable_sort(items, [](auto const& a, auto const& b) { return a.deletedAt > b.deletedAt; });
    std::vector<DeletedPlacement> out;
    auto const now = Clock::now();
    for (auto const& item : items)
        if (int const days = lamium::sharing::daysSince(item.deletedAt, now); days < static_cast<int>(common::daysDeletedKept))
            out.push_back({item.id, placementFrom(item.id, item.thing, item.by), item.by, days});
    return out;
}
void restore(std::uint64_t id) { link.queue({Act::Restore, id, {}}); }
std::string_view cannotDeleteForGood() { return information::unusableReason(link.forgetting()); }
bool canDeleteForGood() { return link.forgetting() == information::Support::Works; }
void deleteForGood(std::uint64_t id) { link.queue({Act::Forget, id, {}}); }
std::optional<std::string_view> takeSharedProblem() {
    std::lock_guard lock(mutex);
    return std::exchange(sharedProblem, std::nullopt);
}

void start() {}
void stop() {
    {
        std::lock_guard lock(mutex);
        leaveShared();
    }
    if (working.valid()) working.wait(); // It works on files alone and takes no lock.
    std::lock_guard lock(mutex);
    working = {};
    own = {};
    set = {};
    sharedFiles.clear();
    savedText.clear();
    destination.reset();
    cache.clear();
    world = 0;
    ++worldGeneration;
    ++revision;
}
}
