/* This file is part of RetroFE (ArcadeMaster fork). GPL-3.0, see LICENSE.txt. See DirListCache.h. */
#include "DirListCache.h"
#include "Log.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <thread>
#include <unordered_map>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#endif

namespace fs = std::filesystem;

namespace {

// enumerate a folder the way Utils::populateCache and ImportRomDirectory saw it
bool readFolder(const fs::path& dir, std::vector<DirListCache::Entry>& out) {
    std::error_code ec;
    fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
    if (ec) return false;
    for (; it != end; it.increment(ec)) {
        if (ec) { ec.clear(); continue; }
        DirListCache::Entry e;
        e.name = it->path().filename().string();
        if (e.name == "." || e.name == "..") continue;
        std::error_code ec2;
        e.isFile = it->is_regular_file(ec2) && !ec2;      // follows links, as is_file_or_link_to_file did
        ec2.clear();
        e.isDir = it->is_directory(ec2) && !ec2;
        out.push_back(std::move(e));
    }
    return true;
}

#ifdef _WIN32
struct Rec {
    std::wstring path;                 // as first asked for (re-read with this)
    uint64_t mtime = 0;
    DirListCache::Listing listing;     // null when missing
    bool missing = false;
    bool validated = false;            // checked against the disk in this run
};

std::mutex g_mx;
std::unordered_map<std::wstring, Rec> g_recs;
std::unordered_map<DWORD, bool> g_volumeOk;     // volume serial -> NTFS / ReFS
std::wstring g_file;
std::atomic<bool> g_started{false};
std::atomic<bool> g_loaded{false};
std::condition_variable g_loadedCv;
std::atomic<bool> g_dirty{false};
std::atomic<bool> g_saverRunning{false};
std::mutex g_saveMx;                            // one writer at a time

std::wstring keyOf(const fs::path& p) {
    std::wstring k = p.lexically_normal().make_preferred().wstring();
    while (k.size() > 3 && (k.back() == L'\\' || k.back() == L'/')) k.pop_back();
    std::transform(k.begin(), k.end(), k.begin(), [](wchar_t c) { return static_cast<wchar_t>(towlower(c)); });
    return k;
}

enum class Stat { Missing, Ok, NoCache };

// one open of the folder: does it exist, its last-write time, and may it be cached (NTFS / ReFS)
Stat statFolder(const std::wstring& path, uint64_t& mtime) {
    HANDLE h = CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);    // follows junctions and links
    if (h == INVALID_HANDLE_VALUE) {
        const DWORD e = GetLastError();
        if (e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND || e == ERROR_INVALID_NAME || e == ERROR_DIRECTORY ||
            e == ERROR_BAD_NETPATH || e == ERROR_BAD_PATHNAME || e == ERROR_NOT_READY || e == ERROR_INVALID_DRIVE)
            return Stat::Missing;
        return Stat::NoCache;   // access denied, sharing ... : let the normal read decide
    }
    BY_HANDLE_FILE_INFORMATION fi{};
    if (!GetFileInformationByHandle(h, &fi)) { CloseHandle(h); return Stat::NoCache; }
    if (!(fi.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) { CloseHandle(h); return Stat::Missing; }
    bool ok = false, known = false;
    {
        std::lock_guard<std::mutex> lk(g_mx);
        auto it = g_volumeOk.find(fi.dwVolumeSerialNumber);
        if (it != g_volumeOk.end()) { ok = it->second; known = true; }
    }
    if (!known) {
        wchar_t fsName[MAX_PATH + 1] = {};
        if (GetVolumeInformationByHandleW(h, nullptr, 0, nullptr, nullptr, nullptr, fsName, MAX_PATH + 1))
            ok = (_wcsicmp(fsName, L"NTFS") == 0 || _wcsicmp(fsName, L"ReFS") == 0);
        std::lock_guard<std::mutex> lk(g_mx);
        g_volumeOk[fi.dwVolumeSerialNumber] = ok;
    }
    CloseHandle(h);
    mtime = (static_cast<uint64_t>(fi.ftLastWriteTime.dwHighDateTime) << 32) | fi.ftLastWriteTime.dwLowDateTime;
    return ok ? Stat::Ok : Stat::NoCache;
}

void waitLoaded() {
    if (!g_started.load() || g_loaded.load()) return;
    std::unique_lock<std::mutex> lk(g_mx);
    g_loadedCv.wait(lk, [] { return g_loaded.load(); });
}

// --- the file: "AMDL", version, then per folder: path, last-write time, missing flag, entries ------------------
template <typename T> void put(std::ofstream& o, T v) { o.write(reinterpret_cast<const char*>(&v), sizeof(v)); }
template <typename T> bool get(std::ifstream& i, T& v) { return static_cast<bool>(i.read(reinterpret_cast<char*>(&v), sizeof(v))); }
void putStr(std::ofstream& o, const std::string& s) { put<uint32_t>(o, static_cast<uint32_t>(s.size())); o.write(s.data(), static_cast<std::streamsize>(s.size())); }
bool getStr(std::ifstream& i, std::string& s) {
    uint32_t n = 0; if (!get(i, n) || n > (1u << 20)) return false;
    s.resize(n); return n == 0 || static_cast<bool>(i.read(&s[0], n));
}
void putWStr(std::ofstream& o, const std::wstring& s) { put<uint32_t>(o, static_cast<uint32_t>(s.size())); o.write(reinterpret_cast<const char*>(s.data()), static_cast<std::streamsize>(s.size() * sizeof(wchar_t))); }
bool getWStr(std::ifstream& i, std::wstring& s) {
    uint32_t n = 0; if (!get(i, n) || n > 32768) return false;
    s.resize(n); return n == 0 || static_cast<bool>(i.read(reinterpret_cast<char*>(&s[0]), static_cast<std::streamsize>(n * sizeof(wchar_t))));
}
constexpr uint32_t kMagic = 0x4C444D41;   // "AMDL"
constexpr uint32_t kVersion = 1;

void loadFile() {
    std::ifstream in(fs::path(g_file), std::ios::binary);
    if (!in) return;
    uint32_t magic = 0, version = 0, count = 0;
    if (!get(in, magic) || magic != kMagic || !get(in, version) || version != kVersion || !get(in, count)) return;
    std::unordered_map<std::wstring, Rec> recs;
    recs.reserve(count);
    size_t names = 0;
    for (uint32_t r = 0; r < count; ++r) {
        Rec rec; uint8_t missing = 0; uint32_t n = 0;
        if (!getWStr(in, rec.path) || !get(in, rec.mtime) || !get(in, missing) || !get(in, n)) return;   // damaged: ignore it all
        rec.missing = missing != 0;
        auto v = std::make_shared<std::vector<DirListCache::Entry>>();
        v->reserve(n);
        for (uint32_t k = 0; k < n; ++k) {
            DirListCache::Entry e; uint8_t flags = 0;
            if (!get(in, flags) || !getStr(in, e.name)) return;
            e.isFile = (flags & 1) != 0; e.isDir = (flags & 2) != 0;
            v->push_back(std::move(e));
        }
        names += n;
        if (!rec.missing) rec.listing = std::move(v);
        recs[keyOf(rec.path)] = std::move(rec);
    }
    std::lock_guard<std::mutex> lk(g_mx);
    for (auto& [k, rec] : recs) g_recs.emplace(k, std::move(rec));   // something read meanwhile wins
    LOG_INFO("DirListCache", "loaded " + std::to_string(recs.size()) + " folder listings (" + std::to_string(names) + " names)");
}

void saveFile() {
    std::lock_guard<std::mutex> sl(g_saveMx);
    if (!g_dirty.exchange(false)) return;
    std::vector<std::pair<std::wstring, Rec>> snap;
    {
        std::lock_guard<std::mutex> lk(g_mx);
        snap.reserve(g_recs.size());
        for (const auto& [k, rec] : g_recs) if (rec.validated) snap.emplace_back(k, rec);   // unchecked folders are dropped
    }
    std::error_code ec;
    fs::create_directories(fs::path(g_file).parent_path(), ec);
    const fs::path tmp = fs::path(g_file + L".tmp");
    {
        std::ofstream o(tmp, std::ios::binary | std::ios::trunc);
        if (!o) { LOG_WARNING("DirListCache", "could not write " + fs::path(g_file).string()); return; }
        put(o, kMagic); put(o, kVersion); put<uint32_t>(o, static_cast<uint32_t>(snap.size()));
        for (const auto& [k, rec] : snap) {
            putWStr(o, rec.path);
            put(o, rec.mtime); put<uint8_t>(o, rec.missing ? 1 : 0);
            const uint32_t n = rec.listing ? static_cast<uint32_t>(rec.listing->size()) : 0;
            put(o, n);
            for (uint32_t i = 0; i < n; ++i) {
                const auto& e = (*rec.listing)[i];
                put<uint8_t>(o, static_cast<uint8_t>((e.isFile ? 1 : 0) | (e.isDir ? 2 : 0)));
                putStr(o, e.name);
            }
        }
        if (!o) { o.close(); fs::remove(tmp, ec); return; }
    }
    fs::rename(tmp, fs::path(g_file), ec);
    if (ec) { fs::remove(fs::path(g_file), ec); fs::rename(tmp, fs::path(g_file), ec); }
}

// a change is written a few seconds later, in the background (RetroFE is often ended without a clean exit)
void scheduleSave() {
    g_dirty.store(true);
    bool expected = false;
    if (!g_saverRunning.compare_exchange_strong(expected, true)) return;
    std::thread([] {
#ifdef _WIN32
        SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN);
#endif
        do {
            std::this_thread::sleep_for(std::chrono::seconds(5));
            saveFile();
        } while (g_dirty.load());
        g_saverRunning.store(false);
        if (g_dirty.load()) scheduleSave();
    }).detach();
}

