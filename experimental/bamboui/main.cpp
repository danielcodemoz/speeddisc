// SpeedDisc Focus: BamboUI launcher and existing reviewed native tool windows.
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
#include "catalog.hpp"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <shobjidl.h>
#pragma comment(lib,"shell32.lib")
#pragma comment(lib,"user32.lib")
#pragma comment(lib,"advapi32.lib")
#endif
#include "health.hpp"
using namespace bamboo;
namespace {
struct Model {
    bool en=false, light=true, measured=false, simulated=false, monitor=true, autoUpdates=true, qa=false;
    int category=0, selected=3, zoomMode=0;
    double ramTotal=0, ramFree=0, diskTotal=0, diskFree=0;
    bool ramOK=false,diskOK=false;
} m;
float zoomFactor=1.0f;
float S(float logical){return logical*zoomFactor;}
Length L(float logical){return px(S(logical));}
float chooseScale(float width,float height,int mode){
    constexpr float choices[]={0.0f,1.0f,1.10f,1.20f,1.35f};
    float wanted=mode==0?std::clamp(std::min(width/1600.0f,height/820.0f),1.0f,1.35f):choices[std::clamp(mode,0,4)];
    return std::min(wanted,std::max(1.0f,width/850.0f));
}
std::filesystem::path assetDir;
std::string logoPath;
#ifdef _WIN32
HANDLE engineHandle=nullptr;
#endif
std::string engineStatus, updStatus;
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
    if(m.light) return {rgb(0xf5f1e9),rgb(0x10382d),rgb(0xfbF8f0),rgb(0xd9d0c1),rgb(0x142d24),rgb(0x505951),rgb(0x155640),rgb(0xe7eddb),rgb(0xffffff),rgb(0xc28b39),rgb(0xf5f1e9),rgb(0xede6d7)};
    return {rgb(0x151e1b),rgb(0x0e3025),rgb(0x202c25),rgb(0x3d4c41),rgb(0xf5f0e5),rgb(0xbbc7b8),rgb(0x9ed9b4),rgb(0x304739),rgb(0x10291d),rgb(0xeeb86b),rgb(0x151e1b),rgb(0x29372c)};
}
const char* tr(const char* pt,const char* en){return m.en?en:pt;}
std::string title(const Tool& t){return m.en?t.en:t.pt;}
std::string detail(const Tool& t){return m.en?t.en_detail:t.pt_detail;}
const Tool& selected(){for(auto &t:tools)if(t.id==m.selected)return t;return tools[2];}
Element label(std::string s,float size,Color c,float weight=400){return text(s).text_size(S(size)).text_color(c).font_weight(weight).text_wrap(TextWrap::Wrap);}
Element button(Ui& ui,std::string s,Color bg,Color fg,std::function<void()> action,float h=48) {
    Props p; p.set("value",s).set("size",double(S(17.0f))).set("radius",double(S(11.0f))).set("height",double(S(h))).set("border",false).set("padding_x",double(S(10.0f)));
    auto b=ui.components().create("button",ui,p).bg(bg).text_color(fg);
    b.on_click([action=std::move(action),&ui]{action();ui.request_repaint();}); return b;
}
Element panel(const Palette& p) {return col().bg(p.card).border(S(1),p.line).rounded(S(15)).p(S(20)).gap(S(12));}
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
    n=0;size=sizeof n;if(RegGetValueW(HKEY_CURRENT_USER,key,L"Zoom",RRF_RT_REG_DWORD,nullptr,&n,&size)==ERROR_SUCCESS&&n<=4)m.zoomMode=(int)n;
