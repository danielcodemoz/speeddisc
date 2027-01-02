// SpeedDisc Focus: unified BamboUI workstation with reviewed engine IPC.
#include <bamboo/bamboo.hpp>
#include <bamboo/core/embedded.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <filesystem>
#include <string>
#include <cstring>
#include <vector>
#include <atomic>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <chrono>
#include <sstream>
#include <iomanip>
#include <set>
#include "catalog.hpp"
#include "commands.hpp"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <commctrl.h>
#include <objbase.h>
#pragma comment(lib,"ole32.lib")
#pragma comment(lib,"uuid.lib")
#pragma comment(lib,"comctl32.lib")
#pragma comment(lib,"shell32.lib")
#pragma comment(lib,"user32.lib")
#pragma comment(lib,"advapi32.lib")
#endif
#include "health.hpp"
#include "focus_worker.hpp"
#include "focus_launch.hpp"
#include "focus_history.hpp"
using namespace bamboo;
namespace {
struct Model {
    bool en=false, light=true, measured=false, simulated=false, monitor=true, autoUpdates=true, qa=false, offscreen=false, adminSession=false;
    int category=0, selected=3, zoomMode=0, previousPage=0, resultPage=0, startupPage=0, historyPage=0;
    double ramTotal=0, ramFree=0, diskTotal=0, diskFree=0;
    bool ramOK=false,diskOK=false;
} m;
float zoomFactor=1.0f;
float S(float logical){return logical*zoomFactor;}
Length L(float logical){return px(S(logical));}
// Manual zoom is a percentage, independent of the window. Auto is opt-in via reset.
constexpr int minPercent=60, maxPercent=500;
float chooseScale(float width,float height,int percent){
    if(percent)return float(std::clamp(percent,minPercent,maxPercent))/100.f;
    const auto suggested=std::min(width/1340.f,height/780.f);
    return std::clamp(std::round(suggested*20.f)/20.f,1.f,2.5f);
}
int scalePercent(){return int(std::lround(zoomFactor*100));}
std::string zoomDraft, zoomError;
int cmdGroup=0, copiedCmd=-1;
std::string cmdQuery;
int queryEpoch=0;
bool copyError=false;
std::filesystem::path assetDir;
std::string logoPath;
std::string engineStatus, updStatus;
focus_worker::Client worker;
focus_worker::Snapshot workerState;
focus_history::Store history;
std::uint64_t cachedRevision=~std::uint64_t(0);
int pendingRunTool=0;
bool estimating=false, estimateShown=false, autoHardware=false, autoFolder=false;
int progressOwner=0;
std::chrono::steady_clock::time_point operationStarted{};
std::int64_t operationElapsed=-1;
void markOperationStarted(int owner){progressOwner=owner;operationStarted=std::chrono::steady_clock::now();operationElapsed=-1;}
focus_launch::PendingReadOnly pendingReadOnly;
std::set<std::string> selectedStartup;
bool winsock=false, pollScheduled=false, initUI=false, readyRequested=false, showResult=false,showStartup=false;
int qaRun=0;
std::string scheduledStatus;
std::filesystem::path selectedFolder;
std::mutex scheduledMutex;
std::vector<focus_health::Finding> scheduledFindings;
focus_health::Monitor monitor;
std::vector<focus_health::Finding> manualFindings;
bool scanned=false;
std::atomic<bool> updateEnabled{true}, updateEnglish{false}, ending{false};
std::mutex updateMutex, schedulerMutex;
std::condition_variable schedulerWake;
std::thread updateScheduler;
#ifdef _WIN32
HANDLE updaterHandle=nullptr;
#endif
struct Palette {Color bg,side,card,line,ink,dim,accent,soft,accentInk,gold,heroA,heroB;};
Palette palette() {
    if(m.light)return {rgb(0xf2f5f4),rgb(0x112f2b),rgb(0xffffff),rgb(0xd7e2de),rgb(0x102f2b),rgb(0x526661),rgb(0x096b52),rgb(0xe2f3ea),rgb(0xffffff),rgb(0x92601b),rgb(0xf2f5f4),rgb(0xf2f5f4)};
    return {rgb(0x0e191b),rgb(0x0c2524),rgb(0x192a2c),rgb(0x345054),rgb(0xeffaf6),rgb(0xb2c8c5),rgb(0x83e0ba),rgb(0x22443e),rgb(0x0a2722),rgb(0xffc57c),rgb(0x102522),rgb(0x172a31)};

}
const char* tr(const char* pt,const char* en){return m.en?en:pt;}
std::string title(const Tool& t){
    if(t.id==3)return tr("Resumo do sistema","System overview");
    if(t.id==14)return tr("Aplicações de arranque","Startup apps");
    return m.en?t.en:t.pt;
}
std::string detail(const Tool& t){return m.en?t.en_detail:t.pt_detail;}
const Tool& selected(){for(auto &t:tools)if(t.id==m.selected)return t;return tools[2];}
Element label(std::string s,float size,Color c,float weight=400){return text(s).text_size(S(std::max(15.f,size))).text_color(c).font_weight(weight).text_wrap(TextWrap::Wrap);}
Element button(Ui& ui,std::string s,Color bg,Color fg,std::function<void()> action,float h=48) {
    Props p; p.set("value",s).set("size",double(S(17.0f))).set("radius",double(S(11.0f))).set("height",double(S(h))).set("border",false).set("padding_x",double(S(10.0f)));
    auto b=ui.components().create("button",ui,p).bg(bg).text_color(fg);
    b.on_click([action=std::move(action),&ui]{action();ui.request_repaint();}); return b;
}
Element panel(const Palette& p) {auto v=col().bg(p.card).border(S(1),p.line).rounded(S(13)).p(S(20)).gap(S(12));if(!m.light)v.bg_gradient(p.card,rgb(0x1b3033),35);return v;}
Element icon(std::string path,const char* colour,float sz=25) {
    std::string s="<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 24 24\" fill=\"none\" stroke=\""+std::string(colour)+"\" stroke-width=\"1.8\" stroke-linecap=\"round\" stroke-linejoin=\"round\">"+path+"</svg>";
    return div().size(L(sz),L(sz)).shrink(0).icon_svg(s);
}
const char* iconColor(){return m.light?"#155640":"#9ed9b4";}
Element brand(const Palette& p,float size=68) {
    if(!logoPath.empty()) return div().size(L(size),L(size)).shrink(0).image_path(logoPath);
    return div().size(L(size),L(size)).rounded(S(12)).bg(rgb(0x106b60)).items_center().justify_center().child(label("SD",size*.32f,rgb(0xffffff),800));
}
void loadPreferences(){
#ifdef _WIN32
    DWORD n=0, size=sizeof n; const wchar_t* key=L"Software\\DanielPro\\SpeedDiscFocus\\Preferences";
    auto read=[&](const wchar_t* name,bool fallback){n=0;size=sizeof n;return RegGetValueW(HKEY_CURRENT_USER,key,name,RRF_RT_REG_DWORD,nullptr,&n,&size)==ERROR_SUCCESS?n!=0:fallback;};
    m.en=read(L"English",m.en);m.light=read(L"Light",m.light);m.monitor=read(L"Monitor",m.monitor);m.autoUpdates=read(L"AutomaticUpdates",m.autoUpdates);
    n=0;size=sizeof n;if(RegGetValueW(HKEY_CURRENT_USER,key,L"Zoom",RRF_RT_REG_DWORD,nullptr,&n,&size)==ERROR_SUCCESS){
        constexpr int oldZoom[]={0,100,110,120,135};
        m.zoomMode=n<=4?oldZoom[n]:n>=minPercent&&n<=maxPercent?int(n):0;
    }
#endif
}
void savePreferences(){
#ifdef _WIN32
    if(m.qa||m.adminSession)return;const wchar_t* key=L"Software\\DanielPro\\SpeedDiscFocus\\Preferences";
    auto write=[&](const wchar_t* name,DWORD d){RegSetKeyValueW(HKEY_CURRENT_USER,key,name,REG_DWORD,&d,sizeof d);};
    write(L"English",m.en);write(L"Light",m.light);write(L"Monitor",m.monitor);write(L"AutomaticUpdates",m.autoUpdates);write(L"Zoom",m.zoomMode);
#endif
}
void setPercent(int value){
    m.zoomMode=value==0?0:std::clamp(value,minPercent,maxPercent);
    zoomDraft.clear();zoomError.clear();
    savePreferences();
}
void applyZoomDraft(){
    if(zoomDraft.empty())return;
    int value=0;
    if(zoomDraft.size()<=3&&zoomDraft.find_first_not_of("0123456789")==std::string::npos)
        value=std::atoi(zoomDraft.c_str());
    if(value<minPercent||value>maxPercent){zoomError=tr("Usa um valor entre 60 e 500.","Enter a value between 60 and 500.");return;}
    setPercent(value);
}

void applyPreferences(){
    updateEnabled.store(m.autoUpdates&&!m.adminSession);updateEnglish.store(m.en);
    if(!m.qa&&!m.adminSession){monitor.set_language(m.en);if(m.monitor&&!monitor.enabled())monitor.start(m.en);else if(!m.monitor&&monitor.enabled())monitor.stop();}
    savePreferences();schedulerWake.notify_all();
}
bool launchUpdate(bool quiet,bool en){
#ifdef _WIN32
    std::lock_guard<std::mutex> guard(updateMutex);
    if(updaterHandle){if(WaitForSingleObject(updaterHandle,0)==WAIT_TIMEOUT)return false;CloseHandle(updaterHandle);updaterHandle=nullptr;}
    auto exe=assetDir/L"SpeedDisc-Focus-Update.exe";std::error_code ec;
    if(!std::filesystem::is_regular_file(exe,ec))return false;
    std::wstring args=L"\""+exe.wstring()+L"\" "+(quiet?L"--quiet":L"--check")+L" --version 0.3.3 --lang "+(en?L"en":L"pt");
    STARTUPINFOW si{};si.cb=sizeof si;PROCESS_INFORMATION pi{};
    if(!CreateProcessW(exe.c_str(),args.data(),nullptr,nullptr,FALSE,0,nullptr,assetDir.c_str(),&si,&pi))return false;
    CloseHandle(pi.hThread);updaterHandle=pi.hProcess;return true;
#else
    return false;
#endif
}
void scheduleUpdates(){
    updateScheduler=std::thread([]{
        std::unique_lock<std::mutex> lock(schedulerMutex);
        auto due=std::chrono::steady_clock::now()+std::chrono::seconds(20);
        focus_health::TrayNotice reminder;
        bool shown=false;
        while(!ending.load()){
            schedulerWake.wait_for(lock,std::chrono::seconds(20),[]{return ending.load();});
            if(ending.load())break;
            lock.unlock();
            try {
            if(shown){reminder.clear();shown=false;}
            auto now=std::chrono::steady_clock::now();
            if(updateEnabled.load()&&now>=due){launchUpdate(true,updateEnglish.load());due=now+std::chrono::hours(12);}
            if(!worker.snapshot().busy&&history.claimDue(focus_history::now())){
                auto results=focus_health::scan();int attention=0;
                for(auto &f:results)if(f.severity==1||f.severity==2)++attention;
                {std::lock_guard<std::mutex> guard(scheduledMutex);scheduledFindings=results;}
                focus_health::Finding f{1,0,"Diagnóstico programado: "+std::to_string(attention)+" alertas","Scheduled check: "+std::to_string(attention)+" alerts","Consulta local concluída.","Local check complete.","scheduled"};
                shown=reminder.notify({f},updateEnglish.load());
            }
            }catch(...){ /* Optional background diagnostics must never crash Focus. */ }
            lock.lock();
        }
        reminder.clear();
    });
}
void manualUpdate(){if(m.adminSession){updStatus=tr("Reabra o SpeedDisc normalmente para actualizar.","Reopen SpeedDisc normally to update.");return;}updStatus=launchUpdate(false,m.en)?tr("Verificação aberta.","Update check opened."):tr("O actualizador já está aberto ou indisponível.","Updater already open or unavailable.");}
void openPortfolio(){
#ifdef _WIN32
    ShellExecuteW(nullptr,L"open",L"https://danielpro.dev",nullptr,nullptr,SW_SHOWNORMAL);
#endif
}
void measure();
void runTroubleshoot(){manualFindings=focus_health::scan();scanned=true;m.category=0;measure();}
#ifdef _WIN32
BOOL CALLBACK identifyWindow(HWND hwnd,LPARAM ptr){
    DWORD pid=0;GetWindowThreadProcessId(hwnd,&pid);if(pid!=GetCurrentProcessId()||!IsWindowVisible(hwnd)||GetWindow(hwnd,GW_OWNER))return TRUE;
    wchar_t title[128]{};GetWindowTextW(hwnd,title,128);if(std::wstring(title)!=L"SpeedDisc")return TRUE;
    *reinterpret_cast<HWND*>(ptr)=hwnd;return FALSE;
}
void setWindowBrand(){
    auto app=GetModuleHandleW(nullptr);
    HICON big=(HICON)LoadImageW(app,MAKEINTRESOURCEW(101),IMAGE_ICON,GetSystemMetrics(SM_CXICON),GetSystemMetrics(SM_CYICON),LR_SHARED);
    HICON smallIcon=(HICON)LoadImageW(app,MAKEINTRESOURCEW(101),IMAGE_ICON,GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_SHARED);
    for(int i=0;i<120&&!ending.load();++i){
        HWND w=nullptr;EnumWindows(identifyWindow,reinterpret_cast<LPARAM>(&w));
        if(w){DWORD_PTR result=0;
            if(big){SetClassLongPtrW(w,GCLP_HICON,reinterpret_cast<LONG_PTR>(big));SendMessageTimeoutW(w,WM_SETICON,ICON_BIG,(LPARAM)big,SMTO_ABORTIFHUNG,1000,&result);}
            if(smallIcon){SetClassLongPtrW(w,GCLP_HICONSM,reinterpret_cast<LONG_PTR>(smallIcon));SendMessageTimeoutW(w,WM_SETICON,ICON_SMALL,(LPARAM)smallIcon,SMTO_ABORTIFHUNG,1000,&result);}
            return;}
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}
#endif
void measure() {
    m.measured=true;m.simulated=false;m.ramOK=m.diskOK=false;
#ifdef _WIN32
    MEMORYSTATUSEX mem{};mem.dwLength=sizeof mem;
    if(GlobalMemoryStatusEx(&mem)){m.ramOK=true;m.ramTotal=mem.ullTotalPhys/1073741824.0;m.ramFree=mem.ullAvailPhys/1073741824.0;}
    wchar_t path[MAX_PATH+1]{}; UINT n=GetWindowsDirectoryW(path,MAX_PATH);
    if(n>0 && n<MAX_PATH && path[1]==L':'){
        wchar_t root[]{path[0],L':',L'\\',L'\0'}; ULARGE_INTEGER available{},total{},free{};
        if(GetDiskFreeSpaceExW(root,&available,&total,&free)){m.diskOK=true;m.diskTotal=total.QuadPart/1073741824.0;m.diskFree=free.QuadPart/1073741824.0;}
    }
#endif
}
bool busy(){return worker.snapshot().busy||pendingRunTool!=0;}
void ensureWorker(){
    if(m.offscreen)return;
    auto state=worker.snapshot();
    if(!state.connected&&!state.busy&&!state.outcomeUnknown){
        const auto exe=assetDir/"SpeedDisc-GUI.exe";
        if(!worker.start(exe))engineStatus=tr("Não foi possível iniciar o motor.","Unable to start the engine.");
    }
}
void goPage(int page){
    if(busy()){engineStatus=tr("Aguarde a conclusão da operação actual.","Wait for the current operation to finish.");return;}
    pendingReadOnly.cancel();m.category=page;engineStatus.clear(); autoHardware=page==10;autoFolder=false;
    if(page==9||page==10)ensureWorker();
}
bool openTool(int id,bool, bool){
    if(id<1||id>19||busy())return false;
    if(m.category!=7)m.previousPage=m.category;
    m.category=7;m.selected=id;winsock=false;selectedStartup.clear();showResult=false;showStartup=false;m.resultPage=0;m.startupPage=0;engineStatus.clear(); estimateShown=estimating=autoHardware=autoFolder=false;
    progressOwner=0;operationElapsed=-1;operationStarted={};pendingReadOnly.request(id,true);ensureWorker();return true;
}
bool requiresAdmin(const Tool& t){return focus_launch::requiresAdmin(t.id,!selectedStartup.empty());}
bool isMutation(const Tool& t){return focus_launch::mutates(t.id,!selectedStartup.empty());}
std::string lang(){return m.en?"en":"pt";}
#ifdef _WIN32
bool isElevated(){
    HANDLE token=nullptr;if(!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token))return false;
    TOKEN_ELEVATION e{};DWORD got=0;bool admin=GetTokenInformation(token,TokenElevation,&e,sizeof e,&got)&&e.TokenIsElevated;CloseHandle(token);return admin;
}
std::string utf8(const std::filesystem::path& p){auto u=p.u8string();return std::string(u.begin(),u.end());}
std::filesystem::path pathUTF8(const std::string& s){return std::filesystem::u8path(s);}
std::filesystem::path pickPath(bool folder,const char* format){
    std::filesystem::path out;
    HRESULT init=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED|COINIT_DISABLE_OLE1DDE);
    if(FAILED(init))return out;
    IFileDialog* picker=nullptr;
    HRESULT hr=CoCreateInstance(folder?CLSID_FileOpenDialog:CLSID_FileSaveDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&picker));
    if(SUCCEEDED(hr)&&picker){
        FILEOPENDIALOGOPTIONS options=0;picker->GetOptions(&options);
        picker->SetOptions(options|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST|(folder?FOS_PICKFOLDERS:0));
        if(folder){picker->SetTitle(m.en?L"Choose folder to inspect":L"Escolher pasta a analisar");}
        else {
            bool pdf=std::strcmp(format,"pdf")==0;
            COMDLG_FILTERSPEC spec{pdf?L"PDF":L"Text",pdf?L"*.pdf":L"*.txt"};
            picker->SetFileTypes(1,&spec);picker->SetDefaultExtension(pdf?L"pdf":L"txt");
            picker->SetFileName(pdf?L"SpeedDisc-report.pdf":L"SpeedDisc-report.txt");
            picker->SetTitle(m.en?L"Save a new report":L"Guardar novo relatório");
        }
        HWND owner=nullptr;EnumWindows(identifyWindow,reinterpret_cast<LPARAM>(&owner));
        if(SUCCEEDED(picker->Show(owner))){
            IShellItem* item=nullptr;if(SUCCEEDED(picker->GetResult(&item))&&item){
                PWSTR value=nullptr;if(SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&value))&&value){out=value;CoTaskMemFree(value);}item->Release();
            }
        }picker->Release();
    }
    CoUninitialize();return out;
}
void openFolderFromPath(const std::string& path){
    std::error_code ec;auto p=pathUTF8(path);auto parent=p.parent_path();
    if(parent.empty()||!std::filesystem::is_directory(parent,ec))return;
    ShellExecuteW(nullptr,L"open",parent.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
}
void elevateFocus(Ui& ui,int id){
    if(m.qa||busy())return;
    auto exe=assetDir/L"SpeedDisc-Bambo.exe";
    if(id<0||id>19)return;
    std::wstring params=id==0?(m.en?L"--admin-session en":L"--admin-session pt"):L"--admin-focus "+std::to_wstring(id)+(m.en?L" en":L" pt"); if(id==19&&winsock)params+=L" winsock";
    SHELLEXECUTEINFOW info{};info.cbSize=sizeof info;info.fMask=SEE_MASK_NOCLOSEPROCESS;info.lpVerb=L"runas";info.lpFile=exe.c_str();info.lpParameters=params.c_str();info.lpDirectory=assetDir.c_str();info.nShow=SW_SHOWNORMAL;
    // Only a fresh, explicit confirmation in the privileged window may run a change.

    if(ShellExecuteExW(&info)){if(info.hProcess)CloseHandle(info.hProcess);worker.close_when_idle();ui.window_close();}
    else engineStatus=tr("A autorização não foi concedida. Nada foi executado.","Authorization not granted. Nothing was executed.");
}
LRESULT CALLBACK closeGuard(HWND wnd,UINT message,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR){
    if(message==WM_KEYDOWN&&(GetKeyState(VK_CONTROL)&0x8000)&&!(GetKeyState(VK_MENU)&0x8000)){
        int next=-1;
        if(w==VK_ADD||w==VK_OEM_PLUS)next=scalePercent()+5;
        if(w==VK_SUBTRACT||w==VK_OEM_MINUS)next=scalePercent()-5;
        if(w=='0'||w==VK_NUMPAD0)next=100;
        if(next>=0){setPercent(next);InvalidateRect(wnd,nullptr,FALSE);return 0;}
    }
    if(message==WM_CLOSE&&busy()){
        MessageBoxW(wnd,m.en?L"A maintenance or inspection operation is in progress. Wait until it finishes.":L"Está a decorrer uma operação. Aguarde até terminar.",L"SpeedDisc",MB_OK|MB_ICONINFORMATION);return 0;
    }
    if(message==WM_NCDESTROY)RemoveWindowSubclass(wnd,closeGuard,id);
    return DefSubclassProc(wnd,message,w,l);
}
void installGuard(Ui& ui,int attempt=0){
    HWND wnd=nullptr;EnumWindows(identifyWindow,reinterpret_cast<LPARAM>(&wnd));
    if(wnd){SetWindowSubclass(wnd,closeGuard,1,0);if(!IsZoomed(wnd))ShowWindow(wnd,SW_MAXIMIZE);return;}
    if(attempt<20)ui.schedule_after(.1f,[&ui,attempt]{installGuard(ui,attempt+1);});
}
#else
std::string utf8(const std::filesystem::path& p){return p.string();}
std::filesystem::path pickPath(bool,const char*){return {};}
void openFolderFromPath(const std::string&){}
void elevateFocus(Ui&,int){}
bool isElevated(){return false;}
#endif
std::string lang();
void scanFolder();
void checkHardware();
void syncWorker(Ui& ui){
    if(m.offscreen)return;
    if(worker.revision()!=cachedRevision){
        workerState=worker.snapshot();cachedRevision=workerState.revision;
        if(!workerState.busy&&operationStarted!=std::chrono::steady_clock::time_point{}&&operationElapsed<0){
            operationElapsed=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-operationStarted).count();
        }
        // Keep the original tool identity until the UI consumes its terminal event.
        // A fast result followed by navigation must never be attributed to another tool.
        if(pendingRunTool!=0&&workerState.lastEvent=="result"&&workerState.result.available){
            const int completedTool=pendingRunTool;
            pendingRunTool=0;
            auto& r=workerState.result;
            showResult=(m.category==7&&m.selected==completedTool);
            estimateShown=estimating;estimating=false;measure();
            int status=(r.status=="Concluído"||r.status=="Completed")?0:(r.status=="Concluído com ressalvas"||r.status=="Completed with issues")?1:(r.status=="Falhou"||r.status=="Failed")?2:3;
            if(!estimateShown&&!history.append({focus_history::now(),completedTool,status,r.durationMS,r.bytesFreed}))engineStatus=tr("Não foi possível guardar o histórico local.","Could not save local history.");
        }else if(pendingRunTool!=0&&!workerState.busy&&workerState.lastEvent=="error"){
            // The worker did not deliver a result; never invent a completed record.
            estimating=false;
            pendingRunTool=0;
        }
        if(workerState.lastEvent=="startup"&&workerState.startupAvailable&&m.selected==14)showStartup=true;
    }
    // Preview and inspection only, including while the worker connects.
    if(workerState.ready&&!busy()){
        if(autoHardware&&m.category==10){autoHardware=false;checkHardware();}
        if(autoFolder&&m.category==9){autoFolder=false;scanFolder();}
    }
    const int autoID=pendingReadOnly.tool();
    switch(pendingReadOnly.take(m.selected,m.category==7,workerState.connected,workerState.ready,workerState.busy||pendingRunTool!=0,workerState.outcomeUnknown)){
    case focus_launch::AutoAction::Estimate:
        if(worker.preview(autoID,lang())){
            estimating=true;estimateShown=false;pendingRunTool=autoID;
            markOperationStarted(autoID);showResult=false;engineStatus.clear();
        }else engineStatus=tr("Não foi possível iniciar a leitura.","Could not start preview.");
        break;
    case focus_launch::AutoAction::Inspection:
        if(worker.run(autoID,lang(),false)){pendingRunTool=autoID;markOperationStarted(autoID);showResult=false;engineStatus.clear();}
        else engineStatus=tr("Não foi possível iniciar a análise.","Could not start analysis.");
        break;
    case focus_launch::AutoAction::StartupList:
        showStartup=false;
        if(worker.startup(lang()))markOperationStarted(14);else engineStatus=tr("Não foi possível listar o arranque.","Could not list startup items.");
        break;
    default:break;
    }
    // UI-thread timer, only while worker is active/starting; no worker thread paints UI.
    if(qaRun>0&&m.qa&&workerState.ready&&!workerState.busy){const int id=qaRun;qaRun=0;if((id==3||id==15||id==17)&&worker.run(id,lang(),false)){pendingRunTool=id;markOperationStarted(id);}}
    if(!pollScheduled&&(pendingReadOnly.pending()||((autoHardware||autoFolder)&&workerState.connected)||pendingRunTool!=0||workerState.busy||(workerState.connected&&!workerState.ready)||((m.category==7||m.category==9||m.category==10)&&worker.revision()!=cachedRevision))){
        pollScheduled=true;ui.schedule_after(.20f,[&ui]{pollScheduled=false;ui.request_repaint();});
    }
}
void triggerRun(Ui& ui){
    const Tool& t=selected();
    // Only the explicit reviewed UI button invokes this function. NeedAdministrator
    // opens an elevated review; there is no carried consent or auto-run.
    const auto action=focus_launch::review(t.id,!selectedStartup.empty(),true,workerState.ready,busy(),workerState.admin,m.qa);
    using Action=focus_launch::ReviewAction;
    if(action==Action::DeniedQA){engineStatus=tr("Modo de teste: alterações desactivadas.","QA mode: system changes disabled.");return;}
    if(action==Action::NeedAdministrator){elevateFocus(ui,t.id);return;}
    if(action==Action::StartupList){pendingReadOnly.cancel();showStartup=false;if(worker.startup(lang()))markOperationStarted(14);else engineStatus=tr("Não foi possível listar o arranque.","Could not list startup items.");return;}
    if(action!=Action::Inspection&&action!=Action::ConfirmedChange)return;
    pendingReadOnly.cancel();
    std::vector<std::string> ids(selectedStartup.begin(),selectedStartup.end());
    if(worker.run(std::to_string(t.id),lang(),action==Action::ConfirmedChange,winsock&&t.id==19,t.id==14?ids:std::vector<std::string>{})){
        pendingRunTool=t.id;markOperationStarted(t.id);m.resultPage=0;showResult=false;engineStatus.clear();selectedStartup.clear(); estimating=estimateShown=false;showStartup=false;
    }else engineStatus=tr("Não foi possível iniciar. Verifique o estado do motor.","Could not start. Check engine status.");
}
void saveResult(const char* fmt){
    if(!showResult||!workerState.result.available||busy())return;
    auto file=pickPath(false,fmt);
    if(!file.empty()&&!worker.export_report(fmt,file))engineStatus=tr("Falha ao pedir exportação.","Could not request export.");
}
void chooseScanFolder(){
    auto folder=pickPath(true,"");
    if(folder.empty()||busy())return;
    selectedFolder=folder;engineStatus.clear();
    if(workerState.ready)scanFolder();else{autoFolder=true;ensureWorker();}
}
void scanFolder(){
    if(!selectedFolder.empty()&&!busy()&&workerState.ready){if(worker.storage(selectedFolder,lang()))markOperationStarted(-1);else engineStatus=tr("Não foi possível iniciar a análise.","Could not start analysis.");}
}
void checkHardware(){if(!busy()&&workerState.ready&&!worker.hardware(lang()))engineStatus=tr("Não foi possível consultar o equipamento.","Could not inspect hardware.");}
std::string gib(double x){char b[32];std::snprintf(b,sizeof b,"%.1f GiB",x);return b;}

