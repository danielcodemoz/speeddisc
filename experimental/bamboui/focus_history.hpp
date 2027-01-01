#pragma once
// SpeedDisc Focus: local-only maintenance summaries and read-only reminders.
// No arbitrary report strings, file paths, machine/user identifiers, network,
// startup task, repair command, or automatic deletion are stored or performed.
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <limits>
#include <locale>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifdef _MSC_VER
#pragma comment(lib, "Advapi32.lib")
#endif
#endif

namespace focus_history {
using Seconds = std::int64_t;
constexpr std::size_t maxRecords = 100;
constexpr std::size_t maxEncodedBytes = 16 * 1024;
constexpr Seconds maxTimestamp = 253402300799LL;
enum Status { Completed = 0, Issues = 1, Failed = 2, NotRun = 3 };
enum Schedule { Off = 0, Daily = 1, Weekly = 2 };

struct Record {
    Seconds timestamp = 0;
    int tool = 0;
    int status = NotRun;
    std::int64_t durationMS = 0;
    // -1 means unknown. Never estimate disk recovery from unrelated readings.
    std::int64_t bytesFreed = -1;
};
struct Snapshot {
    std::vector<Record> records; // most recent first
    int schedule = Off;
    Seconds nextDue = 0;
};

inline Seconds now() {
    return std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}
inline Seconds interval(int schedule) {
    return schedule == Daily ? 86400LL : schedule == Weekly ? 604800LL : 0;
}
inline bool validTime(Seconds n) { return n > 0 && n <= maxTimestamp; }
inline bool valid(const Record& r) {
    // 1..19 are the original reviewed tool IDs.
    return validTime(r.timestamp) && r.tool >= 1 && r.tool <= 19 &&
        r.status >= Completed && r.status <= NotRun &&
        r.durationMS >= 0 && r.durationMS <= 31536000000LL &&
        r.bytesFreed >= -1;
}
inline bool valid(const Snapshot& s) {
    return s.records.size() <= maxRecords &&
        (s.schedule == Off ? s.nextDue == 0 :
         (interval(s.schedule) > 0 && validTime(s.nextDue))) &&
        std::all_of(s.records.begin(), s.records.end(),
            [](const Record& r) { return valid(r); });
}
inline const char* statusLabel(int status, bool en) {
    switch (status) {
        case Completed: return en ? "Completed" : "Concluído";
        case Issues: return en ? "Completed with issues" : "Concluído com avisos";
        case Failed: return en ? "Failed" : "Falhou";
        default: return en ? "Not run" : "Não executado";
    }
}
inline std::string displayTime(Seconds epoch) {
    if (!validTime(epoch)) return "—";
    std::time_t stamp = static_cast<std::time_t>(epoch);
    std::tm tm{};
#ifdef _WIN32
    if (localtime_s(&tm, &stamp) != 0) return "—";
#else
    if (!localtime_r(&stamp, &tm)) return "—";
#endif
    char text[32]{};
    return std::strftime(text, sizeof(text), "%Y-%m-%d %H:%M", &tm) ? text : "—";
}
inline std::string encode(const Snapshot& s) {
    if (!valid(s)) return {};
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << "SDH1 " << s.schedule << ' ' << s.nextDue << ' ' << s.records.size() << '\n';
    for (const Record& r : s.records)
        out << r.timestamp << ' ' << r.tool << ' ' << r.status << ' ' <<
            r.durationMS << ' ' << r.bytesFreed << '\n';
    return out.str();
}
inline bool decode(std::string_view text, Snapshot& result) {
    // Strict, bounded parse. A corrupt registry value does not replace data.
    if (text.empty() || text.size() > maxEncodedBytes ||
        text.find('\0') != std::string_view::npos) return false;
    std::istringstream in{std::string(text)};
    in.imbue(std::locale::classic());
    Snapshot s;
    std::string magic;
    std::size_t n = 0;
    if (!(in >> magic >> s.schedule >> s.nextDue >> n) || magic != "SDH1" ||
        n > maxRecords) return false;
    s.records.reserve(n);
    for (std::size_t i = 0; i < n; ++i) {
        Record r;
        if (!(in >> r.timestamp >> r.tool >> r.status >> r.durationMS >>
            r.bytesFreed) || !valid(r)) return false;
        s.records.push_back(r);
    }
    std::string trailing;
    if (in >> trailing || !valid(s)) return false;
    // A canonical encoding excludes accidental extra bytes/fields and padding.
    if (encode(s) != text) return false;
    result = std::move(s);
    return true;
}
inline bool advanceDue(Snapshot& s, Seconds current) {
    if (!validTime(current) || !interval(s.schedule) ||
        !validTime(s.nextDue) || current < s.nextDue ||
        current > maxTimestamp - interval(s.schedule)) return false;
    // No catch-up storm: if the app was closed, one reminder on return.
    s.nextDue = current + interval(s.schedule);
    return true;
}

namespace detail {
#ifdef _WIN32
constexpr const wchar_t* regKey = L"Software\\DanielPro\\SpeedDiscFocus\\History";
constexpr const wchar_t* regValue = L"HistoryAndScheduleV1";
// A cooperative lock guards read-modify-write across simultaneous Focus
// windows in this Windows session. No security settings are changed.
class RegistryLock {
    HANDLE mutex_ = nullptr;
    bool owns_ = false;
public:
    RegistryLock() {
        mutex_ = CreateMutexW(nullptr, FALSE, L"Local\\DanielPro.SpeedDiscFocus.History.v1");
        if (mutex_) {
            const DWORD status = WaitForSingleObject(mutex_, 1500);
            owns_ = status == WAIT_OBJECT_0 || status == WAIT_ABANDONED;
        }
    }
    ~RegistryLock() {
        if (owns_) ReleaseMutex(mutex_);
        if (mutex_) CloseHandle(mutex_);
    }
    RegistryLock(const RegistryLock&) = delete;
    RegistryLock& operator=(const RegistryLock&) = delete;
    explicit operator bool() const { return owns_; }
};
inline bool read(Snapshot& s) {
    DWORD size = 0;
    LSTATUS r = RegGetValueW(HKEY_CURRENT_USER, regKey, regValue,
        RRF_RT_REG_BINARY, nullptr, nullptr, &size);
    if (r == ERROR_FILE_NOT_FOUND || r == ERROR_PATH_NOT_FOUND) {
        s = Snapshot{};
        return true;
    }
    if (r != ERROR_SUCCESS || size == 0 || size > maxEncodedBytes) return false;
    std::string encoded(size, '\0');
    r = RegGetValueW(HKEY_CURRENT_USER, regKey, regValue,
        RRF_RT_REG_BINARY, nullptr, encoded.data(), &size);
    if (r != ERROR_SUCCESS || size != encoded.size()) return false;
    return decode(encoded, s);
}
inline bool write(const Snapshot& s) {
    const std::string encoded = encode(s);
    if (encoded.empty() || encoded.size() > maxEncodedBytes) return false;
    HKEY key = nullptr;
    LSTATUS status = RegCreateKeyExW(HKEY_CURRENT_USER, regKey, 0, nullptr,
        REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, nullptr, &key, nullptr);
    if (status != ERROR_SUCCESS) return false;
    // One registry value is the full snapshot, avoiding a partial multi-value
    // update. Atomic replacement also preserves other unrelated preferences.
    status = RegSetValueExW(key, regValue, 0, REG_BINARY,
        reinterpret_cast<const BYTE*>(encoded.data()),
        static_cast<DWORD>(encoded.size()));
    RegCloseKey(key);
    return status == ERROR_SUCCESS;
}
#else
class RegistryLock {
public:
    explicit operator bool() const { return false; }
};
inline bool read(Snapshot&) { return false; }
inline bool write(const Snapshot&) { return false; }
#endif
} // namespace detail

class Store {
    mutable std::mutex mutex_;
    Snapshot state_;
#ifdef _WIN32
    bool persist_ = true;
#else
    bool persist_ = false;
#endif