#endif
}
void savePreferences(){
#ifdef _WIN32
    if(m.qa)return;const wchar_t* key=L"Software\\DanielPro\\SpeedDiscFocus\\Preferences";
    auto write=[&](const wchar_t* name,DWORD d){RegSetKeyValueW(HKEY_CURRENT_USER,key,name,REG_DWORD,&d,sizeof d);};
    write(L"English",m.en);write(L"Light",m.light);write(L"Monitor",m.monitor);write(L"AutomaticUpdates",m.autoUpdates);write(L"Zoom",m.zoomMode);
#endif
}
void applyPreferences(){
    updateEnabled.store(m.autoUpdates);updateEnglish.store(m.en);
    if(!m.qa){monitor.set_language(m.en);if(m.monitor&&!monitor.enabled())monitor.start(m.en);else if(!m.monitor&&monitor.enabled())monitor.stop();}
    savePreferences();schedulerWake.notify_all();
}
bool launchUpdate(bool quiet,bool en){
#ifdef _WIN32
    std::lock_guard<std::mutex> guard(updateMutex);
    if(updaterHandle){if(WaitForSingleObject(updaterHandle,0)==WAIT_TIMEOUT)return false;CloseHandle(updaterHandle);updaterHandle=nullptr;}
    auto exe=assetDir/L"SpeedDisc-Focus-Update.exe";std::error_code ec;
    if(!std::filesystem::is_regular_file(exe,ec))return false;
    std::wstring args=L"\""+exe.wstring()+L"\" "+(quiet?L"--quiet":L"--check")+L" --version 0.2.0 --lang "+(en?L"en":L"pt");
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
        while(!ending.load()){
            if(!updateEnabled.load()){schedulerWake.wait(lock,[]{return ending.load()||updateEnabled.load();});due=std::chrono::steady_clock::now()+std::chrono::seconds(20);continue;}
            if(schedulerWake.wait_until(lock,due,[]{return ending.load()||!updateEnabled.load();}))continue;
            lock.unlock();launchUpdate(true,updateEnglish.load());lock.lock();due=std::chrono::steady_clock::now()+std::chrono::hours(12);
        }
    });
}
void manualUpdate(){updStatus=launchUpdate(false,m.en)?tr("Verificação aberta.","Update check opened."):tr("O actualizador já está aberto ou indisponível.","Updater already open or unavailable.");}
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
    wchar_t title[128]{};GetWindowTextW(hwnd,title,128);if(std::wstring(title).find(L"SpeedDisc | Focus")==std::wstring::npos)return TRUE;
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
// Only opens the existing reviewed operation window. No shell, privilege
// escalation or automatic execution.
bool openTool(int id,bool en,bool light){
    if(id<1||id>19)return false;
#ifdef _WIN32
    if(engineHandle){
        if(WaitForSingleObject(engineHandle,0)==WAIT_TIMEOUT){
            engineStatus=tr("A janela de ferramentas já está aberta.","The tool window is already open.");return false;
        }
        CloseHandle(engineHandle);engineHandle=nullptr;
    }
    const auto exe=assetDir/L"SpeedDisc-GUI.exe";
    std::error_code ec;
    if(!std::filesystem::is_regular_file(exe,ec)){
        engineStatus=tr("Motor indisponível. Reinstale o SpeedDisc.","Engine unavailable. Reinstall SpeedDisc.");return false;
    }
    std::wstring args=L"\""+exe.wstring()+L"\" --focus="+std::to_wstring(id)+(en?L" --lang=en":L" --lang=pt")+(light?L" --light":L"");
    STARTUPINFOW si{};si.cb=sizeof si;si.dwFlags=STARTF_USESHOWWINDOW;si.wShowWindow=SW_SHOWNORMAL;PROCESS_INFORMATION pi{};
    if(!CreateProcessW(exe.c_str(),args.data(),nullptr,nullptr,FALSE,0,nullptr,assetDir.c_str(),&si,&pi)){
        engineStatus=tr("Não foi possível abrir a ferramenta.","Could not open the tool.");return false;
    }
    CloseHandle(pi.hThread);engineHandle=pi.hProcess;
    engineStatus=tr("Ferramenta aberta. Confirme nessa janela.","Tool opened. Review it in that window.");return true;
#else
    engineStatus=tr("Motor disponível apenas no Windows.","Engine available on Windows only.");return false;
#endif
}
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
    if(!caption.empty())c.child(label(caption,15,primary?p.accentInk:p.ink,650));
    activate(c,ui,key,std::move(action));c.shadow_hover(ShadowLayer{0,S(2),S(5),0,p.line}).transition("box-shadow 150ms ease-out");return c;
}