const char* navIcon(int i){
    static const char* paths[]={"<path d=\"m3 10 9-7 9 7v11H3z\"/><path d=\"M9 21v-7h6v7\"/>","<path d=\"m12 3 9 5-9 5-9-5 9-5Zm-9 9 9 5 9-5M3 16l9 5 9-5\"/>","<path d=\"m15 3 6 6-7 7-5-5 6-8ZM9 11l-6 7 3 3 8-5M3 21h6\"/>","<path d=\"M3 12h5l3-7 4 14 3-7h3\"/>","<circle cx=\"12\" cy=\"12\" r=\"3\"/><path d=\"M12 3v3m0 12v3M3 12h3m12 0h3M5.6 5.6l2 2m8.8 8.8 2 2m0-12.8-2 2m-8.8 8.8-2 2\"/>"};
    return paths[std::clamp(i,0,4)];
}
const char* actionIcon(int n){
    static const char* v[]={
        "<path d=\"m5 12 14 0m-6-6 6 6-6 6\"/>",
        "<circle cx=\"12\" cy=\"12\" r=\"3\"/><path d=\"M12 3v3m0 12v3M3 12h3m12 0h3M5.6 5.6l2 2m8.8 8.8 2 2m0-12.8-2 2m-8.8 8.8-2 2\"/>",
        "<circle cx=\"12\" cy=\"12\" r=\"9\"/><path d=\"M12 11v6m0-10v1\"/>",
        "<path d=\"M4 12h16m-8-8v16\"/><circle cx=\"12\" cy=\"12\" r=\"9\"/>",
        "<path d=\"M20 11a8 8 0 1 0-2 6m2-12v6h-6\"/>",
        "<path d=\"M4 6h16M4 12h16M4 18h16M8 4v4m8 2v4m-5 2v4\"/>",
        "<path d=\"M4 19h16M5 15l4-4 3 3 6-8m-4 0h4v4\"/>",
        "<path d=\"M4 6h16v12H4zM8 10h8m-8 4h5\"/>",
        "<path d=\"M12 3a9 9 0 1 0 9 9 7 7 0 0 1-9-9Z\"/>",
        "<path d=\"M7 7h10v10H7zM3 12h4m10 0h4M12 3v4m0 10v4\"/>",
        "<path d=\"M3 12h4l3-6 4 12 3-6h4\"/>",
        "<path d=\"M6 18h12l-2-3V9a4 4 0 0 0-8 0v6zM10 21h4\"/>",
        "<path d=\"M4 4h7v7H4zM13 13h7v7h-7zM16 4h4v4m-4 0 4-4M4 16v4h4m0-4-4 4\"/>"
    };return v[std::clamp(n,0,12)];
}
void activate(Element& e,Ui& ui,std::string key,std::function<void()> action){
    e.key(key).focusable(true).cursor(Cursor::Hand);
    e.on_click([action,&ui]{action();ui.request_repaint();});
    e.on_key([action,&ui](int key,int what,int){if(what==1&&(key==257||key==32||key==335)){action();ui.request_repaint();return true;}return false;});
}
Element chip(Ui& ui,const Palette& p,std::string key,std::string caption,const char* glyph,std::function<void()> action,bool primary=false,float h=42) {
    auto c=row().h(L(h)).shrink(0).p(S(10)).gap(S(8)).items_center().justify_center().rounded(S(10)).bg(primary?p.accent:p.card).border(S(1),primary?p.accent:p.line);
    c.child(icon(glyph,primary?(m.light?"#ffffff":"#10291d"):iconColor(),20));
    if(!caption.empty())c.child(label(caption,16,primary?p.accentInk:p.ink,650));
    activate(c,ui,key,std::move(action));c.shadow_hover(ShadowLayer{0,S(2),S(5),0,p.line}).transition("box-shadow 150ms ease-out");return c;
}