    template<typename Change>
    bool mutate(Change change) {
        std::lock_guard<std::mutex> guard(mutex_);
        Snapshot s = state_;
        if (!persist_) {
            if (!change(s) || !valid(s)) return false;
            state_ = std::move(s);
            return true;
        }
        detail::RegistryLock lock;
        if (!lock || !detail::read(s)) return false;
        if (!change(s) || !valid(s) || !detail::write(s)) return false;
        state_ = std::move(s);
        return true;
    }
public:
    Store() = default;
    explicit Store(bool persist) : persist_(persist) {}
    Store(const Store&) = delete;
    Store& operator=(const Store&) = delete;
    void setPersistence(bool value) {
        std::lock_guard<std::mutex> guard(mutex_);
        persist_ = value;
    }
    bool load() {
        std::lock_guard<std::mutex> guard(mutex_);
        if (!persist_) return true;
        detail::RegistryLock lock;
        Snapshot s;
        if (!lock || !detail::read(s)) return false;
        state_ = std::move(s);
        return true;
    }
    Snapshot snapshot() const {
        std::lock_guard<std::mutex> guard(mutex_);
        return state_;
    }
    // Append only the numeric summary of a reviewed operation; no report
    // value/title text is accepted. Refreshes persisted state before writing.
    bool append(Record r) {
        if (!valid(r)) return false;
        return mutate([r](Snapshot& s) {
            s.records.insert(s.records.begin(), r);
            if (s.records.size() > maxRecords) s.records.resize(maxRecords);
            return true;
        });
    }
    bool setSchedule(int mode, Seconds current = now()) {
        if (mode < Off || mode > Weekly || !validTime(current) ||
            current > maxTimestamp - interval(mode)) return false;
        return mutate([mode,current](Snapshot& s) {
            if (s.schedule != mode) {
                s.schedule = mode;
                s.nextDue = mode == Off ? 0 : current + interval(mode);
            }
            return true;
        });
    }
    bool due(Seconds current = now()) const {
        std::lock_guard<std::mutex> guard(mutex_);
        return validTime(current) && interval(state_.schedule) > 0 &&
            validTime(state_.nextDue) && current >= state_.nextDue;
    }
    // True exactly once per due interval, after successful persisted advance.
    // The caller may THEN show a reminder OR perform read-only diagnostics.
    // Do not execute maintenance, elevate or register an OS scheduled task.
    bool claimDue(Seconds current = now()) {
        return mutate([current](Snapshot& s) { return advanceDue(s, current); });
    }
    bool acknowledge(Seconds current = now()) { return claimDue(current); }
};
} // namespace focus_history
