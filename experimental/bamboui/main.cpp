// SpeedDisc BamboUI native preview — no maintenance commands, no elevation.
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
#include <windows.h>
#endif
using namespace bamboo;
namespace {
struct Model {
    bool en=false, light=false, measured=false, simulated=false;
    int category=0, selected=3;
    double ramTotal=0, ramFree=0, diskTotal=0, diskFree=0;
    bool ramOK=false,diskOK=false;
} m;
std::filesystem::path assetDir;
std::string logoPath;
struct Palette {Color bg,side,card,line,ink,dim,accent,soft,accentInk,gold,heroA,heroB;};
Palette palette() {
    if(m.light) return {rgb(0xf3f6f7),rgb(0xffffff),rgb(0xffffff),rgb(0xdce5e7),rgb(0x172e30),rgb(0x536d71),rgb(0x107e6e),rgb(0xe1f3ed),rgb(0xffffff),rgb(0xb06b14),rgb(0xf0f9f1),rgb(0xe1f2f8)};
    return {rgb(0x111619),rgb(0x181f22),rgb(0x20292d),rgb(0x364449),rgb(0xf2f6f3),rgb(0xb0c1c0),rgb(0x79e0be),rgb(0x27403b),rgb(0x102921),rgb(0xf0be6c),rgb(0x19483b),rgb(0x243e53)};
}
const char* tr(const char* pt,const char* en){return m.en?en:pt;}
std::string title(const Tool& t){return m.en?t.en:t.pt;}
std::string detail(const Tool& t){return m.en?t.en_detail:t.pt_detail;}
const Tool& selected(){for(auto &t:tools)if(t.id==m.selected)return t;return tools[2];}
Element label(std::string s,float size,Color c,float weight=400){return text(s).text_size(size).text_color(c).font_weight(weight).text_wrap(TextWrap::Wrap);}
Element button(Ui& ui,std::string s,Color bg,Color fg,std::function<void()> action,float h=48) {
    Props p; p.set("value",s).set("size",17.0).set("radius",11.0).set("height",double(h)).set("border",false).set("padding_x",10.0);
    auto b=ui.components().create("button",ui,p).bg(bg).text_color(fg);
    b.on_click([action=std::move(action),&ui]{action();ui.request_repaint();}); return b;
}
Element panel(const Palette& p) {return col().bg(p.card).border(1,p.line).rounded(15).p(20).gap(12);}
Element icon(std::string path,const char* colour,float sz=25) {
    std::string s="<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 24 24\" fill=\"none\" stroke=\""+std::string(colour)+"\" stroke-width=\"1.8\" stroke-linecap=\"round\" stroke-linejoin=\"round\">"+path+"</svg>";
    return div().size(px(sz),px(sz)).shrink(0).icon_svg(s);
}
const char* iconColor(){return m.light?"#107e6e":"#79e0be";}
Element brand(const Palette& p) {
    if(!logoPath.empty()) return div().size(px(50),px(50)).shrink(0).image_path(logoPath);
    return div().size(px(50),px(50)).rounded(14).bg(rgb(0x106b60)).items_center().justify_center().child(label("SD",21,rgb(0xffffff),800));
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
std::string gib(double x){char b[32];std::snprintf(b,sizeof b,"%.1f GiB",x);return b;}
Element metric(const Palette& p,const char* name,std::string value,std::string sub,double frac,int i) {
    const char* paths[]={"<rect x=\"3\" y=\"6\" width=\"18\" height=\"12\" rx=\"2\"/><path d=\"M7 10v4m5-4v4m5-4v4M7 18v3m5-3v3m5-3v3\"/>","<rect x=\"3\" y=\"4\" width=\"18\" height=\"16\" rx=\"3\"/><path d=\"M3 14h18m-5 3h2\"/>","<rect x=\"3\" y=\"3\" width=\"7\" height=\"7\" rx=\"1\"/><rect x=\"14\" y=\"3\" width=\"7\" height=\"7\" rx=\"1\"/><rect x=\"3\" y=\"14\" width=\"7\" height=\"7\" rx=\"1\"/><rect x=\"14\" y=\"14\" width=\"7\" height=\"7\" rx=\"1\"/>"};
    auto head=row().items_center().gap(9).child(icon(paths[i],iconColor(),24)).child(label(name,16,p.dim,600));
    auto bar=div().h(px(6)).w(pct(100)).rounded(3).bg(p.line);
    if(frac>=0)bar.child(div().w(pct(float(std::clamp(frac*100.0,0.0,100.0)))).h(px(6)).rounded(3).bg(p.accent));
    return panel(p).p(13).grow().min_w(px(0)).gap(8).child(head).child(label(value,32,p.ink,720))
      .child(i==2?div().h(px(6)).bg_gradient(p.accent,p.gold).rounded(3):bar).child(label(sub,15,p.dim));
}
Element view(Ui& ui) {
    const auto p=palette(); const bool narrow=ui.width()<1080, veryNarrow=ui.width()<900;
    auto root=col().size_full().bg(p.bg).gap(0);
    auto top=row().h(px(76)).shrink(0).bg(p.side).border(1,p.line).px(22).items_center().gap(14);
    top.child(brand(p)); top.child(col().gap(2).child(label("SpeedDisc",30,p.ink,760)).child(label(tr("DanielPro · Oficina portátil","DanielPro · Portable workbench"),15,p.dim,500)));
    top.child(spacer());
    if(ui.width()>=1000)top.child(div().bg(p.soft).rounded(8).p(8).child(label(tr("PRÉVIA · SEM ALTERAÇÕES","PREVIEW · NO CHANGES"),14,p.accent,650)));
    top.child(button(ui,m.en?"PT":"EN",p.soft,p.accent,[]{m.en=!m.en;}).w(px(75)));
    top.child(button(ui,m.light?tr("Escuro","Dark"):tr("Claro","Light"),p.card,p.ink,[]{m.light=!m.light;}).w(px(90)));
    root.child(top);
    auto page=row().grow().min_h(px(0)).gap(0);
    auto side=col().w(px(narrow?188:226)).shrink(0).bg(p.side).p(16).gap(12);
    side.child(label(tr("FERRAMENTAS","TOOLS"),15,p.dim,700));
    const char* pt[]={"Tudo","Pacotes","Limpeza","Diagnóstico","Avançado"};
    const char* en[]={"All tools","Packages","Cleanup","Diagnostics","Advanced"};
    const char* ptCompact[]={"Tudo","Pacotes","Limpeza","Análise","Mais"};
    const char* enCompact[]={"Tools","Packs","Clean","Inspect","More"};
    const char* navpaths[]={"<rect x=\"3\" y=\"3\" width=\"18\" height=\"18\" rx=\"3\"/><path d=\"M3 9h18m-12 0v12\"/>","<path d=\"m12 3 9 5-9 5-9-5 9-5Zm-9 5v8l9 5 9-5V8m-9 5v8\"/>","<path d=\"m9 3 2 2-4 7 5 5 9-7 1 2-11 9H5v-5l7-11\"/>","<path d=\"M3 12h4l3-7 4 14 3-7h4\"/>","<circle cx=\"12\" cy=\"12\" r=\"3\"/><path d=\"M12 3v3m0 12v3M3 12h3m12 0h3M5.6 5.6l2 2m8.8 8.8 2 2m0-12.8-2 2m-8.8 8.8-2 2\"/>"};
    for(int i=0;i<5;i++){
        bool active=m.category==i;
        auto nav=row().items_center().h(px(53)).rounded(10).bg(active?p.soft:p.side).gap(10).px(10);
        if(active)nav.child(div().w(px(4)).h(px(29)).rounded(2).bg(p.accent)); else nav.child(div().w(px(4)));
        nav.child(icon(navpaths[i],active?iconColor():(m.light?"#536d71":"#b0c1c0"),23));
        nav.child(button(ui,narrow?tr(ptCompact[i],enCompact[i]):tr(pt[i],en[i]),active?p.soft:p.side,active?p.accent:p.ink,[i]{m.category=i;for(auto&t:tools)if(i==0||t.category==i){m.selected=t.id;break;}m.simulated=false;},45).grow().min_w(px(0)));
        side.child(nav);
    }
    side.child(spacer());
    side.child(panel(p).p(12).gap(8).child(row().items_center().gap(7).child(icon("<path d=\"m12 3 8 4v5c0 5-8 9-8 9s-8-4-8-9V7l8-4Z\"/><path d=\"m9 12 2 2 4-4\"/>",iconColor(),23)).child(label(tr("Modo seguro","Safe mode"),16,p.accent,700))).child(label(tr("Todas as operações de manutenção ficam em simulação.","All maintenance operations remain simulated."),15,p.dim)));
    page.child(side);
    auto main=col().grow().min_w(px(0)).min_h(px(0)).p(narrow?16:22).gap(12).scroll_enabled(true).scroll_key("main");
    auto hero=row().items_center().rounded(17).bg_gradient(p.heroA,p.heroB,32).p(16).gap(16);
    auto heroText=col().grow().gap(6).min_w(px(0)).child(label(tr("CENTRO DE CONTROLO","CONTROL CENTRE"),14,m.light?p.accent:rgb(0xb2e9cc),700))
        .child(label(tr("Estado do sistema","System overview"),34,m.light?p.ink:rgb(0xffffff),740))
        .child(label(tr("Consulta os recursos do PC sem alterar nada.","Inspect your PC resources without changing anything."),17,m.light?p.dim:rgb(0xd4e8e2)));
    hero.child(heroText);
    if(ui.width()>=1000)hero.child(div().size(px(62),px(62)).rounded(16).bg(m.light?rgb(0xffffff):rgb(0x2a564e)).justify_center().items_center().child(icon("<circle cx=\"12\" cy=\"12\" r=\"9\"/><path d=\"M3 12h4l3-5 4 10 3-5h4\"/>",m.light?"#107e6e":"#a7eed8",42)));
    main.child(hero);
    auto stats=(veryNarrow?col():row()).gap(12);
    stats.child(metric(p,tr("Memória","Memory"),m.ramOK?gib(m.ramFree):"—",m.ramOK?tr("Disponível","Available"):tr("Ainda por medir","Not measured"),m.ramOK&&m.ramTotal>0?m.ramFree/m.ramTotal:-1,0));
    stats.child(metric(p,tr("Espaço livre","Free space"),m.diskOK?gib(m.diskFree):"—",m.diskOK?tr("Unidade do Windows","Windows drive"):tr("Ainda por medir","Not measured"),m.diskOK&&m.diskTotal>0?m.diskFree/m.diskTotal:-1,1));
    stats.child(metric(p,tr("Ferramentas","Tools"),"19",tr("Catálogo original","Original catalogue"),-1,2)); main.child(stats);
    auto head=row().items_center().gap(12).child(label(tr("Oficina de manutenção","Maintenance workbench"),25,p.ink,700)).child(spacer()).child(button(ui,tr("Ler sistema","Read system"),p.soft,p.accent,measure).w(px(150)));
    main.child(head);
    if(m.measured&&!m.ramOK&&!m.diskOK)main.child(label(tr("Leitura indisponível neste ambiente.","Read unavailable in this environment."),16,p.dim));
    auto work=(veryNarrow?col():row()).gap(14).shrink(0);
    if(!veryNarrow)work.h(px(450));
    auto list=panel(p).p(12).gap(8).scroll_enabled(true).scroll_key("catalog");
    if(veryNarrow)list.h(px(340));else list.w(px(narrow?256:320)).shrink(0);
    for(auto&t:tools){if(m.category&&m.category!=t.category)continue;
        auto item=row().items_center().rounded(10).bg(t.id==m.selected?p.soft:p.card).border(1,t.id==m.selected?p.accent:p.line).p(12).gap(10).shrink(0);
        char buf[4];std::snprintf(buf,sizeof(buf),"%02d",t.id);
        item.child(div().size(px(34),px(34)).rounded(8).bg(t.id==m.selected?p.accent:p.side).justify_center().items_center().child(label(buf,15,t.id==m.selected?p.accentInk:p.dim,650)));
        item.child(col().grow().min_w(px(0)).gap(4).child(label(title(t),18,t.id==m.selected?p.accent:p.ink,650)).child(label(t.read_only?tr("Consulta","Inspect"):tr("Simulação","Simulation"),15,p.dim)));
        item.on_click([id=t.id,&ui]{m.selected=id;m.simulated=false;ui.request_repaint();});list.child(item);
    }
    work.child(list);
    auto t=selected();auto det=panel(p).grow().min_w(px(0)).scroll_enabled(true).scroll_key("detail");
    if(veryNarrow)det.h(px(450));
    det.child(row().items_center().gap(8).child(div().w(px(5)).h(px(20)).rounded(2).bg(p.gold)).child(label(t.read_only?tr("CONSULTA","INSPECTION"):tr("MANUTENÇÃO · SIMULAÇÃO","MAINTENANCE · SIMULATION"),15,p.accent,700)));
    det.child(label(title(t),28,p.ink,720)).child(label(detail(t),18,p.dim)).child(div().h(px(1)).bg(p.line));
    det.child(label(tr("Antes de executar","Before running"),20,p.ink,680));
    det.child(label(tr("Rever a operação e simular o resultado. Nenhum comando será executado nesta edição.","Review the operation and simulate the result. No command will run in this edition."),17,p.dim));
    det.child(button(ui,tr("Simular operação","Simulate operation"),p.accent,p.accentInk,[]{m.simulated=true;},50));
    if(m.simulated)det.child(col().bg(p.soft).rounded(10).p(12).gap(6).child(label(tr("Simulação concluída","Simulation complete"),19,p.accent,700)).child(label(tr("0 alterações · 0 ficheiros modificados","0 changes · 0 modified files"),16,p.ink)));
    work.child(det);main.child(work);
    main.child(label(tr("SpeedDisc · DanielPro  |  Prévia BamboUI","SpeedDisc · DanielPro  |  BamboUI preview"),14,p.dim));page.child(main);root.child(page);return root;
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
        std::puts("19 catalogue entries; no maintenance command bridge.");return 0;
    }
    if(argc>2&&std::strcmp(argv[1],"--render")==0){
        int w=argc>3?std::atoi(argv[3]):1280,h=argc>4?std::atoi(argv[4]):800;
        if(w<850||w>1920||h<620||h>1200)return 7;
        if(argc>5)m.light=std::strcmp(argv[5],"light")==0;
        if(argc>6)m.en=std::strcmp(argv[6],"en")==0;
        auto e=Embedded::offscreen(m.light?Theme::light():Theme::dark(),view);if(!e)return 3;
        auto rgba=e->render(w,h);if(rgba.size()!=size_t(w)*size_t(h)*4)return 4;
        bool visible=false;for(size_t i=0;i<rgba.size();i+=4)if(rgba[i]||rgba[i+1]||rgba[i+2]){visible=true;break;}if(!visible){std::fputs("No rendered colour: GPU/headless path unavailable.\n",stderr);return 6;}
        std::ofstream f(argv[2],std::ios::binary);f<<"P6\n"<<w<<" "<<h<<"\n255\n";
        for(size_t i=0;i<rgba.size();i+=4)f.write(reinterpret_cast<const char*>(&rgba[i]),3);return f?0:5;
    }
    WindowOptions w;w.title="SpeedDisc | Design 03";w.width=1400;w.height=900;w.size_limits.min_width=850;w.size_limits.min_height=620;
    w.app.app_id="dev.danielpro.speeddisc.preview";w.app.wm_class="SpeedDiscPreview";w.app.desktop.name="SpeedDisc";w.app.install_user_desktop=false;
    std::ifstream ico(assetDir/"speeddisc.ico",std::ios::binary);if(ico)w.app.icon.ico.assign(std::istreambuf_iterator<char>(ico),{});
    return App::run(w,Theme::dark(),view);
}