const char* shortDescription(int id) {
    switch(id) {
      case 1:return tr("Temporários, caches e plano de energia.","Temp files, cache and performance.");
      case 2:return tr("Verificação com DISM e SFC, caches e temporários.","Cleanup, DISM and SFC.");
      case 3:return tr("Consulta de recursos sem alterar nada.","Inspect resources without changes.");
      case 4:return tr("Limpeza, ponto de restauro e reparação do Windows.","Extended Windows maintenance.");
      case 5:return tr("Temporários do Windows e utilizador.","Windows and user temporary files.");
      case 6:return tr("Cache de transferências do Windows Update.","Windows Update download cache.");
      case 7:return tr("Cache de miniaturas e ícones.","Thumbnail and icon caches.");
      case 8:return tr("Cache de Delivery Optimization.","Delivery Optimization cache.");
      case 9:return tr("Plano de energia de alto desempenho.","High performance power plan.");
      case 10:return tr("Relatórios de erros guardados.","Stored error reports.");
      case 11:return tr("Verificação dos ficheiros do sistema.","System file check.");
      case 12:return tr("Reparação da imagem do Windows.","Windows image repair.");
      case 13:return tr("Ponto de restauro do sistema.","System restore point.");
      case 14:return tr("Rever aplicações de arranque.","Review startup applications.");
      case 15:return tr("Consulta a versão do Windows, o processador, a memória e os discos.","Inspect system information.");
      case 16:return tr("Componentes antigos do Windows.","Superseded Windows components.");
      case 17:return tr("Localiza os ficheiros que ocupam mais espaço. A análise preserva os originais.","List largest files.");
      case 18:return tr("Caches de Chrome, Edge e Firefox.","Chrome, Edge and Firefox caches.");
      default:return tr("Cache DNS e opção Winsock.","DNS cache and Winsock option.");
    }
}
void selectCategory(int cat){
    if(busy()){engineStatus=tr("Aguarde a conclusão.","Wait until completion.");return;}
    pendingReadOnly.cancel();m.category=cat;m.simulated=false;engineStatus.clear(); autoHardware=autoFolder=false;
    if(cat==0){m.selected=3;return;}
    for(auto &t:tools)if(t.category==cat){m.selected=t.id;return;}
}
Element selectCard(Ui& ui,const Palette& p,const Tool& t,float h,float width){
    const bool active=false;
    auto card=col().w(L(width)).min_h(L(h)).shrink(0).rounded(S(14)).p(S(18)).gap(S(9)).bg(active?p.soft:p.card).border(S(active?2:1),active?p.accent:p.line);

    auto iconBox=div().size(L(40),L(40)).rounded(S(12)).bg(active?(m.light?rgb(0xdce6cd):rgb(0x41614c)):(m.light?p.soft:rgb(0x2c3b30))).items_center().justify_center();
    const int ic=t.id==1?2:t.id==2?4:t.id==3?3:t.id==4?1:t.category;
    iconBox.child(icon(navIcon(ic),iconColor(),23));
    const bool inspect=t.read_only||focus_launch::estimate(t.id);
    card.child(row().items_center().justify_between().child(iconBox).child(label(inspect?tr("Análise","Scan"):tr("Intervenção","Change"),15,inspect?p.accent:p.gold,650)));
    card.child(label(title(t),21,p.ink,730).w(pct(100)));
    card.child(label(shortDescription(t.id),17,p.dim).w(pct(100)));
    card.child(spacer());
    card.child(row().items_center().justify_between().child(label(inspect?tr("Analisar","Scan"):tr("Ver opções","View options"),17,p.accent,700)).child(icon(actionIcon(0),iconColor(),20)));
    activate(card,ui,"tool-"+std::to_string(t.id),[id=t.id]{if(openTool(id,m.en,m.light))m.simulated=false;});
    card.shadow_hover(ShadowLayer{0,S(3),S(7),0,p.line}).transition("box-shadow 150ms ease-out").layout_transition("tool-layout-"+std::to_string(t.id),160.0);
    return card;
}
Element systemFact(const Palette& p,int kind,std::string value,const char* labelText){
    const char* path=kind==0?"<rect x=\"3\" y=\"5\" width=\"18\" height=\"13\" rx=\"2\"/><path d=\"M8 21h8m-4-3v3\"/>":kind==1?"<rect x=\"3\" y=\"6\" width=\"18\" height=\"12\" rx=\"2\"/><path d=\"M7 10v4m5-4v4m5-4v4M7 18v3m5-3v3m5-3v3\"/>":"<rect x=\"3\" y=\"4\" width=\"18\" height=\"16\" rx=\"3\"/><path d=\"M3 14h18m-5 3h2\"/>";
    auto rowel=row().items_center().gap(S(10)).grow().min_w(L(0));
    rowel.child(icon(path,iconColor(),26));rowel.child(col().gap(S(4)).grow().min_w(L(0)).child(label(labelText,15,p.dim,600)).child(label(value,20,p.ink,700)));
    return rowel;
}
Element findingCard(Ui& ui,const Palette& p,const focus_health::Finding& f,int index,float width){
    const bool alert=f.severity==1||f.severity==2;
    Color accent=f.severity==2?rgb(0xb9523c):f.severity==1?p.gold:f.severity==3?p.dim:p.accent;
    auto box=panel(p).w(L(width)).shrink(0).p(S(13)).gap(S(7));
    auto head=row().items_center().gap(S(8));
    head.child(icon(actionIcon(alert?11:10),f.severity==2?"#b9523c":f.severity==1?"#c28b39":iconColor(),23));
    head.child(label(m.en?f.en_title:f.pt_title,17,p.ink,730).grow().min_w(L(0)));
    box.child(head).child(label(m.en?f.en_detail:f.pt_detail,15,p.dim));
    box.child(label(f.severity==0?tr("Indicador normal","Indicator within range"):f.severity==1?tr("Atenção","Attention"):f.severity==2?tr("Prioridade","Priority"):tr("Não verificado","Not verified"),14,accent,700));
    if(f.tool>0&&alert) box.child(chip(ui,p,"finding-"+std::to_string(index),tr("Rever solução","Review solution"),actionIcon(0),[id=f.tool]{openTool(id,m.en,m.light);}).w(L(165)));
    return box;
}
Element settingRow(Ui& ui,const Palette& p,std::string titleText,std::string description,std::string key,std::string value,const char* glyph,std::function<void()> action,bool primary=false){
    auto line=row().items_center().gap(S(14)).p(S(14)).rounded(S(12)).bg(p.card).border(S(1),p.line);
    line.child(div().size(L(42),L(42)).rounded(S(10)).bg(p.soft).items_center().justify_center().child(icon(glyph,iconColor(),25)));
    line.child(col().grow().min_w(L(0)).gap(S(4)).child(label(titleText,18,p.ink,700)).child(label(description,15,p.dim)));
    line.child(chip(ui,p,key,value,actionIcon(5),std::move(action),primary).w(L(146)));
    return line;
}
std::string displayBytes(std::int64_t n){if(n<0)return "—";double v=double(n);const char* units[]={"B","KiB","MiB","GiB","TiB"};int i=0;while(v>=1024&&i<4){v/=1024;++i;}char b[64];std::snprintf(b,sizeof b,i==0?"%.0f %s":"%.1f %s",v,units[i]);return b;}
std::string elapsed(std::int64_t ms){if(ms<0)return "—";char b[64];std::snprintf(b,sizeof b,"%.1f s",double(ms)/1000.0);return b;}
Element statusNote(const Palette& p,std::string caption,std::string msg){auto n=panel(p).gap(S(6)).p(S(14));n.child(label(caption,18,p.ink,700)).child(label(msg,16,p.dim));return n;}
Element progressPanel(Ui& ui,const Palette& p){
    auto box=panel(p).gap(S(12)).p(S(16));
    const auto progress=workerState.progress;
    const bool isBusy=workerState.busy;
    // A local elapsed clock records the actual operation from acceptance; a
    // completed engine report supplies its own authoritative duration.
    std::int64_t duration=operationElapsed;
    if(m.offscreen) duration=2400; // Explicitly synthetic offscreen preview only.
    else if(isBusy&&operationStarted!=std::chrono::steady_clock::time_point{})
        duration=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-operationStarted).count();
    else if(showResult&&workerState.result.available&&progressOwner==m.selected)
        duration=workerState.result.durationMS;
    auto header=row().items_center().gap(S(9));
    header.child(div().size(L(41),L(41)).rounded(S(10)).bg(p.soft).items_center().justify_center().child(icon(actionIcon(10),iconColor(),26)));
    header.child(col().grow().min_w(L(0)).gap(S(2)).child(label(isBusy?tr("Centro de diagnóstico","Diagnostic center"):tr("Processo registado","Recorded process"),21,p.ink,750)).child(label(isBusy?tr("Motor local em execução","Local engine running"):tr("Actividade recebida do motor","Activity received from engine"),15,p.dim,500)));
    if(duration>=0)header.child(col().gap(S(2)).child(label(tr("Tempo","Time"),14,p.dim,600)).child(label(elapsed(duration),17,p.ink,750)));
    box.child(header);
    auto current=col().gap(S(10)).rounded(S(12)).p(S(14)).bg(p.soft);
    if(!m.light)current.bg_gradient(rgb(0x284743),rgb(0x24404b),30);
    auto status=row().items_center().gap(S(8));
    // Small animated activity indicator, independent of completion estimates.
    if(isBusy){
        const int pulse=int(std::max<std::int64_t>(0,duration)/200)%3;
        auto dots=row().items_center().gap(S(4));
        for(int i=0;i<3;++i)dots.child(div().size(L(9),L(9)).rounded(S(5)).bg(i==pulse?p.accent:p.line));
        status.child(dots);
    }else status.child(icon(actionIcon(10),iconColor(),18));
    status.child(label(isBusy?tr("EM CURSO","RUNNING"):tr("REGISTADO","RECORDED"),14,p.accent,750).grow().min_w(L(0)));
    if(progress.total>0)status.child(label(tr("Etapa ","Step ")+std::to_string(progress.step)+"/"+std::to_string(progress.total),16,p.accent,750));
    current.child(status);
    current.child(label(progress.label.empty()?(isBusy?tr("A iniciar operação…","Starting operation…"):tr("Resultado do motor","Engine result")):progress.label,21,p.ink,730));
    if(progress.total>0&&progress.total<=12){
        auto segments=row().gap(S(5));
        for(int i=1;i<=progress.total;++i){
            // Segments describe observed step indices, not percentages.
            Color colour=i<progress.step?p.accent:i==progress.step?(isBusy?p.gold:p.accent):p.line;
            segments.child(div().grow().h(L(7)).rounded(S(4)).bg(colour));
        }current.child(segments);
    }
    if(progress.percent>=0&&progress.percent<=100){
        current.child(row().items_center().gap(S(10)).child(div().h(L(13)).grow().rounded(S(6)).bg(p.line).child(div().w(pct(float(progress.percent))).h(L(13)).rounded(S(6)).bg(p.accent))).child(label(std::to_string(progress.percent)+"%",18,p.accent,750)));
    }else current.child(label(isBusy?tr("A aguardar a próxima etapa…","Waiting for the next step…"):tr("Etapas processadas","Steps processed"),15,p.dim));
    box.child(current);
    if(!workerState.progressLog.empty()){
        auto logHead=row().items_center().gap(S(8));
        logHead.child(icon(actionIcon(9),iconColor(),20)).child(label(tr("Actividade recente","Recent activity"),18,p.ink,700).grow().min_w(L(0)));
        const size_t first=workerState.progressLog.size()>100?workerState.progressLog.size()-100:0;
        const auto entries=workerState.progressLog.size()-first;
        logHead.child(label(std::to_string(entries)+tr(" registos"," entries"),14,p.dim,600));box.child(logHead);
        auto log=col().gap(S(5)).h(L(std::min(210.0f,std::max(56.0f,float(entries)*54.0f)))).scroll_enabled(true).scroll_key("operation-log");
        // The newest actual event stays visible without scrolling.
        for(size_t i=workerState.progressLog.size();i>first;--i){
            const auto& q=workerState.progressLog[i-1];const bool latest=i==workerState.progressLog.size();
            std::string prefix=q.total>0?std::to_string(q.step)+"/"+std::to_string(q.total):"•";
            auto item=row().items_center().gap(S(10)).rounded(S(8)).p(S(8)).bg(latest?p.soft:p.card);
            item.child(div().size(L(10),L(10)).rounded(S(5)).bg(latest?p.accent:p.line));
            item.child(label(prefix,15,p.accent,750).w(L(44)));
            item.child(label(q.label,16,p.ink,latest?650:400).grow().min_w(L(0)));
            if(q.percent>=0)item.child(label(std::to_string(q.percent)+"%",15,p.dim,600));
            log.child(item);
        }box.child(log);
    }
    if(isBusy)box.child(row().items_center().gap(S(7)).child(icon(actionIcon(11),iconColor(),19)).child(label(tr("Pode minimizar. Aguarde antes de fechar ou iniciar outra tarefa.","You may minimize. Wait before closing or starting another task."),15,p.dim).grow().min_w(L(0))));
    return box;
}
Element pageControls(Ui& ui,const Palette& p,std::string key,int& page,int pages){
    auto c=row().items_center().gap(S(8));
    c.child(chip(ui,p,key+"prev",tr("Anterior","Previous"),"<path d=\"m19 12-14 0m6-6-6 6 6 6\"/>",[&page]{if(page>0)--page;}).w(L(116)));
    c.child(label(std::to_string(page+1)+" / "+std::to_string(std::max(1,pages)),15,p.dim,600));
    c.child(chip(ui,p,key+"next",tr("Seguinte","Next"),actionIcon(0),[&page,pages]{if(page+1<pages)++page;}).w(L(116)));
    return c;
}
Element resultPanel(Ui& ui,const Palette& p){
    auto& r=workerState.result;auto box=panel(p).gap(S(9)).p(S(16));
    box.child(row().gap(S(9)).items_center().child(div().size(L(37),L(37)).rounded(S(9)).bg(p.soft).items_center().justify_center().child(icon(actionIcon(3),iconColor(),23))).child(label(r.title,22,p.ink,750).grow().min_w(L(0))));
    box.child(label(r.status,17,(r.status=="Falhou"||r.status=="Failed"||r.status=="Análise parcial"||r.status=="Partial scan")?p.gold:p.accent,750));
    box.child(label(tr("Duração: ","Duration: ")+elapsed(r.durationMS)+(r.bytesFreed>=0?tr(" · Bytes de ficheiros removidos: "," · Logical file bytes removed: ")+displayBytes(r.bytesFreed):""),15,p.dim));
    if(r.rowsOmitted>0)box.child(label(tr("Alguns registos não são mostrados na interface. Exporte o relatório completo.","Some entries are not displayed. Export the complete report."),15,p.gold,600));
    const int perPage=8;int pages=std::max(1,(int(r.rows.size())+perPage-1)/perPage);m.resultPage=std::clamp(m.resultPage,0,pages-1);
    for(int i=m.resultPage*perPage;i<std::min(int(r.rows.size()),(m.resultPage+1)*perPage);++i){
        auto line=col().gap(S(4)).p(S(10)).rounded(S(9)).bg(i%2?p.card:p.soft);
        if(estimateShown)line.child(row().items_center().justify_between().gap(S(10)).child(label(r.rows[i].label,15,p.ink,620).grow().min_w(L(0))).child(label(r.rows[i].value,15,p.accent,690)));else line.child(label(r.rows[i].label,16,p.accent,700)).child(label(r.rows[i].value,17,p.ink));box.child(line);
    }
    if(pages>1)box.child(pageControls(ui,p,"result-pages",m.resultPage,pages));
    if(!workerState.busy)box.child(row().gap(S(10)).child(chip(ui,p,"export-txt",tr("Exportar TXT","Export TXT"),actionIcon(7),[]{saveResult("txt");}).w(L(150))).child(chip(ui,p,"export-pdf",tr("Exportar PDF","Export PDF"),actionIcon(7),[]{saveResult("pdf");}).w(L(150))));
    if(workerState.exportResult.available){
        auto e=workerState.exportResult;box.child(label(e.ok?tr("Relatório guardado: ","Report saved: ")+e.path:tr("Não foi possível exportar: ","Could not export: ")+e.error,15,e.ok?p.accent:p.gold,600));
    }
    return box;
}
Element workbench(Ui& ui,const Palette& p){
    auto t=selected();const float lw=std::max(680.f,ui.width()/zoomFactor);const float avail=lw-(lw>=1110?202:78)-(lw<1080?32:44);
    const bool hasResult=showResult&&workerState.result.available;
    const bool hasProgress=!estimateShown&&(m.offscreen||progressOwner==t.id)&&(workerState.busy||!workerState.progressLog.empty());
    const bool hasStartup=t.id==14&&showStartup&&workerState.startupAvailable;
    const bool wide=avail>=885;
    const bool split=wide&&(hasResult||hasProgress||hasStartup);
    const bool progressOnRight=split&&!hasResult&&!hasStartup;
    const bool triple=wide&&avail>=1700&&hasResult&&hasProgress;
    const float workWidth=std::max(280.0f,avail);
    auto workspace=col().gap(S(13)).min_w(L(0)).w(L(workWidth));
    auto secondary=col().gap(S(12)).min_w(L(0));
    auto processColumn=col().gap(S(12)).min_w(L(0));
    auto primary=col().gap(S(12)).min_w(L(0));
    auto head=row().items_center().gap(S(12));
    head.child(chip(ui,p,"back-review",tr("Voltar","Back"),"<path d=\"m19 12-14 0m6-6-6 6 6 6\"/>",[]{if(!busy()){m.category=m.previousPage==7?0:m.previousPage;engineStatus.clear();}}).w(L(105)));
    head.child(label(estimating?tr("A analisar…","Scanning…"):estimateShown?tr("Resultado da análise","Scan results"):hasResult?tr("Relatório","Report"):tr("Detalhes","Details"),23,p.ink,740).grow().min_w(L(0)));
    if(workerState.admin)head.child(label(tr("Administrador","Administrator"),15,p.gold,700));
    workspace.child(head);
    auto review=panel(p).gap(S(12)).p(S(18));
    review.child(row().items_center().gap(S(14)).child(div().size(L(42),L(42)).rounded(S(13)).bg(p.soft).items_center().justify_center().child(icon(navIcon(t.id==3?3:t.category),iconColor(),33))).child(col().grow().min_w(L(0)).gap(S(4)).child(label(title(t),23,p.ink,780)).child(label((estimateShown||estimating||pendingReadOnly.pending())?tr("Só leitura","Read only"):isMutation(t)?tr("Alteração · confirmação obrigatória","Change · confirmation required"):tr("Só leitura","Read only"),15,p.accent,700))));
    if(estimating||(pendingReadOnly.pending()&&focus_launch::estimate(t.id))){
        review.child(label(tr("A medir o espaço ocupado. Os teus ficheiros ficam intactos.","Measuring disk usage. Your files stay untouched."),16,p.dim));
    }else if(estimateShown){
        review.child(label(tr("Nenhum ficheiro foi apagado. O espaço que podes libertar depende dos ficheiros em uso e das permissões.","No files were deleted. Actual savings depend on permissions and files in use."),16,p.dim));
        if(workerState.result.status=="Análise parcial"||workerState.result.status=="Partial scan")
            review.child(label(tr("Algumas pastas estavam protegidas ou atingiram o limite de análise.","Some folders were protected or reached the scan limit."),15,p.gold,600));
        review.child(div().h(L(1)).bg(p.line));
        review.child(label(t.category==1?tr("O que o pacote altera","What the package changes"):tr("Se decidires continuar","If you continue"),17,p.ink,720));
        if(t.id==2)review.child(label(tr("Também activa o plano de energia Alto desempenho.","Also enables the High performance power plan."),15,p.gold,630));
        review.child(label(detail(t),15,p.dim));
    }else review.child(label(detail(t),16,p.dim));
    if(t.id==19){
        review.child(label(tr("Opcional: repor Winsock pode exigir reinício e afectar temporariamente a ligação.","Optional: resetting Winsock may require reboot and temporarily affect connectivity."),16,p.dim));
        if(!workerState.busy)review.child(chip(ui,p,"winsock-opt",winsock?tr("Winsock incluido","Winsock included"):tr("Winsock desligado","Winsock off"),actionIcon(5),[]{winsock=!winsock;},winsock).w(L(190)));
    }
    if(workerState.outcomeUnknown){
        review.child(statusNote(p,tr("Resultado desconhecido","Unknown outcome"),tr("A ligação ao motor foi interrompida. Não repita automaticamente uma operação; confirme o estado do Windows.","Engine connection was interrupted. Do not automatically repeat an operation; check Windows state.")));
    }else if(!workerState.ready){
        review.child(label(m.offscreen?tr("Motor local · actividade apenas após confirmação.","Local engine · activity only after confirmation."):tr("A ligar ao motor local…","Connecting to local engine…"),16,p.dim));
        if(!workerState.connected&&!m.offscreen)review.child(chip(ui,p,"reconnect",tr("Ligar ao motor","Connect engine"),actionIcon(4),ensureWorker).w(L(180)));
    }else if(!busy()&&!pendingReadOnly.pending()){
        if(t.id==14){
            if(selectedStartup.empty()){
                review.child(chip(ui,p,"startup-scan",showStartup?tr("Actualizar lista","Refresh list"):tr("Listar aplicações","List apps"),actionIcon(4),[]{showStartup=false;if(worker.startup(lang()))markOperationStarted(14);}).w(L(205)));
                if(!workerState.admin&&!m.qa){
                    review.child(label(tr("Para desactivar entradas, abre a gestão de arranque e escolhe as aplicações na janela autorizada.","To disable entries, open startup management and select apps in the authorised window."),15,p.dim));
                    review.child(chip(ui,p,"startup-admin",tr("Gerir arranque","Manage startup"),actionIcon(5),[&ui]{elevateFocus(ui,14);},true).w(L(215)));
                }
            }else review.child(label(std::to_string(selectedStartup.size())+tr(" seleccionadas"," selected"),15,p.dim));
        }else if(focus_launch::estimate(t.id)&&!estimateShown&&!workerState.admin&&!showResult&&!workerState.busy){
            review.child(chip(ui,p,"preview",tr("Analisar agora","Scan now"),actionIcon(10),[]{pendingReadOnly.request(m.selected);},true).w(L(199)));
        }else if(hasResult&&!estimateShown&&isMutation(t)){
            review.child(chip(ui,p,"return-home",tr("Voltar ao início","Back to home"),navIcon(0),[]{selectCategory(0);},true).w(L(190)));
        }else if(requiresAdmin(t)&&!workerState.admin&&!m.qa){
            review.child(label(tr("O Windows vai pedir autorização. Revê e confirma na nova janela.","Windows will ask for permission. Review and confirm in the new window."),15,p.dim));
            review.child(chip(ui,p,"run-admin",t.category==1?tr("Rever pacote","Review package"):estimateShown?tr("Rever limpeza","Review cleanup"):tr("Rever alteração","Review change"),actionIcon(0),[&ui]{elevateFocus(ui,m.selected);},true).w(L(226)));

        }else if(m.qa&&isMutation(t)){
            review.child(label(tr("Modo de teste: alterações bloqueadas.","QA mode: changes blocked."),15,p.gold,650));
        }else{
            review.child(chip(ui,p,"run-operation",isMutation(t)?(t.category==1?tr("Aplicar pacote","Apply package"):tr("Confirmar alteração","Confirm change")):showResult?tr("Repetir análise","Repeat inspection"):tr("Iniciar análise","Start inspection"),actionIcon(0),[&ui]{triggerRun(ui);},true).w(L(230)));
        }
    }
    if(estimateShown&&!busy())review.child(chip(ui,p,"rescan",tr("Repetir análise","Scan again"),actionIcon(4),[]{pendingReadOnly.request(m.selected);showResult=estimateShown=false;m.resultPage=0;},false).w(L(210)));
    if(!engineStatus.empty())review.child(label(engineStatus,15,p.gold,650));
    if(!workerState.errorMessage.empty())review.child(label(workerState.errorMessage,15,p.gold,650));
    primary.child(review);
    if(hasProgress){if(triple)processColumn.child(progressPanel(ui,p));else if(progressOnRight)secondary.child(progressPanel(ui,p));else primary.child(progressPanel(ui,p));}
    if(hasStartup){
        auto box=panel(p).gap(S(8));box.child(label(tr("Aplicações de arranque","Startup applications"),23,p.ink,750));
        box.child(label(workerState.admin?tr("Escolhe apenas as entradas a desactivar.","Select only the entries to disable."):tr("Lista de aplicações que arrancam com o Windows.","Apps that launch with Windows."),15,p.dim));
        if(workerState.itemsOmitted>0)box.child(label(tr("Algumas entradas foram omitidas pela interface.","Some entries were omitted by the interface."),14,p.gold));
        for(auto& warning:workerState.warnings)box.child(label(warning,15,p.gold));
        const int per=8;int pages=std::max(1,(int(workerState.startupItems.size())+per-1)/per);m.startupPage=std::clamp(m.startupPage,0,pages-1);
        for(int i=m.startupPage*per;i<std::min(int(workerState.startupItems.size()),(m.startupPage+1)*per);++i){
            auto item=workerState.startupItems[i];bool picked=selectedStartup.count(item.id)!=0;
            auto line=row().items_center().gap(S(12)).p(S(10)).rounded(S(10)).bg(p.soft);
            line.child(col().grow().min_w(L(0)).gap(S(5)).child(label(item.name,17,p.ink,650)).child(label(item.detail,14,p.dim)));
            if(workerState.admin&&!m.qa&&item.canDisable&&!item.id.empty()&&!workerState.busy)line.child(chip(ui,p,"startup-pick-"+std::to_string(i),picked?tr("Seleccionada","Selected"):tr("Seleccionar","Select"),actionIcon(3),[id=item.id]{if(selectedStartup.count(id))selectedStartup.erase(id);else selectedStartup.insert(id);},picked).w(L(148)));
            else line.child(label(tr("Só consulta","Read only"),14,p.dim));
            box.child(line);
        }
        if(pages>1)box.child(pageControls(ui,p,"startup-pages",m.startupPage,pages));
        if(!selectedStartup.empty()&&!busy()&&workerState.admin&&!m.qa)box.child(chip(ui,p,"disable-startup-bottom",tr("Confirmar desactivação","Confirm disable"),actionIcon(0),[&ui]{triggerRun(ui);},true).w(L(245)));
        if(split)secondary.child(box);else primary.child(box);
    }
    if(hasResult)secondary.child(resultPanel(ui,p));
    if(triple){const float width=workWidth-28.0f;primary.w(L(width*.28f)).shrink(0);processColumn.w(L(width*.32f)).shrink(0);secondary.w(L(width*.40f)).shrink(0);workspace.child(row().gap(S(14)).child(primary).child(processColumn).child(secondary));}
    else if(split){const float width=workWidth-14.0f;primary.w(L(width*.40f)).shrink(0);secondary.w(L(width*.60f)).shrink(0);workspace.child(row().gap(S(14)).child(primary).child(secondary));}
    else if(estimateShown&&hasResult){workspace.child(secondary);workspace.child(primary);}else {workspace.child(primary);if(hasResult)workspace.child(secondary);}
    return workspace;
}
void exportHistory(){
#ifdef _WIN32
    auto path=pickPath(false,"txt");if(path.empty())return;
    auto snap=history.snapshot();std::ostringstream out;out<<"SpeedDisc — "<<tr("Histórico de manutenção","Maintenance history")<<"\r\n";
    for(auto& rec:snap.records){
        std::string name="SpeedDisc";for(auto& t:tools)if(t.id==rec.tool)name=title(t);
        out<<focus_history::displayTime(rec.timestamp)<<" | "<<name<<" | "<<focus_history::statusLabel(rec.status,m.en)<<" | "<<elapsed(rec.durationMS)<<" | "<<displayBytes(rec.bytesFreed)<<"\r\n";
    }
    auto data=out.str();HANDLE h=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(h==INVALID_HANDLE_VALUE){engineStatus=tr("Escolha um novo ficheiro. Nenhum relatório existente foi substituído.","Choose a new file. No existing report was replaced.");return;}
    DWORD written=0;BOOL ok=WriteFile(h,data.data(),static_cast<DWORD>(data.size()),&written,nullptr);CloseHandle(h);
    engineStatus=ok&&written==data.size()?tr("Histórico guardado.","History saved."):tr("Falha de escrita do histórico.","History write failed.");
#endif
}