// check one folder against the disk, read it again if it changed. Returns the record's state.
bool refresh(const std::wstring& key, const std::wstring& path, DirListCache::Listing& out) {
    uint64_t mtime = 0;
    const Stat st = statFolder(path, mtime);
    if (st == Stat::Missing) {
        std::lock_guard<std::mutex> lk(g_mx);
        Rec& r = g_recs[key];
        const bool changed = !r.missing;
        r.path = path; r.missing = true; r.listing.reset(); r.mtime = 0; r.validated = true;
        if (changed) g_dirty.store(true);
        out.reset();
        return false;
    }
    if (st == Stat::Ok) {
        std::lock_guard<std::mutex> lk(g_mx);
        auto it = g_recs.find(key);
        if (it != g_recs.end() && !it->second.missing && it->second.listing && it->second.mtime == mtime) {
            it->second.validated = true;
            out = it->second.listing;
            return true;
        }
    }
    auto v = std::make_shared<std::vector<DirListCache::Entry>>();
    if (!readFolder(fs::path(path), *v)) {
        std::lock_guard<std::mutex> lk(g_mx);
        Rec& r = g_recs[key];
        r.path = path; r.missing = true; r.listing.reset(); r.mtime = 0; r.validated = true;
        out.reset();
        return false;
    }
    out = v;
    if (st == Stat::Ok) {
        std::lock_guard<std::mutex> lk(g_mx);
        Rec& r = g_recs[key];
        r.path = path; r.mtime = mtime; r.listing = v; r.missing = false; r.validated = true;
        g_dirty.store(true);
    }
    return true;
}

