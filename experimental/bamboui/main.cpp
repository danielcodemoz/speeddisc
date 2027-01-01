// SpeedDisc BamboUI native preview — no maintenance commands, no elevation.
#include <bamboo/bamboo.hpp>
#include <bamboo/core/embedded.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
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
struct Palette {Color bg,side,card,line,ink,dim,accent,accentSoft,white;};
Palette palette() {
    if(m.light) return {rgb(0xf0f4f7),rgb(0xffffff),rgb(0xffffff),rgb(0xdbe4e9),rgb(0x182b36),rgb(0x59727f),rgb(0x087b70),rgb(0xd9f2ec),rgb(0xffffff)};
    return {rgb(0x111a24),rgb(0x15212e),rgb(0x1c2b39),rgb(0x2c4050),rgb(0xe5f1f2),rgb(0x9cb3c1),rgb(0x4adebd),rgb(0x173e3e),rgb(0xffffff)};
}
const char* tr(const char* pt,const char* en){return m.en?en:pt;}
std::string title(const Tool& t){return m.en?t.en:t.pt;}
std::string detail(const Tool& t){return m.en?t.en_detail:t.pt_detail;}
const Tool& selected(){for(auto &t:tools)if(t.id==m.selected)return t;return tools[2];}
Element label(std::string s,float size,Color c,float weight=400){return text(s).text_size(size).text_color(c).font_weight(weight).text_wrap(TextWrap::Wrap);}
Element button(Ui& ui,std::string s,Color bg,Color fg,std::function<void()> action,float h=42) {
    Props p; p.set("value",s).set("size",14.0).set("radius",9.0).set("height",double(h)).set("border",false);
    auto b=ui.components().create("button",ui,p).bg(bg).text_color(fg);
    b.on_click([action=std::move(action),&ui]{action();ui.request_repaint();});
    return b;
}
Element panel(const Palette& p) {return col().bg(p.card).border(1,p.line).rounded(14).p(18).gap(12);}
void measure() {
    m.measured=true;m.simulated=false;m.ramOK=m.diskOK=false;
#ifdef _WIN32
    MEMORYSTATUSEX mem{};mem.dwLength=sizeof mem;
    if(GlobalMemoryStatusEx(&mem)){m.ramOK=true; m.ramTotal=mem.ullTotalPhys/1073741824.0;m.ramFree=mem.ullAvailPhys/1073741824.0;}
    wchar_t path[MAX_PATH+1]{}; UINT n=GetWindowsDirectoryW(path,MAX_PATH);
    if(n>0 && n<MAX_PATH && path[1]==L':'){
        wchar_t root[]{path[0],L':',L'\\',L'\0'}; ULARGE_INTEGER available{},total{},free{};
        if(GetDiskFreeSpaceExW(root,&available,&total,&free)){m.diskOK=true;m.diskTotal=total.QuadPart/1073741824.0;m.diskFree=free.QuadPart/1073741824.0;}
    }
#endif
}
std::string gib(double x){char b[32];std::snprintf(b,sizeof b,"%.1f GiB",x);return b;}
Element metric(const Palette& p,const char* name,std::string value,std::string sub,double frac){
    auto bar=div().h(px(5)).w(pct(100)).rounded(3).bg(p.line);
    if(frac>=0)bar.child(div().w(pct(float(std::clamp(frac*100.0,0.0,100.0)))).h(px(5)).rounded(3).bg(p.accent));
    return panel(p).grow().gap(9).child(label(name,12,p.dim,600)).child(label(value,25,p.ink,700)).child(bar).child(label(sub,12,p.dim));
}
Element view(Ui& ui){
    const auto p=palette(); const bool compact=ui.width()<1000; 
    auto root=col().size_full().bg(p.bg).gap(0);
    auto top=row().h(px(66)).shrink(0).bg(p.side).border(1,p.line).px(22).items_center().gap(14);
    top.child(div().size(px(40),px(40)).rounded(12).bg_gradient(rgb(0x158d80),rgb(0x286d98),25).items_center().justify_center().child(label("SD",18,rgb(0xffffff),800)));
    top.child(col().gap(1).child(label("SpeedDisc",22,p.ink,750)).child(label(tr("OFICINA DE MANUTENÇÃO","MAINTENANCE WORKBENCH"),10,p.dim,650)));
    top.child(spacer());
    top.child(label(tr("PRÉVIA PORTÁTIL  ·  BAMBOUI","PORTABLE PREVIEW  ·  BAMBOUI"),11,p.dim,600));
    top.child(button(ui,m.en?"PT":"EN",p.accentSoft,p.accent,[]{m.en=!m.en;}).w(px(48)));
    top.child(button(ui,m.light?tr("Escuro","Dark"):tr("Claro","Light"),p.card,p.ink,[]{m.light=!m.light;}).w(px(74)));
    root.child(top);
    auto page=row().grow().min_h(px(0)).gap(0);
    auto side=col().w(px(compact?186:220)).shrink(0).bg(p.side).p(16).gap(8);
    side.child(label(tr("ESPAÇO DE TRABALHO","WORKSPACE"),11,p.dim,700));
    const char* pt[]={"Todas as ferramentas","Pacotes","Limpeza","Diagnóstico","Avançado"};
    const char* en[]={"All tools","Packages","Cleanup","Diagnostics","Advanced"};
    for(int i=0;i<5;i++)side.child(button(ui,tr(pt[i],en[i]),m.category==i?p.accentSoft:p.side,m.category==i?p.accent:p.ink,[i]{m.category=i;for(auto&t:tools)if(i==0||t.category==i){m.selected=t.id;break;}m.simulated=false;},43));
    side.child(spacer());
    side.child(panel(p).gap(6).p(12).child(label(tr("PROTECÇÃO ACTIVA","PROTECTION ACTIVE"),11,p.accent,700)).child(label(tr("Nesta prévia, as operações de manutenção são apenas simuladas.","In this preview, maintenance operations are simulation-only."),12,p.dim)));
    page.child(side);
    auto main=col().grow().min_w(px(0)).min_h(px(0)).p(20).gap(14).scroll_enabled(true).scroll_key("main");
    auto hero=col().rounded(15).bg_gradient(rgb(0x173d46),rgb(0x244d66),20).p(18).gap(7);
    hero.child(label(tr("CENTRO DE CONTROLO","CONTROL CENTER"),11,rgb(0x85e6d4),700));
    hero.child(label(tr("Um PC mais organizado. Sem surpresas.","A more organized PC. No surprises."),25,rgb(0xffffff),700));
    hero.child(label(tr("Analisa primeiro. As acções reais de manutenção continuam desactivadas.","Inspect first. Real maintenance actions stay disabled."),13,rgb(0xc3dce1)));
    main.child(hero);
    auto stats=row().gap(12);
    stats.child(metric(p,tr("MEMÓRIA DISPONÍVEL","AVAILABLE MEMORY"),m.ramOK?gib(m.ramFree):"—",m.ramOK?tr("Leitura local · sem alterações","Local read · no changes"):tr("Por medir","Not measured"),m.ramOK?m.ramFree/m.ramTotal:-1));
    stats.child(metric(p,tr("ESPAÇO LIVRE","FREE SPACE"),m.diskOK?gib(m.diskFree):"—",m.diskOK?tr("Unidade do Windows","Windows drive"):tr("Por medir","Not measured"),m.diskOK?m.diskFree/m.diskTotal:-1));
    stats.child(metric(p,tr("FERRAMENTAS","TOOLS"),"19",tr("Catálogo original SpeedDisc","Original SpeedDisc catalogue"),-1));
    main.child(stats);
    auto head=row().items_center().gap(8).child(label(tr("Oficina","Workbench"),21,p.ink,700)).child(spacer()).child(button(ui,tr("Ler sistema","Read system"),p.accentSoft,p.accent,measure).w(px(139)));
    main.child(head);
    if(m.measured&&!m.ramOK&&!m.diskOK)main.child(label(tr("Leitura indisponível neste ambiente. Nenhum valor inventado.","Read unavailable in this environment. No fabricated values."),12,p.dim));
    auto work=row().gap(12).h(px(410)).shrink(0);
    auto list=panel(p).p(12).gap(6).w(px(compact?270:325)).shrink(0).scroll_enabled(true).scroll_key("catalog");
    for(auto&t:tools){if(m.category&&m.category!=t.category)continue;
       auto item=col().rounded(9).bg(t.id==m.selected?p.accentSoft:p.card).border(1,t.id==m.selected?p.accent:p.line).p(10).gap(3).shrink(0);
       item.child(label(title(t),13,t.id==m.selected?p.accent:p.ink,650)).child(label(t.read_only?tr("Consulta","Inspect"):tr("Simulação apenas","Simulation only"),11,p.dim));
       item.on_click([id=t.id,&ui]{m.selected=id;m.simulated=false;ui.request_repaint();});list.child(item);
    }
    work.child(list);
    auto t=selected(); auto det=panel(p).grow().min_w(px(0)).scroll_enabled(true).scroll_key("detail");
    det.child(label(t.read_only?tr("01  /  CONSULTA","01  /  INSPECTION"):tr("02  /  MANUTENÇÃO","02  /  MAINTENANCE"),11,p.accent,700));
    det.child(label(title(t),23,p.ink,700)).child(label(detail(t),14,p.dim)).child(div().h(px(1)).bg(p.line));
    det.child(label(tr("Plano de execução","Execution plan"),15,p.ink,650));
    det.child(label(tr("1. Rever descrição e âmbito.\n2. Simular selecção sem executar comandos.\n3. A execução real ficará sujeita ao fluxo de confirmação original.","1. Review description and scope.\n2. Simulate selection without executing commands.\n3. Real execution will retain the original confirmation flow."),13,p.dim));
    det.child(button(ui,tr("Simular operação","Simulate operation"),p.accent,m.light?rgb(0xffffff):rgb(0x102723),[]{m.simulated=true;}).h(px(43)));
    if(m.simulated)det.child(col().bg(p.accentSoft).rounded(10).p(12).gap(5).child(label(tr("SIMULAÇÃO CONCLUÍDA","SIMULATION COMPLETE"),12,p.accent,700)).child(label(tr("0 acções reais · 0 ficheiros alterados · nenhum comando executado.","0 real actions · 0 files changed · no command executed."),13,p.ink)));
    work.child(det);main.child(work);
    main.child(label(tr("SpeedDisc · DanielPro  |  Edição experimental BamboUI · Catálogo original, sem ligação a privilégios administrativos.","SpeedDisc · DanielPro  |  Experimental BamboUI edition · Original catalogue, no administrator privilege integration."),11,p.dim));page.child(main);root.child(page);return root;
}
}
int main(int argc,char**argv){
    if(argc>1&&std::strcmp(argv[1],"--catalog-check")==0){
        if(std::size(tools)!=19||tools[2].id!=3)return 1;
        for(auto&t:tools)if(t.id<1||t.id>19||!*t.pt||!*t.en||!*t.pt_detail||!*t.en_detail)return 2;
        std::puts("19 catalogue entries; no maintenance command bridge.");return 0;
    }
    if(argc>2&&std::strcmp(argv[1],"--render")==0){
        auto e=Embedded::offscreen(Theme::dark(),view);if(!e)return 3;
        auto rgba=e->render(1280,800);if(rgba.size()!=1280u*800u*4)return 4;
        bool visible=false;for(size_t i=0;i<rgba.size();i+=4)if(rgba[i]||rgba[i+1]||rgba[i+2]){visible=true;break;}if(!visible){std::fputs("No rendered colour: GPU/headless path unavailable.\n",stderr);return 6;}
        std::ofstream f(argv[2],std::ios::binary);f<<"P6\n1280 800\n255\n";
        for(size_t i=0;i<rgba.size();i+=4)f.write(reinterpret_cast<const char*>(&rgba[i]),3);
        return f?0:5;
    }
    WindowOptions w;w.title="SpeedDisc | BamboUI";w.width=1280;w.height=800;w.size_limits.min_width=850;w.size_limits.min_height=620;
    return App::run(w,Theme::dark(),view);
}