Element historyPanel(Ui& ui,const Palette& p){
    auto snap=history.snapshot();auto box=col().gap(S(13));
    box.child(label(tr("Histórico de manutenção","Maintenance history"),32,p.ink,760));
    box.child(label(tr("Registos locais: ferramenta, resultado, duração e bytes lógicos eliminados quando medidos. Os relatórios detalhados ficam apenas onde os exportares.","Local records: tool, outcome, duration and measured logical bytes removed. Detailed reports stay only where you export them."),17,p.dim));
    std::int64_t total=0;int measured=0;for(const auto&r:snap.records)if(r.bytesFreed>=0&&r.bytesFreed<=INT64_MAX-total){total+=r.bytesFreed;++measured;}
    auto stats=panel(p).gap(S(8));stats.child(label(std::to_string(snap.records.size())+tr(" registos locais"," local records"),23,p.ink,750));
    stats.child(label(measured?tr("Total lógico registado: ","Recorded logical total: ")+displayBytes(total):tr("Sem bytes de limpeza medidos.","No measured cleanup bytes."),17,p.accent,700));
    box.child(stats); box.child(chip(ui,p,"history-export",tr("Exportar histórico","Export history"),actionIcon(7),exportHistory).w(L(190)));if(!engineStatus.empty())box.child(label(engineStatus,15,p.dim));
    if(snap.records.empty())box.child(statusNote(p,tr("Ainda sem histórico","No history yet"),tr("As operações concluídas aparecerão aqui.","Completed operations will appear here.")));
    else {
        const int per=12;int pages=std::max(1,(int(snap.records.size())+per-1)/per);m.historyPage=std::clamp(m.historyPage,0,pages-1);
        auto list=panel(p).gap(S(9));
        for(int i=m.historyPage*per;i<std::min(int(snap.records.size()),(m.historyPage+1)*per);++i){
            auto r=snap.records[i];std::string name="SpeedDisc";for(auto& t:tools)if(t.id==r.tool)name=title(t);
            auto line=row().gap(S(12)).items_center().p(S(12)).rounded(S(11)).bg(i%2?p.card:p.soft);
            line.child(icon(actionIcon(4),iconColor(),24)).child(col().grow().min_w(L(0)).gap(S(4)).child(label(name,18,p.ink,730)).child(label(focus_history::displayTime(r.timestamp),14,p.dim)));
            line.child(col().w(L(150)).gap(S(3)).child(label(focus_history::statusLabel(r.status,m.en),15,p.accent,650)).child(label(elapsed(r.durationMS),14,p.dim)));
            line.child(label(displayBytes(r.bytesFreed),16,p.ink,650).w(L(115)));list.child(line);
        }
        if(pages>1)list.child(pageControls(ui,p,"history-pages",m.historyPage,pages));box.child(list);
    }
    return box;
}
std::string categoryName(std::string cat){if(m.en)return cat; if(cat=="Documents")return "Documentos";if(cat=="Images")return "Imagens";if(cat=="Video")return "Vídeo";if(cat=="Audio")return "Áudio";if(cat=="Archives")return "Arquivos";if(cat=="Programs")return "Programas";if(cat=="Other")return "Outros";return cat;}
Element storagePanel(Ui& ui,const Palette& p){
    auto c=col().gap(S(13));
    c.child(label(tr("Analise uma pasta escolhida. Categorias e duplicados exactos, sem apagar ficheiros. As leituras são limitadas e podem ser parciais.","Analyze a chosen folder. Categories and exact duplicates, with no deletion. Reads are bounded and may be partial."),17,p.dim));
    auto sel=panel(p).gap(S(9));sel.child(label(selectedFolder.empty()?tr("Nenhuma pasta seleccionada","No folder selected"):utf8(selectedFolder),17,p.ink,650));
    if(!workerState.busy){
        auto choose=row().items_center().gap(S(10)).child(chip(ui,p,"choose-folder",tr("Escolher e analisar","Choose and scan"),actionIcon(7),chooseScanFolder,true).w(L(228)));
        if(!selectedFolder.empty()&&workerState.ready)choose.child(chip(ui,p,"scan-folder",tr("Repetir análise","Scan again"),actionIcon(4),scanFolder).w(L(188)));
        sel.child(choose);
    }
    if(!workerState.ready)sel.child(label(tr("A preparar motor local…","Preparing local engine…"),15,p.dim));
    if(!engineStatus.empty())sel.child(label(engineStatus,15,p.gold));if(!workerState.errorMessage.empty())sel.child(label(workerState.errorMessage,15,p.gold));
    c.child(sel);
    if((m.offscreen||progressOwner==-1)&&(workerState.busy||(!workerState.progressLog.empty()&&workerState.lastEvent=="storage")))c.child(progressPanel(ui,p));
    auto& r=workerState.storageResult;
    if(r.available){
        auto stats=panel(p).gap(S(8));stats.child(label(r.root,18,p.ink,700)).child(label(std::to_string(r.scannedFiles)+tr(" ficheiros · "," files · ")+displayBytes(r.scannedBytes)+tr(" analisados · "," analyzed · ")+std::to_string(r.skipped)+tr(" ignorados"," skipped"),16,p.dim));
        if(r.partial)stats.child(label(tr("Análise parcial: ","Partial scan: ")+r.reason,15,p.gold,650));
        stats.child(label(tr("Distribuição por categoria","Distribution by category"),22,p.ink,750));
        for(auto& x:r.categories){
            float ratio=r.scannedBytes>0?std::clamp(float(double(x.bytes)/double(r.scannedBytes)*100),0.f,100.f):0;
            stats.child(row().items_center().gap(S(10)).child(label(categoryName(x.name),15,p.ink,650).w(L(150))).child(div().grow().h(L(11)).rounded(S(5)).bg(p.soft).child(div().w(pct(ratio)).h(L(11)).rounded(S(5)).bg(p.accent))).child(label(displayBytes(x.bytes),15,p.dim,650).w(L(110))));
        }c.child(stats);
        auto largest=panel(p).gap(S(9));largest.child(label(tr("Maiores ficheiros","Largest files"),22,p.ink,750));
        if(r.largest.empty())largest.child(label(tr("Sem ficheiros neste resultado.","No files in this result."),15,p.dim));
        for(size_t i=0;i<r.largest.size();++i){auto item=r.largest[i];largest.child(row().items_center().gap(S(8)).p(S(7)).child(label(item.path,14,p.dim).grow().min_w(L(0))).child(label(displayBytes(item.bytes),15,p.ink,650).w(L(100))).child(chip(ui,p,"large-open-"+std::to_string(i),tr("Pasta","Folder"),actionIcon(0),[p=item.path]{openFolderFromPath(p);}).w(L(98))));}c.child(largest);
        auto dup=panel(p).gap(S(10));dup.child(label(tr("Duplicados verificados","Verified duplicates"),22,p.ink,750));
        dup.child(label(std::to_string(r.duplicateGroups)+tr(" grupos encontrados · "," groups found · ")+displayBytes(r.hashedBytes)+tr(" submetidos a hash. Rever os ficheiros; não são apagados."," hashed. Review the files; they are not deleted."),16,p.dim));
        if(r.duplicates.empty())dup.child(label(tr("Nenhum grupo confirmado dentro dos limites desta análise.","No groups confirmed within this scan's limits."),15,p.dim));
        for(size_t i=0;i<r.duplicates.size();++i){auto group=r.duplicates[i];auto g=col().p(S(11)).gap(S(7)).rounded(S(10)).bg(p.soft);g.child(label(displayBytes(group.bytes)+tr(" por ficheiro"," per file"),17,p.accent,700));for(size_t j=0;j<group.files.size();++j){auto path=group.files[j];g.child(row().items_center().gap(S(8)).child(label(path,14,p.ink).grow().min_w(L(0))).child(chip(ui,p,"dup-open-"+std::to_string(i)+"-"+std::to_string(j),tr("Rever pasta","Review folder"),actionIcon(0),[path]{openFolderFromPath(path);}).w(L(138))));}dup.child(g);}c.child(dup);
    }
    return c;
}
Element hardwarePanel(Ui& ui,const Palette& p){
    auto c=col().gap(S(13));
    c.child(label(tr("Consulta de memória, bateria e capacidade da unidade de sistema. Não substitui um teste físico do disco.","Memory, battery and system drive capacity. Does not replace a physical disk test."),17,p.dim));
    if(workerState.ready&&!workerState.busy)c.child(chip(ui,p,"hardware-check",tr("Actualizar","Refresh"),actionIcon(9),checkHardware,true).w(L(200)));
    if(!workerState.ready)c.child(label(tr("A preparar motor local…","Preparing engine…"),15,p.dim));
    auto& r=workerState.hardwareResult;
    if(r.available){
        c.child(statusNote(p,tr("Memória","Memory"),r.memoryKnown?displayBytes(r.memoryAvailable)+tr(" disponíveis de "," available of ")+displayBytes(r.memoryTotal)+" · "+std::to_string(r.memoryLoad)+"%":tr("Não verificado.","Not verified.")));
        c.child(statusNote(p,tr("Disco do sistema","System drive"),r.diskKnown?r.diskRoot+" · "+displayBytes(r.diskFree)+tr(" livres de "," free of ")+displayBytes(r.diskTotal):tr("Capacidade indisponível.","Capacity unavailable.")));
        c.child(statusNote(p,tr("Estado SMART / físico","SMART / physical health"),tr("Não medido. Espaço livre não prova saúde física.","Not measured. Free space does not establish physical health.")));
        c.child(statusNote(p,tr("Bateria","Battery"),!r.batteryKnown?tr("Estado indisponível.","Unavailable."):!r.batteryPresent?tr("Nenhuma bateria detectada.","No battery detected."):r.batteryPercent>=0?std::to_string(r.batteryPercent)+"% · "+(r.batteryCharging?tr("A carregar","Charging"):tr("Não está a carregar","Not charging")):tr("Percentagem indisponível.","Percentage unavailable.")));
    }
    if(!workerState.errorMessage.empty())c.child(label(workerState.errorMessage,15,p.gold));
    c.child(chip(ui,p,"hw-troubleshoot",tr("Diagnosticar","Troubleshoot"),actionIcon(10),runTroubleshoot).w(L(170)));
    return c;
}
Element recoveryPanel(Ui& ui,const Palette& p){
    auto c=col().gap(S(13));c.child(label(tr("Centro de recuperação","Recovery center"),32,p.ink,760));
    c.child(statusNote(p,tr("Antes de uma intervenção","Before maintenance"),tr("Comece pelo diagnóstico. Se o Windows permitir, crie um ponto de restauro antes de operações importantes. O ponto de restauro não é uma cópia completa dos ficheiros pessoais.","Start with inspection. If Windows allows it, create a restore point before major maintenance. A restore point is not a backup of personal files.")));
    c.child(row().gap(S(10)).child(chip(ui,p,"recovery-check",tr("Consultar sistema","Inspect system"),actionIcon(10),[]{openTool(3,m.en,m.light);}).w(L(196))).child(chip(ui,p,"recovery-restore",tr("Criar ponto de restauro","Create restore point"),actionIcon(3),[]{openTool(13,m.en,m.light);},true).w(L(236))));
    c.child(statusNote(p,tr("Limites do restauro","Restore limitations"),tr("A Protecção do Sistema pode estar desactivada ou o Windows pode recusar. O resultado real será apresentado; nenhuma recuperação ocorre automaticamente.","System Protection may be disabled or Windows may refuse. The actual result is shown; no recovery occurs automatically.")));
    return c;
}