const char* shortDescription(int id) {
    switch(id) {
      case 1:return tr("Temporários, cache e desempenho.","Temp files, cache and performance.");
      case 2:return tr("Limpeza, DISM e SFC.","Cleanup, DISM and SFC.");
      case 3:return tr("Consulta de recursos sem alterar nada.","Inspect resources without changes.");
      case 4:return tr("Manutenção alargada do Windows.","Extended Windows maintenance.");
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
      case 15:return tr("Consultar informação do sistema.","Inspect system information.");
      case 16:return tr("Componentes antigos do Windows.","Superseded Windows components.");
      case 17:return tr("Listagem dos ficheiros maiores.","List largest files.");
      case 18:return tr("Caches de Chrome, Edge e Firefox.","Chrome, Edge and Firefox caches.");
      default:return tr("Cache DNS e opção Winsock.","DNS cache and Winsock option.");
    }
}
void selectCategory(int cat){
    m.category=cat;m.simulated=false;engineStatus.clear();
    if(cat==0){m.selected=3;return;}
    for(auto &t:tools)if(t.category==cat){m.selected=t.id;return;}
}
Element selectCard(Ui& ui,const Palette& p,const Tool& t,float h,float width){
    const bool active=t.id==m.selected;
    auto card=col().w(L(width)).h(L(h)).shrink(0).rounded(S(14)).p(S(14)).gap(S(10)).bg(active?p.soft:p.card).border(S(active?2:1),active?p.accent:p.line);
    auto iconBox=div().size(L(47),L(47)).rounded(S(12)).bg(active?(m.light?rgb(0xdce6cd):rgb(0x41614c)):(m.light?rgb(0xeee7d9):rgb(0x2c3b30))).items_center().justify_center();
    const int ic=t.id==1?2:t.id==2?4:t.id==3?3:t.id==4?1:t.category;
    iconBox.child(icon(navIcon(ic),iconColor(),29));
    card.child(row().items_center().justify_between().child(iconBox).child(label(t.read_only?tr("Só leitura","Read only"):tr("Revisão","Review"),13,p.dim,600)));
    card.child(label(title(t),20,p.ink,730).w(pct(100)));
    card.child(label(shortDescription(t.id),16,p.dim).w(pct(100)));
    card.child(spacer());
    card.child(row().items_center().justify_between().child(label(tr("Abrir","Open"),16,p.accent,700)).child(icon(actionIcon(0),iconColor(),20)));
    activate(card,ui,"tool-"+std::to_string(t.id),[id=t.id]{m.selected=id;m.simulated=false;engineStatus.clear();openTool(id,m.en,m.light);});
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
    if(f.tool>0&&alert) box.child(chip(ui,p,"finding-"+std::to_string(index),tr("Rever solução","Review solution"),actionIcon(0),[id=f.tool]{m.selected=id;openTool(id,m.en,m.light);}).w(L(165)));
    return box;
}
Element settingRow(Ui& ui,const Palette& p,std::string titleText,std::string description,std::string key,std::string value,const char* glyph,std::function<void()> action,bool primary=false){
    auto line=row().items_center().gap(S(14)).p(S(14)).rounded(S(12)).bg(p.card).border(S(1),p.line);
    line.child(div().size(L(42),L(42)).rounded(S(10)).bg(p.soft).items_center().justify_center().child(icon(glyph,iconColor(),25)));
    line.child(col().grow().min_w(L(0)).gap(S(4)).child(label(titleText,18,p.ink,700)).child(label(description,15,p.dim)));
    line.child(chip(ui,p,key,value,actionIcon(5),std::move(action),primary).w(L(146)));
    return line;
}
Element view(Ui& ui) {
    zoomFactor=chooseScale(ui.width(),ui.height(),m.zoomMode);
    const float logicalW=ui.width()/zoomFactor,logicalH=ui.height()/zoomFactor;
    const auto p=palette();bool stacked=logicalW<1080;bool wide=logicalW>=1250;bool shortWindow=logicalH<780;
    const char* pt[]={"Início","Pacotes","Limpeza","Diagnóstico","Avançado","Definições","Sobre"};
    const char* en[]={"Home","Packages","Cleanup","Diagnostics","Advanced","Settings","About"};
    auto root=row().size_full().bg(p.bg);
    auto rail=col().w(L(74)).shrink(0).bg(p.side).gap(S(10)).p(S(10)).items_center();
    rail.child(brand(p,44)).child(div().h(L(8)));
    for(int i=0;i<5;i++){
        auto item=div().size(L(52),L(50)).rounded(S(12)).bg(m.category==i?rgb(0x32765a):p.side).items_center().justify_center().child(icon(navIcon(i),"#f4ecd9",28));
        activate(item,ui,"rail-"+std::to_string(i),[i]{selectCategory(i);});rail.child(item);
    }
    rail.child(spacer());
    for(int i=5;i<=6;i++){
        auto item=div().size(L(52),L(50)).rounded(S(12)).bg(m.category==i?rgb(0x32765a):p.side).items_center().justify_center().child(icon(actionIcon(i==5?1:2),"#f4ecd9",27));
        activate(item,ui,"rail-"+std::to_string(i),[i]{m.category=i;});rail.child(item);
    }
    root.child(rail);
    auto main=col().grow().min_w(L(0)).min_h(L(0)).p(S(stacked?16:22)).gap(S(shortWindow?11:15)).scroll_enabled(true).scroll_key("focus-main");
    auto hero=row().items_center().gap(S(12)).p(S(10)).rounded(S(16)).bg_gradient(p.heroA,p.heroB,0);
    hero.child(brand(p,60));hero.child(col().grow().min_w(L(0)).gap(S(1)).child(label("SpeedDisc",wide?38:34,p.ink,800)).child(label(tr("Oficina de manutenção · Focus","Maintenance workbench · Focus"),17,p.dim,500)));
    if(logicalW>1150)hero.child(chip(ui,p,"hero-language",m.en?"PT":"EN",actionIcon(7),[]{m.en=!m.en;applyPreferences();}).w(L(72)))
                          .child(chip(ui,p,"hero-theme",m.light?tr("Escuro","Dark"):tr("Claro","Light"),actionIcon(8),[]{m.light=!m.light;applyPreferences();}).w(L(108)));
    hero.child(chip(ui,p,"hero-settings",tr("Definições","Settings"),actionIcon(1),[]{m.category=5;}).w(L(142)));
    main.child(hero);
    if(m.category==5){
        main.child(label(tr("Definições","Settings"),34,p.ink,760));main.child(label(tr("Personaliza o SpeedDisc e controla o que pode fazer em segundo plano.","Customize SpeedDisc and control background activity."),17,p.dim));
        main.child(settingRow(ui,p,tr("Tema visual","Appearance"),tr("Escolhe o tema claro ou escuro.","Choose light or dark theme."),"set-theme",m.light?tr("Claro","Light"):tr("Escuro","Dark"),actionIcon(8),[]{m.light=!m.light;applyPreferences();}));
        main.child(settingRow(ui,p,tr("Idioma","Language"),tr("Português e inglês para a interface.","Portuguese and English interface."),"set-lang",m.en?"English":"Português",actionIcon(7),[]{m.en=!m.en;applyPreferences();}));
        char zoomLabel[32]{};std::snprintf(zoomLabel,sizeof zoomLabel,"%s%d%%",m.zoomMode==0?"Auto ":"",int(std::lround(zoomFactor*100)));
        main.child(settingRow(ui,p,tr("Escala da interface","Interface scale"),tr("Auto ou 100, 110, 120 e 135%.","Auto or 100, 110, 120 and 135%."),"set-zoom",zoomLabel,actionIcon(12),[]{m.zoomMode=(m.zoomMode+1)%5;applyPreferences();}));
        main.child(settingRow(ui,p,tr("Monitorização local","Local monitoring"),tr("A cada 90 s enquanto a aplicação está aberta, mesmo minimizada. Sem reparações automáticas.","Every 90s while the app is open, even minimized. No automatic repairs."),"set-monitor",m.monitor?tr("Activa","On"):tr("Desactivada","Off"),actionIcon(11),[]{m.monitor=!m.monitor;applyPreferences();},m.monitor));
        main.child(settingRow(ui,p,tr("Verificar actualizações automaticamente","Automatic update checks"),tr("Consulta o GitHub oficial de 12 em 12 horas durante a sessão; só descarrega com confirmação.","Checks official GitHub every 12 hours during the session; downloads only with confirmation."),"set-update",m.autoUpdates?tr("Activo","On"):tr("Desactivo","Off"),actionIcon(4),[]{m.autoUpdates=!m.autoUpdates;applyPreferences();},m.autoUpdates));
        main.child(row().items_center().gap(S(10)).child(chip(ui,p,"check-update",tr("Procurar actualizações","Check updates"),actionIcon(4),manualUpdate,true).w(L(230))).child(label(updStatus,15,p.dim)));
        main.child(label(tr("A aplicação não arranca com o Windows nem executa reparações por si.","The app does not start with Windows or perform repairs on its own."),14,p.dim));
        root.child(main);return root;
    }
    if(m.category==6){
        main.child(label(tr("Sobre","About"),34,p.ink,760));
        auto about=panel(p).gap(S(16)).p(S(24));
        about.child(row().items_center().gap(S(18)).child(brand(p,88)).child(col().grow().min_w(L(0)).gap(S(5)).child(label("SpeedDisc Focus",30,p.ink,800)).child(label("0.2.0 · Release candidate",16,p.dim,650)).child(label(tr("Desenvolvido por DanielPro","Developed by DanielPro"),19,p.accent,730))));
        about.child(label(tr("Ferramentas de manutenção e diagnóstico do Windows. Consulta primeiro, escolhe a solução e confirma as alterações.","Windows maintenance and diagnostic tools. Inspect first, choose the solution, and confirm changes."),18,p.ink));
        about.child(row().gap(S(12)).child(chip(ui,p,"portfolio",tr("Portefólio DanielPro","DanielPro portfolio"),actionIcon(0),openPortfolio,true).w(L(218))).child(chip(ui,p,"about-update",tr("Actualizar","Update"),actionIcon(4),manualUpdate).w(L(150))));
        about.child(label("danielpro.dev",15,p.dim));about.child(label(tr("A versão e os avisos de licença estão incluídos nos ficheiros da aplicação.","Version and license notices are included in the application files."),15,p.dim));
        if(!updStatus.empty())about.child(label(updStatus,15,p.dim));
        main.child(about);root.child(main);return root;
    }
    auto sys=row().items_center().rounded(S(12)).p(S(12)).gap(S(12)).bg(p.card).border(S(1),p.line);
    if(!stacked){sys.child(systemFact(p,0,tr("Só consulta","Read only"),tr("Sistema","System"))).child(div().w(L(1)).h(L(42)).bg(p.line));}
    sys.child(systemFact(p,1,m.ramOK?gib(m.ramFree):"—",tr("Memória disponível","Available memory")))
       .child(div().w(L(1)).h(L(42)).bg(p.line)).child(systemFact(p,2,m.diskOK?gib(m.diskFree):"—",tr("Disco livre","Free disk")))
       .child(chip(ui,p,"read-system",tr("Ler sistema","Read system"),actionIcon(9),measure,true).w(L(150)));
    main.child(sys);
    if(m.measured&&!m.ramOK&&!m.diskOK)main.child(label(tr("Leitura indisponível neste ambiente.","Read unavailable in this environment."),15,p.dim));
    auto body=(stacked?col():row()).gap(S(16)).shrink(0);
    const float contentWidth=logicalW-74.0f-2.0f*(stacked?16.0f:22.0f);
    const float detailWidth=wide?320.0f:300.0f;
    const float workWidth=stacked?contentWidth:contentWidth-detailWidth-16.0f;
    auto workspace=col().w(L(workWidth)).shrink(0).min_w(L(0)).gap(S(12));
    // Compact navigation: no full-width action bars.
    auto tabs=row().gap(S(7));
    for(int i=1;i<=4;i++)tabs.child(chip(ui,p,"tab-"+std::to_string(i),tr(pt[i],en[i]),navIcon(i),[i]{selectCategory(i);},m.category==i,41).w(L(std::min(150.0f,(workWidth-21.0f)/4))));
    workspace.child(tabs);
    if(m.category==0){
        auto home=panel(p).gap(S(12)).p(S(17)).bg_gradient(p.heroA,p.heroB,0);
        auto headline=row().items_center().gap(S(12));
        headline.child(div().size(L(52),L(52)).rounded(S(13)).bg(p.soft).items_center().justify_center().child(icon(actionIcon(10),iconColor(),36)));
        headline.child(col().grow().min_w(L(0)).gap(S(4)).child(label(tr("O PC não está a funcionar bem?","Something not right with your PC?"),23,p.ink,780)).child(label(tr("Consulta indicadores locais e encontra a ferramenta adequada.","Inspect local indicators and find a relevant tool."),16,p.dim)));
        home.child(headline).child(row().items_center().gap(S(12)).child(chip(ui,p,"troubleshoot",tr("Diagnosticar","Troubleshoot"),actionIcon(10),runTroubleshoot,true,44).w(L(170))).child(label(tr("Não modifica o Windows.","Does not modify Windows."),14,p.dim)));
        workspace.child(home);
        auto latest=scanned?manualFindings:monitor.latest(); if(!scanned)latest.erase(std::remove_if(latest.begin(),latest.end(),[](const focus_health::Finding& f){return f.severity!=1&&f.severity!=2;}),latest.end());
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
    workspace.child(label(m.category==0?tr("Pacotes recomendados","Recommended packages"):tr(pt[m.category],en[m.category]),28,p.ink,760));
    workspace.child(label(tr("Clique numa opção para abrir a sua janela de revisão.","Click an option to open its review window."),16,p.dim));
    std::vector<const Tool*> shown;for(auto &t:tools)if((m.category==0&&t.category==1)||t.category==m.category)shown.push_back(&t);
    const int columns=wide?4:2;
    const float cardWidth=(workWidth-10.0f*(columns-1))/columns;
    for(size_t i=0;i<shown.size();i+=columns){
        auto cards=row().gap(S(10));
        size_t count=std::min(size_t(columns),shown.size()-i);
        for(size_t j=0;j<count;j++)cards.child(selectCard(ui,p,*shown[i+j],shortWindow?188:220,cardWidth));
        workspace.child(cards);
    }
    if(!engineStatus.empty())workspace.child(label(engineStatus,15,p.dim));
    body.child(workspace);
    const auto t=selected();auto det=panel(p).gap(S(12)).p(S(16));
    if(stacked)det.w(pct(100));else det.w(L(detailWidth)).shrink(0);
    if(m.category==0){
        det.child(label(tr("Estado do PC","PC health"),23,p.ink,730));
        det.child(row().items_center().gap(S(10)).child(div().size(L(44),L(44)).rounded(S(10)).bg(p.soft).items_center().justify_center().child(icon(actionIcon(11),iconColor(),27))).child(col().grow().min_w(L(0)).gap(S(4)).child(label(tr("Monitorização","Monitoring"),18,p.ink,730)).child(label(m.qa?tr("Modo de teste","QA mode"):monitor.enabled()?tr("Activa durante a sessão","On during session"):m.monitor?tr("Indisponível","Unavailable"):tr("Desactivada","Off"),15,p.accent,650))));
        det.child(label(tr("A app procura sinais de pressão de memória, espaço reduzido e outras condições locais. As notificações só avisam; nunca reparam automaticamente.","The app checks for memory pressure, low disk space and other local signals. Alerts only inform; they never repair automatically."),16,p.dim));
        det.child(chip(ui,p,"home-monitor-settings",tr("Preferências","Preferences"),actionIcon(1),[]{m.category=5;}).w(L(157)));
        det.child(div().h(L(1)).bg(p.line));
    }
    det.child(label(tr("Detalhes da ferramenta","Tool details"),23,p.ink,730));
    auto titleRow=row().items_center().gap(S(10));
    titleRow.child(div().size(L(44),L(44)).rounded(S(10)).bg(p.soft).items_center().justify_center().child(icon(navIcon(t.id==3?3:t.category),iconColor(),27)));
    titleRow.child(col().grow().min_w(L(0)).gap(S(4)).child(label(title(t),19,p.ink,730)).child(label(t.read_only?tr("Consulta","Inspection"):tr("Requer revisão","Review required"),14,p.accent,600)));
    det.child(titleRow).child(label(detail(t),16,p.dim)).child(div().h(L(1)).bg(p.line));
    auto note=col().bg(p.soft).rounded(S(10)).p(S(12)).gap(S(6));
    note.child(label(tr("Controlo de segurança","Safety controls"),17,p.accent,700));
    note.child(label(tr("As alterações exigem confirmação na ferramenta. Os diagnósticos não alteram o sistema.","Changes require confirmation in the tool. Diagnostics do not modify the system."),15,p.dim));
    det.child(note);body.child(det);main.child(body);
    main.child(row().items_center().gap(S(8)).child(brand(p,24)).child(label("SpeedDisc · DanielPro  |  Focus",14,p.dim)));root.child(main);return root;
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
        std::puts("19 catalogue entries; explicit operation review handoff.");return 0;
    }
    if(argc>2&&std::strcmp(argv[1],"--open-tool")==0){
        const int id=std::atoi(argv[2]);m.en=argc>3&&std::strcmp(argv[3],"en")==0;
        if(!openTool(id,m.en,true))return 9;
        #ifdef _WIN32
        // QA entry point keeps the parent alive while the review window is open.
        WaitForSingleObject(engineHandle,INFINITE); CloseHandle(engineHandle);engineHandle=nullptr;
        #endif
        return 0;
    }
    if(argc>2&&std::strcmp(argv[1],"--render")==0){
        int w=argc>3?std::atoi(argv[3]):1280,h=argc>4?std::atoi(argv[4]):800;
        if(w<850||w>3840||h<620||h>2160)return 7;
        if(argc>5)m.light=std::strcmp(argv[5],"light")==0;
        if(argc>6)m.en=std::strcmp(argv[6],"en")==0;
        if(argc>7)m.zoomMode=std::clamp(std::atoi(argv[7]),0,4);
        if(argc>8)m.category=std::clamp(std::atoi(argv[8]),0,6);
        m.qa=true;
        auto e=Embedded::offscreen(m.light?Theme::light():Theme::dark(),view);if(!e)return 3;
        auto rgba=e->render(w,h);if(rgba.size()!=size_t(w)*size_t(h)*4)return 4;
        bool visible=false;for(size_t i=0;i<rgba.size();i+=4)if(rgba[i]||rgba[i+1]||rgba[i+2]){visible=true;break;}if(!visible){std::fputs("No rendered colour: GPU/headless path unavailable.\n",stderr);return 6;}
        std::ofstream f(argv[2],std::ios::binary);f<<"P6\n"<<w<<" "<<h<<"\n255\n";
        for(size_t i=0;i<rgba.size();i+=4)f.write(reinterpret_cast<const char*>(&rgba[i]),3);return f?0:5;
    }
    m.qa=argc>1&&std::strcmp(argv[1],"--qa-ui")==0;
    if(!m.qa)loadPreferences();
    updateEnabled.store(m.autoUpdates);updateEnglish.store(m.en);
    if(!m.qa){measure();if(m.monitor)monitor.start(m.en);scheduleUpdates();}
#ifdef _WIN32
    SetCurrentProcessExplicitAppUserModelID(L"DanielPro.SpeedDisc.Focus");
    std::thread branding(setWindowBrand);
#endif
    WindowOptions w;w.title="SpeedDisc | Focus · Oficina de manutenção";w.width=1400;w.height=900;w.size_limits.min_width=850;w.size_limits.min_height=620;
    w.app.app_id="dev.danielpro.speeddisc.focus";w.app.wm_class="SpeedDiscFocus";w.app.desktop.name="SpeedDisc";w.app.install_user_desktop=false;
    std::ifstream ico(assetDir/"speeddisc.ico",std::ios::binary);if(ico)w.app.icon.ico.assign(std::istreambuf_iterator<char>(ico),{});
    int rc=App::run(w,m.light?Theme::light():Theme::dark(),view);
    ending.store(true);schedulerWake.notify_all();if(updateScheduler.joinable())updateScheduler.join();monitor.stop();
#ifdef _WIN32
    if(branding.joinable())branding.join();
    {std::lock_guard<std::mutex> guard(updateMutex);if(updaterHandle){CloseHandle(updaterHandle);updaterHandle=nullptr;}}
    if(engineHandle){CloseHandle(engineHandle);engineHandle=nullptr;}
#endif
    return rc;
}