void backgroundCheck() {
    SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN);   // low CPU and I/O priority
    const auto t0 = std::chrono::steady_clock::now();
    loadFile();
    {
        std::lock_guard<std::mutex> lk(g_mx);
        g_loaded.store(true);
    }
    g_loadedCv.notify_all();
    std::vector<std::pair<std::wstring, std::wstring>> todo;
    {
        std::lock_guard<std::mutex> lk(g_mx);
        for (const auto& [k, rec] : g_recs) if (!rec.validated) todo.emplace_back(k, rec.path);
    }
    size_t changed = 0;
    for (const auto& [k, p] : todo) {
        bool beforeMissing = false; DirListCache::Listing beforeList;
        {
            std::lock_guard<std::mutex> lk(g_mx);
            auto it = g_recs.find(k);
            if (it == g_recs.end() || it->second.validated) continue;   // the main thread got there first
            beforeMissing = it->second.missing; beforeList = it->second.listing;
        }
        DirListCache::Listing l;
        const bool ok = refresh(k, p, l);
        if (ok == beforeMissing || (ok && l != beforeList)) ++changed;
    }
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    LOG_INFO("DirListCache", "checked " + std::to_string(todo.size()) + " folders in " + std::to_string(ms) + " ms, " +
        std::to_string(changed) + " changed or gone");
    if (changed || g_dirty.load()) scheduleSave();
}
#endif

}   // namespace

void DirListCache::start(const std::string& frontendRoot) {
#ifdef _WIN32
    if (g_started.exchange(true)) return;
    // on C: (the local app data folder) when there is one: the frontend root may be a slow hard disk
    std::wstring base;
    if (const wchar_t* la = _wgetenv(L"LOCALAPPDATA"); la && *la) base = std::wstring(la) + L"\\ArcadeMaster";
    else base = fs::path(frontendRoot).wstring();
    uint64_t h = 1469598103934665603ull;   // FNV-1a of the root, so two frontends never share a file
    for (wchar_t c : keyOf(fs::path(frontendRoot))) { h ^= static_cast<uint64_t>(c); h *= 1099511628211ull; }
    wchar_t name[64];
    swprintf(name, 64, L"\\retrofe-dirlist-%016llx.bin", static_cast<unsigned long long>(h));
    g_file = base + name;
    std::thread(backgroundCheck).detach();
#else
    (void)frontendRoot;
#endif
}

bool DirListCache::enabled() {
#ifdef _WIN32
    return g_started.load();
#else
    return false;
#endif
}

bool DirListCache::list(const std::string& dir, Listing& out) {
    out.reset();
    if (dir.empty()) return false;
#ifdef _WIN32
    if (g_started.load()) {
        waitLoaded();
        const fs::path p(dir);
        const std::wstring key = keyOf(p);
        {
            std::lock_guard<std::mutex> lk(g_mx);
            auto it = g_recs.find(key);
            if (it != g_recs.end() && it->second.validated) {
                out = it->second.listing;
                return !it->second.missing && out;
            }
        }
        const bool ok = refresh(key, p.wstring(), out);
        if (g_dirty.load()) scheduleSave();
        return ok;
    }
#endif
    auto v = std::make_shared<std::vector<Entry>>();
    std::error_code ec;
    const fs::path p(dir);
    if (!fs::is_directory(p, ec) || ec || !readFolder(p, *v)) return false;
    out = v;
    return true;
}

void DirListCache::flush() {
#ifdef _WIN32
    if (g_started.load() && g_dirty.load()) saveFile();
#endif
}