Element editBox(Ui& ui,const Palette& p,const std::string& key,const std::string& initial,float width,std::function<void(const std::string&)> update){
    auto e=text(initial).key(key).editable(true).focusable(true).edit_mirror_text(true)
        .text_size(S(18)).text_color(p.ink).bg(p.bg).rounded(S(9)).border(S(1),p.line)
        .p(S(11)).h(L(48)).min_w(L(0));
    if(width>0)e.w(L(width));else e.grow();
    e.on_text_change([update,&ui](const std::string& s){update(s);ui.request_repaint();});
    return e;
}
Element zoomPanel(Ui& ui,const Palette& p){
    auto box=panel(p).gap(S(12));
    box.child(label(tr("Escala da interface","Interface scale"),22,p.ink,740));
    box.child(label(tr("Escreve a percentagem ou usa Ctrl + e Ctrl −. Ctrl 0 repõe 100%.","Enter a percentage or use Ctrl + and Ctrl −. Ctrl 0 resets to 100%."),16,p.dim));
    auto bar=row().gap(S(8)).items_center();
    auto step=[&](int delta){
        auto btn=row().size(L(50),L(48)).bg(p.soft).rounded(S(9)).items_center().justify_center();
        btn.child(label(delta>0?"+":"−",25,p.accent,700));
        activate(btn,ui,delta>0?"zoom-in":"zoom-out",[delta]{setPercent(scalePercent()+delta);});
        return btn;
    };
    bar.child(step(-5));
    auto input=editBox(ui,p,"zoom-percent",zoomDraft.empty()?std::to_string(scalePercent()):zoomDraft,83,[](auto& s){zoomDraft=s;zoomError.clear();});
    input.on_key([&ui](int k,int down,int){if(down==1&&(k==257||k==335)){applyZoomDraft();ui.request_repaint();return true;}return false;});
    bar.child(input).child(label("%",18,p.dim,700)).child(step(5));
    bar.child(chip(ui,p,"zoom-apply",tr("Aplicar","Apply"),actionIcon(0),applyZoomDraft,true,48).w(L(128)));
    bar.child(chip(ui,p,"zoom-auto","Auto",actionIcon(12),[]{setPercent(0);},false,48).w(L(112)));
    box.child(bar);
    box.child(label(!zoomError.empty()?zoomError:(m.zoomMode?tr("Manual · ","Manual · "):"Auto · ")+std::to_string(scalePercent())+"%",16,zoomError.empty()?p.accent:p.gold,650));
    return box;
}

