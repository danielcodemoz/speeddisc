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
#include "catalog.hpp"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif
using namespace bamboo;
namespace {
struct Model {
    bool en=false, light=true, measured=false, simulated=false;
    int category=1, selected=3, zoomMode=0;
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
std::string engineStatus;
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
Element brand(const Palette& p) {
    if(!logoPath.empty()) return div().size(L(76),L(76)).shrink(0).image_path(logoPath);
    return div().size(L(76),L(76)).rounded(S(14)).bg(rgb(0x106b60)).items_center().justify_center().child(label("SD",21,rgb(0xffffff),800));
}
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
    auto card=col().w(L(width)).h(L(h)).shrink(0).rounded(S(13)).p(S(14)).gap(S(h<240?8:12)).bg(active?p.soft:p.card).border(S(active?2:1),active?p.accent:p.line);
    auto iconBox=div().size(L(h<240?52:66),L(h<240?52:66)).rounded(S(14)).bg(active?(m.light?rgb(0xdce6cd):rgb(0x41614c)):(m.light?rgb(0xeee7d9):rgb(0x2c3b30))).items_center().justify_center();
    const int ic=t.id==1?2:t.id==2?4:t.id==3?3:t.id==4?1:t.category;
    iconBox.child(icon(navIcon(ic),iconColor(),h<240?31:39));
    card.child(row().items_center().justify_center().child(iconBox));
    card.child(label(title(t),22,p.ink,730).w(pct(100)).text_align(TextAlign::Center));
    card.child(label(shortDescription(t.id),16,p.dim).w(pct(100)).text_align(TextAlign::Center));
    card.child(spacer());
    auto state=row().items_center().justify_center().gap(S(5));
    state.child(icon(active?"<circle cx=\"12\" cy=\"12\" r=\"9\"/><circle cx=\"12\" cy=\"12\" r=\"4\"/>":"<circle cx=\"12\" cy=\"12\" r=\"9\"/>",active?iconColor():(m.light?"#837e72":"#b0c2ac"),20));
    state.child(label(active?tr("Seleccionado","Selected"):tr("Seleccionar","Select"),16,active?p.accent:p.dim,600));
    card.child(state);
    card.on_click([id=t.id,&ui]{m.selected=id;m.simulated=false;engineStatus.clear();ui.request_repaint();});
    return card;
}
Element systemFact(const Palette& p,int kind,std::string value,const char* labelText){
    const char* path=kind==0?"<rect x=\"3\" y=\"5\" width=\"18\" height=\"13\" rx=\"2\"/><path d=\"M8 21h8m-4-3v3\"/>":kind==1?"<rect x=\"3\" y=\"6\" width=\"18\" height=\"12\" rx=\"2\"/><path d=\"M7 10v4m5-4v4m5-4v4M7 18v3m5-3v3m5-3v3\"/>":"<rect x=\"3\" y=\"4\" width=\"18\" height=\"16\" rx=\"3\"/><path d=\"M3 14h18m-5 3h2\"/>";
    auto rowel=row().items_center().gap(S(10)).grow().min_w(L(0));
    rowel.child(icon(path,iconColor(),26));rowel.child(col().gap(S(4)).grow().min_w(L(0)).child(label(labelText,15,p.dim,600)).child(label(value,20,p.ink,700)));
    return rowel;
}
Element view(Ui& ui) {
    zoomFactor=chooseScale(ui.width(),ui.height(),m.zoomMode);
    const float logicalW=ui.width()/zoomFactor,logicalH=ui.height()/zoomFactor;
    const auto p=palette();bool stacked=logicalW<1080;bool wide=logicalW>=1250;bool shortWindow=logicalH<780;
    const char* pt[]={"Início","Pacotes","Limpeza","Diagnóstico","Avançado"};
    const char* en[]={"Home","Packages","Cleanup","Diagnostics","Advanced"};
    auto root=row().size_full().bg(p.bg);
    // Narrow rail, like the approved Focus concept. Tabs have full text for clarity.
    auto rail=col().w(L(74)).shrink(0).bg(p.side).gap(S(13)).p(S(10)).items_center();
    rail.child(div().h(L(22)));
    for(int i=0;i<5;i++){
      auto item=div().size(L(52),L(54)).rounded(S(12)).bg(m.category==i?rgb(0x32765a):p.side).items_center().justify_center().child(icon(navIcon(i),"#f4ecd9",30));
      item.on_click([i,&ui]{selectCategory(i);ui.request_repaint();});rail.child(item);
    }
    rail.child(spacer());
    rail.child(div().size(L(50),L(50)).rounded(S(12)).bg(rgb(0x285b43)).items_center().justify_center().child(icon("<path d=\"m12 3 8 4v5c0 5-8 9-8 9s-8-4-8-9V7l8-4Z\"/><path d=\"m9 12 2 2 4-4\"/>","#f4ecd9",28)));
    rail.child(div().h(L(6)));root.child(rail);
    auto main=col().grow().min_w(L(0)).min_h(L(0)).p(S(stacked?16:24)).gap(S(shortWindow?11:17)).scroll_enabled(true).scroll_key("focus-main");
    auto hero=row().items_center().gap(S(16)).p(S(8)).rounded(S(16)).bg_gradient(p.heroA,p.heroB,0);
    hero.child(brand(p));hero.child(col().grow().min_w(L(0)).gap(S(1)).child(label("SpeedDisc",wide?46:41,p.ink,800)).child(label(tr("DanielPro · Oficina de manutenção","DanielPro · Maintenance workbench"),20,p.dim,500)));
    if(wide&&logicalW>1430) hero.child(div().w(L(1)).h(L(62)).bg(p.line)).child(label(tr("FOCUS / MANUTENÇÃO","FOCUS / MAINTENANCE"),15,p.dim,650));
    char zoomLabel[32]{};std::snprintf(zoomLabel,sizeof zoomLabel,"%s%d%%",m.zoomMode==0?"Auto ":"",int(std::lround(zoomFactor*100)));
    hero.child(spacer()).child(button(ui,zoomLabel,p.soft,p.accent,[]{m.zoomMode=(m.zoomMode+1)%5;}).w(L(125))).child(button(ui,m.en?"PT":"EN",p.soft,p.accent,[]{m.en=!m.en;}).w(L(66))).child(button(ui,m.light?tr("Escuro","Dark"):tr("Claro","Light"),p.card,p.ink,[]{m.light=!m.light;}).w(L(89)));
    main.child(hero);
    auto sys=row().items_center().rounded(S(12)).p(S(14)).gap(S(14)).bg(p.card).border(S(1),p.line);
    if(!stacked){sys.child(systemFact(p,0,tr("Só consulta","Read only"),tr("Sistema","System"))).child(div().w(L(1)).h(L(44)).bg(p.line));}
    sys.child(systemFact(p,1,m.ramOK?gib(m.ramFree):"—",tr("Memória disponível","Available memory")))
       .child(div().w(L(1)).h(L(44)).bg(p.line)).child(systemFact(p,2,m.diskOK?gib(m.diskFree):"—",tr("Disco livre","Free disk")))
       .child(button(ui,tr("Ler sistema","Read system"),p.accent,p.accentInk,measure).w(L(142)));
    main.child(sys);
    if(m.measured&&!m.ramOK&&!m.diskOK)main.child(label(tr("Leitura indisponível neste ambiente.","Read unavailable in this environment."),16,p.dim));
    auto body=(stacked?col():row()).gap(S(18)).shrink(0);
    const float contentWidth=logicalW-74.0f-2.0f*(stacked?16.0f:24.0f);
    const float detailWidth=wide?335.0f:310.0f;
    const float workWidth=stacked?contentWidth:contentWidth-detailWidth-18.0f;
    auto workspace=col().w(L(workWidth)).shrink(0).min_w(L(0)).gap(S(13));
    auto tabs=row().gap(S(7));
    for(int i=1;i<=4;i++)tabs.child(button(ui,tr(pt[i],en[i]),m.category==i?p.accent:p.card,m.category==i?p.accentInk:p.ink,[i]{selectCategory(i);}).grow().min_w(L(0)));
    workspace.child(tabs);
    workspace.child(label(tr(pt[m.category],en[m.category]),34,p.ink,760));
    workspace.child(label(tr("Escolhe uma ferramenta e revê os detalhes.","Choose a tool and review its details."),18,p.dim));
    std::vector<const Tool*> shown;for(auto &t:tools)if(m.category==0||t.category==m.category)shown.push_back(&t);
    const int columns=wide?4:2;
    const float cardWidth=(workWidth-11.0f*(columns-1))/columns;
    for(size_t i=0;i<shown.size();i+=columns){
      auto cards=row().gap(S(11));
      size_t count=std::min(size_t(columns),shown.size()-i);
      for(size_t j=0;j<count;j++)cards.child(selectCard(ui,p,*shown[i+j],shortWindow?218:(wide?286:250),cardWidth));
      for(size_t j=count;j<size_t(columns);j++)cards.child(div().w(L(cardWidth)).shrink(0));
      workspace.child(cards);
    }
    workspace.child(button(ui,tr("Abrir ferramenta","Open tool"),p.accent,p.accentInk,[]{openTool(m.selected,m.en,m.light);},54));
    workspace.child(label(tr("Confirmação, progresso e relatórios na janela da ferramenta.","Confirmation, progress and reports in the tool window."),16,p.dim));
    body.child(workspace);
    const auto t=selected();auto det=panel(p).gap(S(14)).p(S(20));
    if(stacked)det.w(pct(100));else det.w(L(detailWidth)).shrink(0);
    det.child(label(tr("Detalhes da ferramenta","Tool details"),25,p.ink,730));
    auto titleRow=row().items_center().gap(S(12));
    titleRow.child(div().size(L(56),L(56)).rounded(S(12)).bg(p.soft).items_center().justify_center().child(icon(navIcon(t.id==3?3:t.category),iconColor(),32)));
    titleRow.child(col().grow().min_w(L(0)).gap(S(4)).child(label(title(t),23,p.ink,730)).child(label(t.read_only?tr("Consulta","Inspection"):tr("Requer revisão","Review required"),16,p.accent,600)));
    det.child(titleRow).child(label(detail(t),18,p.dim)).child(div().h(L(1)).bg(p.line));
    det.child(label(tr("Como funciona","How it works"),21,p.ink,700));
    for(auto line:{tr("Rever a descrição da ferramenta","Review the tool description"),tr("Rever e confirmar na ferramenta","Review and confirm in the tool"),tr("Consultar e exportar resultados","Inspect and export results")}){
      det.child(row().items_center().gap(S(10)).child(icon("<rect x=\"3\" y=\"3\" width=\"18\" height=\"18\" rx=\"3\"/><path d=\"m7 12 3 3 7-7\"/>",iconColor(),23)).child(label(line,17,p.ink)));
    }
    auto note=col().bg(p.soft).rounded(S(10)).p(S(12)).gap(S(6));
    note.child(label(tr("Controlo de segurança","Safety controls"),18,p.accent,700));
    note.child(label(engineStatus.empty()?tr("Nada é executado automaticamente. As alterações exigem confirmação.","Nothing runs automatically. Changes require confirmation."):engineStatus,16,p.dim));
    det.child(note);body.child(det);main.child(body);
    main.child(label(tr("SpeedDisc · DanielPro  |  Focus","SpeedDisc · DanielPro  |  Focus"),14,p.dim));root.child(main);return root;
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
        auto e=Embedded::offscreen(m.light?Theme::light():Theme::dark(),view);if(!e)return 3;
        auto rgba=e->render(w,h);if(rgba.size()!=size_t(w)*size_t(h)*4)return 4;
        bool visible=false;for(size_t i=0;i<rgba.size();i+=4)if(rgba[i]||rgba[i+1]||rgba[i+2]){visible=true;break;}if(!visible){std::fputs("No rendered colour: GPU/headless path unavailable.\n",stderr);return 6;}
        std::ofstream f(argv[2],std::ios::binary);f<<"P6\n"<<w<<" "<<h<<"\n255\n";
        for(size_t i=0;i<rgba.size();i+=4)f.write(reinterpret_cast<const char*>(&rgba[i]),3);return f?0:5;
    }
    WindowOptions w;w.title="SpeedDisc | Focus · Escala adaptável";w.width=1400;w.height=900;w.size_limits.min_width=850;w.size_limits.min_height=620;
    w.app.app_id="dev.danielpro.speeddisc.focus";w.app.wm_class="SpeedDiscFocus";w.app.desktop.name="SpeedDisc";w.app.install_user_desktop=false;
    std::ifstream ico(assetDir/"speeddisc.ico",std::ios::binary);if(ico)w.app.icon.ico.assign(std::istreambuf_iterator<char>(ico),{});
    return App::run(w,Theme::light(),view);
}
