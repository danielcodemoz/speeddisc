#pragma once
// SpeedDisc Focus — local read-only health indicators. No commands or repair.
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cwchar>
#include <filesystem>
#include <iomanip>
#include <locale>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#ifdef _MSC_VER
#pragma comment(lib, "Shell32.lib")
#pragma comment(lib, "Advapi32.lib")
#pragma comment(lib, "User32.lib")
#endif
#endif

namespace focus_health {
// severity 0=OK/informational, 1=attention, 2=critical, 3=unavailable.
// Links refer only to original read-only tool IDs; 0 means no tool.
struct Finding {
    int severity=3;
    int tool=0;
    std::string pt_title,en_title,pt_detail,en_detail;
    std::string key;
};
struct Sample {
    bool ram_known=false, disk_known=false, uptime_known=false;
    std::uint64_t ram_total=0, ram_available=0, disk_total=0, disk_available=0, uptime_ms=0;
    unsigned memory_load=0;
    enum class Restart { Unknown, NoIndicator, Pending };
    Restart restart=Restart::Unknown;
};
inline constexpr std::uint64_t GiB=1024ULL*1024*1024;
inline std::string gib(std::uint64_t bytes){
    std::ostringstream s; s.imbue(std::locale::classic());
    s<<std::fixed<<std::setprecision(1)<<static_cast<double>(bytes)/static_cast<double>(GiB)<<" GiB";
    return s.str();
}
inline std::vector<Finding> evaluate(const Sample& s) {
    std::vector<Finding> out;
    if(s.ram_known && s.ram_total>0 && s.memory_load<=100 && s.ram_available<=s.ram_total){
        const auto available=gib(s.ram_available);
        const auto used=std::to_string(s.memory_load)+"%";
        const int level=(s.memory_load>=95 && s.ram_available<GiB)?2:
            ((s.memory_load>=90 || s.ram_available<GiB/2)?1:0);
        out.push_back({level,15,
            level?"Pressão sobre a memória":"Memória disponível",
            level?"Memory pressure":"Available memory",
            available+" de memória física disponível; utilização "+used+". "+
                (level?"Reveja aplicações abertas no Gestor de Tarefas; não é prova de avaria.":"Sem pressão elevada neste instante."),
            available+" physical memory available; usage "+used+". "+
                (level?"Review open apps in Task Manager; this is not proof of a fault.":"No elevated pressure at this moment."),
            "memory"});
    } else {
        out.push_back({3,15,"Memória não consultada","Memory unavailable",
            "O Windows não disponibilizou uma leitura válida.","Windows did not provide a valid reading.","memory"});
    }
    if(s.disk_known && s.disk_total>0 && s.disk_available<=s.disk_total) {
        const auto available=gib(s.disk_available);
        const auto percent=static_cast<unsigned>(100.0*static_cast<double>(s.disk_available)/static_cast<double>(s.disk_total));
        // Quota-visible free space, not a SMART or drive-health check.
        const int level=(s.disk_available<GiB || (percent<2 && s.disk_available<5*GiB))?2:
            ((s.disk_available<10*GiB || (percent<5 && s.disk_available<25*GiB))?1:0);
        out.push_back({level,17,
            level?"Pouco espaço na unidade do sistema":"Espaço na unidade do sistema",
            level?"Low system drive space":"System drive space",
            available+" ("+std::to_string(percent)+"%) disponível. "+
                (level?"Consulte a lista de ficheiros maiores antes de escolher o que remover. Não mede a integridade do disco.":"Não foi detectado pouco espaço pelos limites actuais; não mede a integridade do disco."),
            available+" ("+std::to_string(percent)+"%) available. "+
                (level?"Review the largest-files list before choosing what to remove. Does not test drive integrity.":"No low-space condition at the current thresholds; does not test drive integrity."),
            "disk"});
    } else {
        out.push_back({3,17,"Espaço não consultado","Disk free space unavailable",
            "Não foi possível obter espaço disponível da unidade do Windows.","Could not obtain available space for the Windows volume.","disk"});
    }
    if(s.uptime_known) {
        const auto hours=s.uptime_ms/(60ULL*60*1000);
        const auto duration=std::to_string(hours/24)+" d "+std::to_string(hours%24)+" h";
        out.push_back({0,15,"Tempo de funcionamento","System uptime",
            duration+" desde o arranque reportado pelo Windows. Este valor não demonstra um problema.",
            duration+" since the Windows-reported boot. This value does not demonstrate a problem.",
            "uptime"});
    } else {
        out.push_back({3,15,"Tempo de funcionamento indisponível","Uptime unavailable",
            "A leitura de tempo de funcionamento não está disponível.","The uptime reading is not available.","uptime"});
    }
    if(s.restart==Sample::Restart::Pending) {
        out.push_back({1,0,"Reinício pendente","Restart pending",
            "O Windows regista um indicador de reinício pendente. Guarde o trabalho e reinicie quando for conveniente; nada foi alterado.",
            "Windows reports a pending restart indicator. Save your work and restart when convenient; nothing was changed.",
            "restart"});
    } else if(s.restart==Sample::Restart::NoIndicator) {
        out.push_back({0,0,"Sem indicador de reinício","No restart indicator",
            "Os dois indicadores de manutenção consultados não estão presentes. Isto não garante que não haja outros motivos para reiniciar.",
            "Neither of the two maintenance indicators checked is present. This does not rule out other reasons for restarting.",
            "restart"});
    } else {
        out.push_back({3,0,"Reinício não verificado","Restart status unavailable",
            "Não foi possível verificar os indicadores de manutenção do Windows.","Could not verify the Windows servicing indicators.","restart"});
    }
    return out;
}

#ifdef _WIN32
inline int registry_key_exists(const wchar_t* name){
    HKEY key=nullptr;
    const LONG status=RegOpenKeyExW(HKEY_LOCAL_MACHINE,name,0,KEY_READ|KEY_WOW64_64KEY,&key);
    if(status==ERROR_SUCCESS){RegCloseKey(key);return 1;}
    return status==ERROR_FILE_NOT_FOUND||status==ERROR_PATH_NOT_FOUND?0:-1;
}
inline Sample read_sample() {
    Sample s;
    MEMORYSTATUSEX mem{}; mem.dwLength=sizeof(mem);
    if(GlobalMemoryStatusEx(&mem)){
        s.ram_known=true; s.ram_available=mem.ullAvailPhys;
        s.ram_total=mem.ullTotalPhys; s.memory_load=mem.dwMemoryLoad;
    }
    wchar_t windows_dir[MAX_PATH+1]{}, volume[MAX_PATH+1]{};
    const UINT count=GetSystemWindowsDirectoryW(windows_dir,MAX_PATH+1);
    if(count>0 && count<=MAX_PATH && GetVolumePathNameW(windows_dir,volume,MAX_PATH+1)){
        ULARGE_INTEGER available{}, total{}, free_total{};
        if(GetDiskFreeSpaceExW(volume,&available,&total,&free_total)){
            s.disk_known=true; s.disk_available=available.QuadPart; s.disk_total=total.QuadPart;
        }
    }
    s.uptime_known=true; s.uptime_ms=GetTickCount64();
    // Read only existence of two documented maintenance indicators; no values.
    const int cbs=registry_key_exists(L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Component Based Servicing\\RebootPending");
    const int wu=registry_key_exists(L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\WindowsUpdate\\Auto Update\\RebootRequired");
    if(cbs==1||wu==1) s.restart=Sample::Restart::Pending;
    else if(cbs==0&&wu==0) s.restart=Sample::Restart::NoIndicator;
    return s;
}
#else
inline Sample read_sample(){return {};}
#endif
inline std::vector<Finding> scan(){return evaluate(read_sample());}

// Pure notification policy: only warning/critical, two consecutive samples,
// no repeats while a condition persists, and recurrence cooldown. Unavailable
// samples do not prove a prior issue resolved.
class AlertPolicy {
    using Clock=std::chrono::steady_clock;
    struct State {int seen=0, consecutive=0, alerted=0, previous_alert=0; bool has_last=false; Clock::time_point last{};};
    std::array<State,3> states{};
    static int index(const std::string& key){
        return key=="memory"?0:key=="disk"?1:key=="restart"?2:-1;
    }
public:
    std::vector<Finding> observe(const std::vector<Finding>& findings, Clock::time_point now){
        std::vector<Finding> alerts;
        for(const auto& f:findings){
            const int i=index(f.key); if(i<0) continue;
            auto& s=states[static_cast<unsigned>(i)];
            if(f.severity==3){s.seen=0;s.consecutive=0;continue;}
            if(f.severity==0){s.seen=0;s.consecutive=0;s.alerted=0;continue;}
            if(f.severity!=s.seen){s.seen=f.severity;s.consecutive=1;}
            else s.consecutive=std::min(2,s.consecutive+1);
            const bool cooldown_ok=!s.has_last || now-s.last>=std::chrono::minutes(30) ||
                (f.severity==2 && s.previous_alert<2);
            if(s.consecutive>=2 && f.severity>s.alerted && cooldown_ok) alerts.push_back(f);
        }
        return alerts;
    }
    void mark_delivered(const std::vector<Finding>& alerts, Clock::time_point now){
        for(const auto& f:alerts) {
            const int i=index(f.key); if(i<0) continue;
            auto& s=states[static_cast<unsigned>(i)];
            s.alerted=f.severity;s.previous_alert=f.severity;s.last=now;s.has_last=true;
        }
    }
};

#ifdef _WIN32
inline std::wstring wide_utf8(const std::string& text){
    if(text.empty()) return {};
    const int size=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),static_cast<int>(text.size()),nullptr,0);
    if(size<=0) return L"SpeedDisc";
    std::wstring out(static_cast<size_t>(size),L'\0');
    if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),static_cast<int>(text.size()),out.data(),size)) return L"SpeedDisc";
    return out;
}
template<size_t N> inline void fixed_text(wchar_t(&out)[N],const std::wstring& text) {
    const auto n=std::min(N-1,text.size());
    std::wmemcpy(out,text.data(),n);out[n]=L'\0';
}
inline BOOL CALLBACK own_window(HWND hwnd, LPARAM context){
    DWORD pid=0;GetWindowThreadProcessId(hwnd,&pid);
    if(pid==GetCurrentProcessId()&&IsWindowVisible(hwnd)&&!GetWindow(hwnd,GW_OWNER)){
        *reinterpret_cast<HWND*>(context)=hwnd;return FALSE;
    }
    return TRUE;
}
class TrayNotice {
    HWND owner=nullptr;
    HICON icon=nullptr;
    bool owns_icon=false;
    static constexpr UINT kId=0x5344484C;
    NOTIFYICONDATAW data() const {
        NOTIFYICONDATAW d{};d.cbSize=sizeof(d);d.hWnd=owner;d.uID=kId;return d;
    }
    void remove() {
        if(owner){auto d=data();Shell_NotifyIconW(NIM_DELETE,&d);owner=nullptr;}
        if(owns_icon&&icon) DestroyIcon(icon);
        icon=nullptr;owns_icon=false;
    }
    static HICON app_icon(HWND hwnd){
        // Get the class icon when available; no message across processes.
        auto result=reinterpret_cast<HICON>(GetClassLongPtrW(hwnd,GCLP_HICONSM));
        if(!result) result=reinterpret_cast<HICON>(GetClassLongPtrW(hwnd,GCLP_HICON));
        return result;
    }
    bool ensure(){
        HWND hwnd=nullptr;EnumWindows(own_window,reinterpret_cast<LPARAM>(&hwnd));
        if(!hwnd) return false;
        if(owner==hwnd) return true;
        remove(); owner=hwnd;
        wchar_t module[MAX_PATH+1]{};
        const DWORD n=GetModuleFileNameW(nullptr,module,MAX_PATH+1);
        if(n>0&&n<=MAX_PATH){
            const auto ico=std::filesystem::path(module).parent_path()/L"speeddisc.ico";
            icon=static_cast<HICON>(LoadImageW(nullptr,ico.c_str(),IMAGE_ICON,
                   GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_LOADFROMFILE));
            owns_icon=icon!=nullptr;
        }
        if(!icon) icon=app_icon(hwnd);
        if(!icon) icon=LoadIconW(nullptr,MAKEINTRESOURCEW(32512));
        auto d=data();d.uFlags=NIF_ICON|NIF_TIP;d.hIcon=icon;
        fixed_text(d.szTip,L"SpeedDisc");
        if(!Shell_NotifyIconW(NIM_ADD,&d)){remove();return false;}
        return true;
    }
public:
    TrayNotice()=default;
    TrayNotice(const TrayNotice&)=delete;
    TrayNotice& operator=(const TrayNotice&)=delete;
    ~TrayNotice(){remove();}
    void clear(){remove();}
    bool notify(const std::vector<Finding>& findings,bool en){
        if(findings.empty()||!ensure()) return false;
        auto d=data();d.uFlags=NIF_INFO;
        fixed_text(d.szInfoTitle,en?L"SpeedDisc — Health alert":L"SpeedDisc — Alerta do sistema");
        std::string message;
        bool critical=false;
        for(const auto& f:findings){
            if(!message.empty()) message+="; ";
            message+=en?f.en_title:f.pt_title;
            critical|=f.severity==2;
        }
        message+=en?". Open Troubleshoot to review.":". Abra o Diagnóstico para rever.";
        fixed_text(d.szInfo,wide_utf8(message));
        d.dwInfoFlags=critical?NIIF_ERROR:NIIF_WARNING;
        if(Shell_NotifyIconW(NIM_MODIFY,&d)) return true;
        // Explorer may have restarted; retry only on the next scheduled sample.
        remove(); return false;
    }
};
#else
class TrayNotice {
public:
    void clear(){}
    bool notify(const std::vector<Finding>&,bool){return false;}
};
#endif