constexpr const char* terminalIcon="<path d=\"M3 4h18v16H3zM7 9l3 3-3 3m6 0h4\"/>";
#include "cmd_copy.hpp"
std::string lowerCmd(std::string s){
    for(char& c:s)if(c>='A'&&c<='Z')c+=32;
    return s;
}
Element commandPanel(Ui& ui,const Palette& p,float width){
    auto page=col().w(L(width)).gap(S(14)).shrink(0);
    auto search=row().items_center().gap(S(12));
    search.child(label(tr("Pesquisar","Search"),17,p.ink,680));
    search.child(editBox(ui,p,"cmd-filter-"+std::to_string(queryEpoch),cmdQuery,0,[](const auto& s){cmdQuery=s;copiedCmd=-1;copyError=false;}));
    search.child(chip(ui,p,"clear-filter",tr("Limpar","Clear"),actionIcon(4),[]{cmdQuery.clear();cmdGroup=0;++queryEpoch;copiedCmd=-1;copyError=false;}).w(L(116)));
    page.child(search);
    const int per=width>1340?8:width>=690?4:2;
    for(int i=0;i<8;i+=per){
        auto tabs=row().gap(S(7));
        for(int g=i;g<i+per;++g){
            auto tab=row().w(L((width-7*(per-1))/per)).h(L(42)).items_center().justify_center().rounded(S(9)).bg(g==cmdGroup?p.accent:p.card).border(S(1),g==cmdGroup?p.accent:p.line);
            tab.child(label(cmdGroups[g][m.en],16,g==cmdGroup?p.accentInk:p.ink,650));
            activate(tab,ui,"group-"+std::to_string(g),[g]{cmdGroup=g;copiedCmd=-1;copyError=false;});
            tabs.child(tab);
        }
        page.child(tabs);
    }
    std::vector<int> ids;
    auto query=lowerCmd(cmdQuery);
    for(int i=0;i<int(std::size(cmdList));++i){
        auto& c=cmdList[i];
        if(cmdGroup&&cmdGroup!=c.category)continue;
        if(!query.empty()&&lowerCmd(std::string(c.cmd)+" "+c.pt+" "+c.en).find(query)==std::string::npos)continue;
        ids.push_back(i);
    }
    page.child(label(std::to_string(ids.size())+tr(" de 68  ·  Clica no comando para copiar. A aplicação não o executa."," of 68  ·  Click a command to copy it. The app never runs it."),16,p.dim,600));
    if(ids.empty())page.child(label(tr("Experimenta outro termo ou escolhe Todos.","Try another search or choose All."),18,p.ink));
    int cols=width>1180?2:1;
    for(size_t n=0;n<ids.size();n+=cols){
        auto line=row().gap(S(14)).shrink(0);
        for(size_t k=n;k<std::min(n+cols,ids.size());++k){
            int id=ids[k];auto& c=cmdList[id];bool chosen=copiedCmd==id;
            auto tile=panel(p).w(L((width-(cols-1)*14)/cols)).gap(S(9)).p(S(17));
            auto top=row().items_center().gap(S(10));
            top.child(icon(terminalIcon,iconColor(),24));
            top.child(label(c.cmd,18,p.ink,730).grow().min_w(L(0)));
            top.child(label(chosen?(copyError?tr("Tentar de novo","Retry"):tr("Copiado","Copied")):tr("Copiar","Copy"),16,chosen&&copyError?p.gold:p.accent,720));
            tile.child(top);
            tile.child(label(m.en?c.en:c.pt,16,p.dim));
            if(c.caution)tile.child(label(tr("Atenção · Pode alterar o sistema ou os dados.","Caution · May change system settings or data."),15,p.gold,630));
            activate(tile,ui,"cmd-"+std::to_string(id),[id]{copiedCmd=id;copyError=!copyCommand(id);});
            if(chosen)tile.border(S(2),copyError?p.gold:p.accent);
            line.child(tile);
        }
        page.child(line);
    }
    return page;
}

Element view(Ui& ui) {
    if(!initUI&&!m.offscreen){initUI=true;ui.schedule_after(.05f,[&ui]{
#ifdef _WIN32
    installGuard(ui); // native, on UI thread, exactly once
#else
    if(!ui.window_is_maximized())ui.window_maximize();
#endif
    });}
    if(!m.offscreen&&(m.category==7||m.category==9||m.category==10)&&!worker.snapshot().connected&&!worker.snapshot().outcomeUnknown&&!readyRequested){readyRequested=true;ensureWorker();}
    syncWorker(ui);
    zoomFactor=chooseScale(ui.width(),ui.height(),m.zoomMode);
    const float logicalW=std::max(680.f,ui.width()/zoomFactor),logicalH=ui.height()/zoomFactor;
    const auto p=palette();bool stacked=logicalW<1080;bool wide=logicalW>=1250;bool shortWindow=logicalH<780;
    const char* pt[]={"Início","Pacotes","Limpeza","Diagnóstico","Avançado","Definições","Sobre"};
    const char* en[]={"Home","Packages","Cleanup","Diagnostics","Advanced","Settings","About"};
    const bool fullRail=logicalW>=1110;
    const float railW=fullRail?202:78;
    auto root=row().size_full().bg(p.bg);
    auto rail=col().min_h(L(0)).scroll_enabled(true).scroll_key("navigation").w(L(railW)).shrink(0).bg(p.side).gap(S(6)).p(S(10)).items_center();
    rail.child(div().h(L(4)));
    auto logo=row().items_center().gap(S(8)).w(L(railW-20)).justify_center().child(brand(p,40));
    if(fullRail)logo.child(label("SpeedDisc",21,rgb(0xf6fffa),760));
    rail.child(logo).child(div().h(L(11)));
    auto destination=[&](int i,const char* caption,const char* glyph){
        const bool on=m.category==i;
        auto entry=row().size(L(railW-20),L(46)).shrink(0).rounded(S(9)).items_center().gap(S(9)).bg(on?rgb(0x2f6455):p.side);
        if(fullRail)entry.p(S(10));else entry.justify_center();
        entry.child(icon(glyph,on?"#abf3c7":"#d1e6df",22));
        if(fullRail)entry.child(label(caption,16,on?rgb(0xffffff):rgb(0xd1e6df),on?730:530));
        activate(entry,ui,"page-"+std::to_string(i),[i]{if(i<=4)selectCategory(i);else goPage(i);});
        rail.child(entry);
    };
    for(int i=0;i<=4;i++)destination(i,tr(pt[i],en[i]),navIcon(i));
    destination(12,tr("Comandos","Commands"),terminalIcon);
    rail.child(div().h(L(1)).w(L(railW-36)).bg(rgb(0x35554d)));
    destination(9,tr("Armazenamento","Storage"),actionIcon(7));
    destination(10,tr("Equipamento","Hardware"),actionIcon(9));
    destination(8,tr("Histórico","History"),actionIcon(4));
    destination(11,tr("Recuperação","Recovery"),actionIcon(3));
    if(logicalH>755)rail.child(spacer());
    destination(5,tr(pt[5],en[5]),actionIcon(5));
    destination(6,tr(pt[6],en[6]),actionIcon(2));
    root.child(rail);
    const float margin=stacked?16:22;
    const float workWidth=logicalW-railW-2*margin;
    ScrollOptions scroll;scroll.enabled=true;scroll.axis=ScrollAxis::Both;scroll.reserve_space=false;scroll.width=6;scroll.hover_width=10;
    auto viewport=col().grow().min_w(L(0)).min_h(L(0)).scroll_options(scroll).scroll_key("page-scroll-"+std::to_string(m.category)+"-"+std::to_string(m.selected));
    auto main=col().w(L(logicalW-railW)).shrink(0).p(S(margin)).gap(S(shortWindow?12:18));
    auto hero=row().items_center().gap(S(9));
    const char* extraName=m.category==12?tr("Comandos CMD","CMD commands"):m.category==7?tr("Manutenção","Maintenance"):m.category==8?tr("Histórico","History"):m.category==9?tr("Armazenamento","Storage"):m.category==10?tr("Equipamento","Hardware"):tr("Recuperação","Recovery");
    hero.child(label(m.category==0?tr("Visão geral","Overview"):m.category<=6?tr(pt[m.category],en[m.category]):extraName,27,p.ink,780).grow().min_w(L(0)));
    hero.child(chip(ui,p,"hero-language",m.en?"PT":"EN",actionIcon(7),[]{m.en=!m.en;applyPreferences();},false,38).w(L(74)));
    hero.child(chip(ui,p,"hero-theme",m.light?tr("Escuro","Dark"):tr("Claro","Light"),actionIcon(8),[]{m.light=!m.light;applyPreferences();},false,38).w(L(111)));
    if(!fullRail)hero.child(chip(ui,p,"hero-home",tr("Início","Home"),navIcon(0),[]{selectCategory(0);},false,38).w(L(104)));
    main.child(hero);
    if(m.category==12){main.child(commandPanel(ui,p,workWidth));viewport.child(main);root.child(viewport);return root;}

    if(m.adminSession)main.child(label(tr("Sessão de administrador · apenas as operações confirmadas podem alterar o Windows.","Administrator session · only explicitly confirmed operations may modify Windows."),15,p.gold,700));
    if(m.category==7){main.child(workbench(ui,p));viewport.child(main);root.child(viewport);return root;}
    if(m.category==8){main.child(historyPanel(ui,p));viewport.child(main);root.child(viewport);return root;}
    if(m.category==9){main.child(storagePanel(ui,p));viewport.child(main);root.child(viewport);return root;}
    if(m.category==10){main.child(hardwarePanel(ui,p));viewport.child(main);root.child(viewport);return root;}
    if(m.category==11){main.child(recoveryPanel(ui,p));viewport.child(main);root.child(viewport);return root;}
    if(m.category==5){
main.child(label(tr("Personaliza o SpeedDisc e controla o que pode fazer em segundo plano.","Customize SpeedDisc and control background activity."),17,p.dim));
        main.child(settingRow(ui,p,tr("Tema visual","Appearance"),tr("Escolhe o tema claro ou escuro.","Choose light or dark theme."),"set-theme",m.light?tr("Claro","Light"):tr("Escuro","Dark"),actionIcon(8),[]{m.light=!m.light;applyPreferences();}));
        main.child(settingRow(ui,p,tr("Idioma","Language"),tr("Português e inglês para a interface.","Portuguese and English interface."),"set-lang",m.en?"English":"Português",actionIcon(7),[]{m.en=!m.en;applyPreferences();}));
        main.child(zoomPanel(ui,p));

        main.child(settingRow(ui,p,tr("Monitorização local","Local monitoring"),tr("A cada 90 s enquanto a aplicação está aberta, mesmo minimizada. Sem reparações automáticas.","Every 90s while the app is open, even minimized. No automatic repairs."),"set-monitor",m.monitor?tr("Activa","On"):tr("Desactivada","Off"),actionIcon(11),[]{m.monitor=!m.monitor;applyPreferences();},m.monitor));
        main.child(settingRow(ui,p,tr("Verificar actualizações automaticamente","Automatic update checks"),tr("Consulta o GitHub oficial de 12 em 12 horas durante a sessão; só descarrega com confirmação.","Checks official GitHub every 12 hours during the session; downloads only with confirmation."),"set-update",m.autoUpdates?tr("Activo","On"):tr("Desactivo","Off"),actionIcon(4),[]{m.autoUpdates=!m.autoUpdates;applyPreferences();},m.autoUpdates));
        auto sh=history.snapshot();
        main.child(settingRow(ui,p,tr("Diagnóstico programado","Scheduled inspection"),tr("Lembrete e leitura local diária ou semanal enquanto o SpeedDisc estiver aberto; não executa reparações.","Daily or weekly local inspection/reminder while SpeedDisc is open; never repairs."),"set-schedule",sh.schedule==1?tr("Diário","Daily"):sh.schedule==2?tr("Semanal","Weekly"):tr("Desligado","Off"),actionIcon(11),[]{auto snap=history.snapshot();if(!history.setSchedule((snap.schedule+1)%3,focus_history::now()))engineStatus=tr("Não foi possível guardar o agendamento.","Could not save schedule.");schedulerWake.notify_all();},sh.schedule!=0));
        if(sh.schedule&&sh.nextDue>0)main.child(label(tr("Próxima leitura: ","Next inspection: ")+focus_history::displayTime(sh.nextDue),15,p.dim));
        main.child(row().items_center().gap(S(10)).child(chip(ui,p,"check-update",tr("Procurar actualizações","Check updates"),actionIcon(4),manualUpdate,true).w(L(230))).child(label(updStatus,15,p.dim)));
        if(!engineStatus.empty())main.child(label(engineStatus,14,p.gold));main.child(label(tr("A aplicação não arranca com o Windows nem executa reparações por si.","The app does not start with Windows or perform repairs on its own."),14,p.dim));
        viewport.child(main);root.child(viewport);return root;
    }
    if(m.category==6){

        auto about=panel(p).gap(S(16)).p(S(24));
        about.child(row().items_center().gap(S(18)).child(col().grow().min_w(L(0)).gap(S(5)).child(label("SpeedDisc",30,p.ink,800)).child(label("0.3.3",16,p.dim,650)).child(label(tr("Desenvolvido por DanielPro","Developed by DanielPro"),19,p.accent,730))));
        about.child(label(tr("Ferramentas de manutenção e diagnóstico do Windows. Consulta primeiro, escolhe a solução e confirma as alterações.","Windows maintenance and diagnostic tools. Inspect first, choose the solution, and confirm changes."),18,p.ink));
        about.child(row().gap(S(12)).child(chip(ui,p,"portfolio",tr("Portefólio DanielPro","DanielPro portfolio"),actionIcon(0),openPortfolio,true).w(L(218))).child(chip(ui,p,"about-update",tr("Actualizar","Update"),actionIcon(4),manualUpdate).w(L(150))));
        about.child(label("danielpro.dev",15,p.dim));about.child(label(tr("A versão e os avisos de licença estão incluídos nos ficheiros da aplicação.","Version and license notices are included in the application files."),15,p.dim));
        if(!updStatus.empty())about.child(label(updStatus,15,p.dim));
        main.child(about);viewport.child(main);root.child(viewport);return root;
    }
    auto workspace=col().w(L(workWidth)).shrink(0).min_w(L(0)).gap(S(shortWindow?10:15));
    if(m.category==0){
        const bool single=workWidth<760;
        const float gap=16, scanWidth=single?workWidth:workWidth*.51f;
        auto top=(single?col():row()).gap(S(gap));
        auto scan=col().min_h(L(single?218:248)).w(L(scanWidth)).rounded(S(15)).bg_gradient(rgb(0x0b5449),rgb(0x10705a),12).p(S(21)).gap(S(10));
        auto badge=row().items_center().gap(S(8)).child(icon(actionIcon(10),"#a3ffdc",24)).child(label(tr("ANÁLISE RÁPIDA","QUICK SCAN"),14,rgb(0xb7f4d7),730));
        scan.child(badge);
        scan.child(label(tr("Quanto espaço posso libertar?","How much space could I free?"),workWidth<850?26:30,rgb(0xffffff),760));
        scan.child(label(tr("Verifica ficheiros temporários e caches sem apagar nada.","Check temporary files and caches without deleting anything."),16,rgb(0xd6f3e6)));
        scan.child(spacer());
        auto start=row().items_center().justify_center().gap(S(12)).rounded(S(10)).size(L(212),L(49)).bg(rgb(0xc0f6d6));
        start.child(label(tr("Analisar agora","Scan now"),16,rgb(0x0a4338),750)).child(icon(actionIcon(0),"#0a4338",21));
        activate(start,ui,"scan-now",[]{openTool(1,m.en,m.light);});
        scan.child(start);top.child(scan);
        auto summary=panel(p).w(L(single?workWidth:workWidth-scanWidth-gap)).p(S(21)).gap(S(11));
        summary.child(row().items_center().justify_between().child(label(tr("Este computador","This PC"),19,p.ink,730)).child(chip(ui,p,"refresh",tr("Actualizar","Refresh"),actionIcon(4),measure,false,36).w(L(130))));
        auto meter=[&](const char* caption,bool ok,double free,double total){
            auto line=row().items_center().justify_between().gap(S(6));
            line.child(label(caption,15,p.dim,550)).child(label(ok?gib(free)+" / "+gib(total):tr("Sem leitura","Unavailable"),15,p.ink,680));
            summary.child(line);
            if(ok&&total>0)summary.child(div().h(L(11)).rounded(S(4)).bg(p.line).child(div().w(pct(float(std::clamp(free/total,0.,1.)*100))).h(L(8)).rounded(S(4)).bg(free/total<.1?p.gold:p.accent)));
        };
        meter(tr("Disco livre","Free disk"),m.diskOK,m.diskFree,m.diskTotal);
        meter(tr("RAM livre","Free RAM"),m.ramOK,m.ramFree,m.ramTotal);
        summary.child(spacer());
        summary.child(row().items_center().gap(S(8)).child(icon(actionIcon(11),iconColor(),18)).child(label(m.monitor?tr("Monitorização activa","Monitoring on"):tr("Monitorização desligada","Monitoring off"),14,p.dim)));
        top.child(summary);workspace.child(top);
        auto quick=row().gap(S(9));
        const float qw=single?(workWidth-9)/2:(workWidth-27)/4;
        quick.child(chip(ui,p,"troubleshoot",tr("Diagnosticar","Diagnose"),actionIcon(10),runTroubleshoot,false,47).w(L(qw)));
        quick.child(chip(ui,p,"home-storage",tr("Analisar pasta","Scan folder"),actionIcon(7),[]{if(!busy()){goPage(9);chooseScanFolder();}},false,47).w(L(qw)));
        if(single){workspace.child(quick);quick=row().gap(S(9));}
        quick.child(chip(ui,p,"home-startup",tr("Arranque","Startup"),actionIcon(5),[]{openTool(14,m.en,m.light);},false,47).w(L(qw)));
        quick.child(chip(ui,p,"home-health",tr("Equipamento","Hardware"),actionIcon(9),[]{goPage(10);},false,47).w(L(qw)));
        workspace.child(quick);

        auto latest=scanned?manualFindings:monitor.latest();
        if(!scanned){std::lock_guard<std::mutex> guard(scheduledMutex);if(!scheduledFindings.empty())latest=scheduledFindings;} if(!scanned)latest.erase(std::remove_if(latest.begin(),latest.end(),[](const focus_health::Finding& f){return f.severity!=1&&f.severity!=2;}),latest.end());
        if(!latest.empty()){
            workspace.child(label(scanned?tr("Resultados do diagnóstico","Troubleshoot results"):tr("Última monitorização","Latest monitoring"),23,p.ink,750));
            float width=(workWidth-10.0f)/2;
            for(size_t i=0;i<latest.size();i+=2){
                auto resultRow=row().gap(S(10));resultRow.child(findingCard(ui,p,latest[i],(int)i,width));
                if(i+1<latest.size())resultRow.child(findingCard(ui,p,latest[i+1],(int)i+1,width));
                workspace.child(resultRow);
            }
        }
    }
    auto rowTitle=row().items_center().gap(S(10)).justify_between();
    if(m.category==0)rowTitle.child(label(tr("Pacotes de manutenção","Maintenance packages"),21,p.ink,730));
    rowTitle.child(label(m.category==4?tr("As reparações pedem confirmação antes de executar.","Confirm each repair before running it."):tr("A análise não altera ficheiros.","Start with a read-only scan."),15,p.dim));
    workspace.child(rowTitle);
    std::vector<const Tool*> shown;for(auto &t:tools)if((m.category==0&&t.category==1)||t.category==m.category)shown.push_back(&t);
    const int columns=std::min(int(shown.size()),workWidth>=1160?4:workWidth>=900&&shown.size()>4?3:workWidth>=600?2:1);
    const float cardWidth=(workWidth-12.0f*(columns-1))/columns;
    for(size_t i=0;i<shown.size();i+=columns){
        auto cards=row().gap(S(12));
        size_t count=std::min(size_t(columns),shown.size()-i);
        for(size_t j=0;j<count;j++)cards.child(selectCard(ui,p,*shown[i+j],m.category==0?198:218,cardWidth));
        workspace.child(cards);
    }
    if(m.category==3||m.category==0){
        auto extra=panel(p).gap(S(10)).p(S(18));
        extra.child(row().items_center().gap(S(10)).child(icon(terminalIcon,iconColor(),27)).child(label(tr("Biblioteca CMD","CMD library"),21,p.ink,730)));
        extra.child(label(tr("Pesquisa 68 comandos do Windows por nome ou função. Clica para copiar.","Search 68 Windows commands by name or purpose. Click to copy."),17,p.dim));
        extra.child(chip(ui,p,"browse-cmd",tr("Ver comandos","Browse commands"),actionIcon(0),[]{goPage(12);},false,46).w(L(238)));
        workspace.child(extra);
    }
    if(!engineStatus.empty())workspace.child(label(engineStatus,15,p.gold));
    main.child(workspace);viewport.child(main);root.child(viewport);return root;

}
void initAssets(const char* argv0) {
#ifdef _WIN32
    std::array<wchar_t,32768> buf{};auto n=GetModuleFileNameW(nullptr,buf.data(),static_cast<DWORD>(buf.size()));
    if(n&&n<buf.size())assetDir=std::filesystem::path(buf.data()).parent_path();
#else
    assetDir=std::filesystem::absolute(argv0).parent_path();
#endif
    std::error_code ec;auto path=assetDir/"speeddisc-logo.png";
    if(std::filesystem::is_regular_file(path,ec)){auto u=path.u8string();logoPath.assign(u.begin(),u.end());}
}
}
int main(int argc,char**argv){
    initAssets(argv[0]);
    if(argc>1&&std::strcmp(argv[1],"--catalog-check")==0){
        if(std::size(tools)!=19||tools[2].id!=3)return 1;
        for(auto&t:tools)if(t.id<1||t.id>19||!*t.pt||!*t.en||!*t.pt_detail||!*t.en_detail)return 2;
        std::puts("19 catalogue entries; explicit review and in-app operation engine.");return 0;
    }
    if(argc>2&&std::strcmp(argv[1],"--render")==0){
        int w=argc>3?std::atoi(argv[3]):1280,h=argc>4?std::atoi(argv[4]):800;
        if(w<850||w>3840||h<620||h>2160)return 7;
        if(argc>5)m.light=std::strcmp(argv[5],"light")==0;
        if(argc>6)m.en=std::strcmp(argv[6],"en")==0;
        if(argc>7)m.zoomMode=std::clamp(std::atoi(argv[7]),0,maxPercent);
        if(argc>8)m.category=std::clamp(std::atoi(argv[8]),0,12);
        if(argc>9)m.selected=std::clamp(std::atoi(argv[9]),1,19);
        m.qa=true;m.offscreen=true;history.setPersistence(false);
        if(m.category==0){m.diskOK=m.ramOK=true;m.diskTotal=475.4;m.diskFree=92.1;m.ramTotal=16;m.ramFree=6.3;}
        if(m.category==7&&argc>10){
            const std::string fixture=argv[10];
            if(fixture=="estimate"&&focus_launch::estimate(m.selected)){
                workerState.ready=workerState.connected=estimateShown=showResult=true;
                workerState.result={true,"1.3 GiB "+std::string(tr("identificados","found")),tr("Análise parcial","Partial scan"),m.en?"en":"pt","",1290,-1,{{tr("Temporários pessoais","Your temporary files"),"1.1 GiB"},{tr("Temporários do Windows","Windows temp"),tr("Leitura incompleta","Incomplete scan")},{"Windows Update","167 MiB"},{tr("Miniaturas e ícones","Thumbnails and icons"),"31.4 MiB"}}};
            }
            if(fixture=="progress"||fixture=="result"){
                workerState.connected=workerState.ready=true;
                workerState.busy=fixture=="progress";
                estimating=workerState.busy&&focus_launch::estimate(m.selected);
                workerState.progress={2,3,67,tr("A ler dados de demonstração","Reading demonstration data")};
                workerState.progressLog={{1,3,25,tr("Preparação da análise","Prepare inspection")},workerState.progress};
                if(fixture=="result"){
                    workerState.progress={3,3,100,tr("Análise terminada","Inspection finished")};workerState.progressLog.push_back(workerState.progress);showResult=true;
                    workerState.result={true,tr("Resultado de demonstração","Demonstration result"),tr("Concluído","Completed"),m.en?"en":"pt","",2350,-1,{{tr("Memória instalada","Installed memory"),"16 GiB"},{tr("Espaço disponível","Available disk space"),"86 GiB"},{tr("Observação","Observation"),tr("Dados fictícios para verificar o aspecto visual do relatório em diferentes tamanhos.","Fictitious data to check report layout at different screen sizes.")}},0};
                }
            }
        }
        auto e=Embedded::offscreen(m.light?Theme::light():Theme::dark(),view);if(!e)return 3;
        auto rgba=e->render(w,h);if(rgba.size()!=size_t(w)*size_t(h)*4)return 4;
        bool visible=false;for(size_t i=0;i<rgba.size();i+=4)if(rgba[i]||rgba[i+1]||rgba[i+2]){visible=true;break;}if(!visible){std::fputs("No rendered colour: GPU/headless path unavailable.\n",stderr);return 6;}
        std::ofstream f(argv[2],std::ios::binary);f<<"P6\n"<<w<<" "<<h<<"\n255\n";
        for(size_t i=0;i<rgba.size();i+=4)f.write(reinterpret_cast<const char*>(&rgba[i]),3);return f?0:5;
    }
    m.qa=argc>1&&(std::strcmp(argv[1],"--qa-ui")==0||std::strcmp(argv[1],"--qa-run")==0);
    m.adminSession=isElevated();
    if(!m.qa)loadPreferences();
    history.setPersistence(!m.qa);history.load();
    if(argc==3&&std::strcmp(argv[1],"--admin-session")==0){m.category=0;m.en=std::strcmp(argv[2],"en")==0;}
    if(argc>2&&(std::strcmp(argv[1],"--open-tool")==0||std::strcmp(argv[1],"--admin-focus")==0||std::strcmp(argv[1],"--qa-run")==0)){
        int id=std::atoi(argv[2]);if(id<1||id>19)return 9;
        m.category=7;m.selected=id;
        if(argc>3)m.en=std::strcmp(argv[3],"en")==0;
        if(m.adminSession&&std::strcmp(argv[1],"--admin-focus")==0){
            if(id==14)pendingReadOnly.request(14);
            if(id==19&&argc==5)winsock=std::strcmp(argv[4],"winsock")==0;
        }
        if(m.qa&&std::strcmp(argv[1],"--qa-run")==0&&(id==3||id==15||id==17))qaRun=id;
    }
    updateEnabled.store(m.autoUpdates&&!m.adminSession);updateEnglish.store(m.en);
    if(!m.qa){measure();if(!m.adminSession){if(m.monitor)monitor.start(m.en);scheduleUpdates();}}
#ifdef _WIN32
    SetCurrentProcessExplicitAppUserModelID(L"DanielPro.SpeedDisc.Focus");
    std::thread branding(setWindowBrand);
#endif
    WindowOptions w;w.title="SpeedDisc";w.width=1400;w.height=900;w.size_limits.min_width=850;w.size_limits.min_height=620;
    w.app.app_id="dev.danielpro.speeddisc.focus";w.app.wm_class="SpeedDiscFocus";w.app.desktop.name="SpeedDisc";w.app.install_user_desktop=false;
    std::ifstream ico(assetDir/"speeddisc.ico",std::ios::binary);if(ico)w.app.icon.ico.assign(std::istreambuf_iterator<char>(ico),{});
    int rc=App::run(w,m.light?Theme::light():Theme::dark(),view);
    ending.store(true);schedulerWake.notify_all();if(updateScheduler.joinable())updateScheduler.join();monitor.stop();
#ifdef _WIN32
    if(branding.joinable())branding.join();
    {std::lock_guard<std::mutex> guard(updateMutex);if(updaterHandle){CloseHandle(updaterHandle);updaterHandle=nullptr;}}
    worker.close_when_idle();
#endif
    return rc;
}