// A single nonblocking worker for the current app lifetime, not an OS startup
// service. 90 second interval; check local metadata only. Stop wakes instantly.
class Monitor {
    std::atomic<bool> running{false},english{false};
    mutable std::mutex state_mutex;
    std::mutex lifecycle_mutex;
    std::condition_variable wake;
    std::vector<Finding> last;
    std::thread worker;
    AlertPolicy policy; // retained across in-session off/on toggles
    void loop(){
        TrayNotice notice;
        using Clock=std::chrono::steady_clock;
        auto remove_after=Clock::time_point::max();
        try {
            while(running.load()){
                auto results=scan();
                {std::lock_guard<std::mutex> lock(state_mutex);last=results;}
                const auto now=Clock::now();
                auto alerts=policy.observe(results,now);
                if(running.load() && !alerts.empty() && notice.notify(alerts,english.load())){
                    policy.mark_delivered(alerts,now);
                    remove_after=now+std::chrono::seconds(20);
                }
                const auto next=now+std::chrono::seconds(90);
                std::unique_lock<std::mutex> lock(state_mutex);
                if(remove_after<next){
                    wake.wait_until(lock,remove_after,[this]{return !running.load();});
                    lock.unlock();notice.clear();remove_after=Clock::time_point::max();lock.lock();
                }
                wake.wait_until(lock,next,[this]{return !running.load();});
            }
        } catch(...) {
            // Any exceptional failure stops monitoring; never crash the host
            // or leave a stale "active" status. Manual scans remain available.
            running=false;
        }
    }
public:
    Monitor()=default;
    Monitor(const Monitor&)=delete;
    Monitor& operator=(const Monitor&)=delete;
    ~Monitor(){stop();}
    void start(bool en=false){
        std::lock_guard<std::mutex> lock(lifecycle_mutex);
        english=en;
        if(running.load()) return;
        if(worker.joinable()) worker.join();
        running=true;
        try {worker=std::thread([this]{loop();});} catch(...) {running=false;}
    }
    void stop(){
        std::lock_guard<std::mutex> lock(lifecycle_mutex);
        running=false;wake.notify_all();
        if(worker.joinable()) worker.join();
    }
    void set_language(bool en){english=en;}
    bool enabled() const {return running.load();}
    std::vector<Finding> latest() const {
        std::lock_guard<std::mutex> lock(state_mutex);return last;
    }
};
} // namespace focus_health
