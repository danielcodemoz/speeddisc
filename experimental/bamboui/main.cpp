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
#define NOMINMAX
#include <windows.h>
#endif
using namespace bamboo;
namespace {
struct Model {
    bool en=false, light=true, measured=false, simulated=false;
    int category=1, selected=3;
    double ramTotal=0, ramFree=0, diskTotal=0, diskFree=0;
    bool ramOK=false,diskOK=false;
} m;
std::filesystem::path assetDir;
std::string logoPath;
struct Palette {Color bg,side,card,line,ink,dim,accent,soft,accentInk,gold,heroA,heroB;};
Palette palette() {
    if(m.light) return {rgb(0xf5f1e9),rgb(0x10382d),rgb(0xfbF8f0),rgb(0xd9d0c1),rgb(0x142d24),rgb(0x505951),rgb(0x155640),rgb(0xe7eddb),rgb(0xffffff),rgb(0xc28b39),rgb(0xf5f1e9),rgb(0xede6d7)};
    return {rgb(0x151e1b),rgb(0x0e3025),rgb(0x202c25),rgb(0x3d4c41),rgb(0xf5f0e5),rgb(0xbbc7b8),rgb(0x9ed9b4),rgb(0x304739),rgb(0x10291d),rgb(0xeeb86b),rgb(0x151e1b),rgb(0x29372c)};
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
const char* iconColor(){return m.light?"#155640":"#9ed9b4";}
Element brand(const Palette& p) {
    if(!logoPath.empty()) return div().size(px(76),px(76)).shrink(0).image_path(logoPath);
    return div().size(px(76),px(76)).rounded(14).bg(rgb(0x106b60)).items_center().justify_center().child(label("SD",21,rgb(0xffffff),800));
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
    m.category=cat;m.simulated=false;
    if(cat==0){m.selected=3;return;}
    for(auto &t:tools)if(t.category==cat){m.selected=t.id;return;}
}
Element selectCard(Ui& ui,const Palette& p,const Tool& t,float h,float width){
    const bool active=t.id==m.selected;
    auto card=col().w(px(width)).h(px(h)).shrink(0).rounded(13).p(14).gap(12).bg(active?p.soft:p.card).border(active?2:1,active?p.accent:p.line);
    auto iconBox=div().size(px(66),px(66)).rounded(14).bg(active?(m.light?rgb(0xdce6cd):rgb(0x41614c)):(m.light?rgb(0xeee7d9):rgb(0x2c3b30))).items_center().justify_center();
    const int ic=t.id==1?2:t.id==2?4:t.id==3?3:t.id==4?1:t.category;
    iconBox.child(icon(navIcon(ic),iconColor(),39));
    card.child(row().items_center().justify_center().child(iconBox));
    card.child(label(title(t),22,p.ink,730).w(pct(100)).text_align(TextAlign::Center));
    card.child(label(shortDescription(t.id),16,p.dim).w(pct(100)).text_align(TextAlign::Center));
    card.child(spacer());
    auto state=row().items_center().justify_center().gap(5);
    state.child(icon(active?"<circle cx=\"12\" cy=\"12\" r=\"9\"/><circle cx=\"12\" cy=\"12\" r=\"4\"/>":"<circle cx=\"12\" cy=\"12\" r=\"9\"/>",active?iconColor():(m.light?"#837e72":"#b0c2ac"),20));
    state.child(label(active?tr("Seleccionado","Selected"):tr("Seleccionar","Select"),16,active?p.accent:p.dim,600));
    card.child(state);
    card.on_click([id=t.id,&ui]{m.selected=id;m.simulated=false;ui.request_repaint();});
    return card;
}
Element systemFact(const Palette& p,int kind,std::string value,const char* labelText){
    const char* path=kind==0?"<rect x=\"3\" y=\"5\" width=\"18\" height=\"13\" rx=\"2\"/><path d=\"M8 21h8m-4-3v3\"/>":kind==1?"<rect x=\"3\" y=\"6\" width=\"18\" height=\"12\" rx=\"2\"/><path d=\"M7 10v4m5-4v4m5-4v4M7 18v3m5-3v3m5-3v3\"/>":"<rect x=\"3\" y=\"4\" width=\"18\" height=\"16\" rx=\"3\"/><path d=\"M3 14h18m-5 3h2\"/>";
    auto rowel=row().items_center().gap(10).grow().min_w(px(0));
    rowel.child(icon(path,iconColor(),26));rowel.child(col().gap(4).grow().min_w(px(0)).child(label(labelText,15,p.dim,600)).child(label(value,20,p.ink,700)));
    return rowel;
}
Element view(Ui& ui) {
    const auto p=palette();bool stacked=ui.width()<1080;bool wide=ui.width()>=1250;
    const char* pt[]={"Início","Pacotes","Limpeza","Diagnóstico","Avançado"};
    const char* en[]={"Home","Packages","Cleanup","Diagnostics","Advanced"};
    auto root=row().size_full().bg(p.bg);
    // Narrow rail, like the approved Focus concept. Tabs have full text for clarity.
    auto rail=col().w(px(74)).shrink(0).bg(p.side).gap(13).p(10).items_center();
    rail.child(div().h(px(22)));
    for(int i=0;i<5;i++){
      auto item=div().size(px(52),px(54)).rounded(12).bg(m.category==i?rgb(0x32765a):p.side).items_center().justify_center().child(icon(navIcon(i),"#f4ecd9",30));
      item.on_click([i,&ui]{selectCategory(i);ui.request_repaint();});rail.child(item);
    }
    rail.child(spacer());
    rail.child(div().size(px(50),px(50)).rounded(12).bg(rgb(0x285b43)).items_center().justify_center().child(icon("<path d=\"m12 3 8 4v5c0 5-8 9-8 9s-8-4-8-9V7l8-4Z\"/><path d=\"m9 12 2 2 4-4\"/>","#f4ecd9",28)));
    rail.child(div().h(px(6)));root.child(rail);
    auto main=col().grow().min_w(px(0)).min_h(px(0)).p(stacked?16:24).gap(17).scroll_enabled(true).scroll_key("focus-main");
    auto hero=row().items_center().gap(16).p(8).rounded(16).bg_gradient(p.heroA,p.heroB,0);
    hero.child(brand(p));hero.child(col().grow().min_w(px(0)).gap(1).child(label("SpeedDisc",wide?46:41,p.ink,800)).child(label(tr("DanielPro · Oficina portátil","DanielPro · Portable workbench"),20,p.dim,500)));
    if(wide) hero.child(div().w(px(1)).h(px(62)).bg(p.line)).child(label(tr("FOCUS / MANUTENÇÃO","FOCUS / MAINTENANCE"),15,p.dim,650));
    hero.child(spacer()).child(button(ui,m.en?"PT":"EN",p.soft,p.accent,[]{m.en=!m.en;}).w(px(66))).child(button(ui,m.light?tr("Escuro","Dark"):tr("Claro","Light"),p.card,p.ink,[]{m.light=!m.light;}).w(px(89)));
    main.child(hero);
    auto sys=row().items_center().rounded(12).p(14).gap(14).bg(p.card).border(1,p.line);
    if(!stacked){sys.child(systemFact(p,0,tr("Só consulta","Read only"),tr("Sistema","System"))).child(div().w(px(1)).h(px(44)).bg(p.line));}
    sys.child(systemFact(p,1,m.ramOK?gib(m.ramFree):"—",tr("Memória disponível","Available memory")))
       .child(div().w(px(1)).h(px(44)).bg(p.line)).child(systemFact(p,2,m.diskOK?gib(m.diskFree):"—",tr("Disco livre","Free disk")))
       .child(button(ui,tr("Ler sistema","Read system"),p.accent,p.accentInk,measure).w(px(142)));
    main.child(sys);
    if(m.measured&&!m.ramOK&&!m.diskOK)main.child(label(tr("Leitura indisponível neste ambiente.","Read unavailable in this environment."),16,p.dim));
    auto body=(stacked?col():row()).gap(18).shrink(0);
    const float contentWidth=ui.width()-74.0f-2.0f*(stacked?16.0f:24.0f);
    const float detailWidth=wide?335.0f:310.0f;
    const float workWidth=stacked?contentWidth:contentWidth-detailWidth-18.0f;
    auto workspace=col().w(px(workWidth)).shrink(0).min_w(px(0)).gap(13);
    auto tabs=row().gap(7);
    for(int i=1;i<=4;i++)tabs.child(button(ui,tr(pt[i],en[i]),m.category==i?p.accent:p.card,m.category==i?p.accentInk:p.ink,[i]{selectCategory(i);}).grow().min_w(px(0)));
    workspace.child(tabs);
    workspace.child(label(tr(pt[m.category],en[m.category]),34,p.ink,760));
    workspace.child(label(tr("Escolhe uma ferramenta para simular a operação.","Choose a tool to simulate the operation."),18,p.dim));
    std::vector<const Tool*> shown;for(auto &t:tools)if(m.category==0||t.category==m.category)shown.push_back(&t);
    const int columns=wide?4:2;
    const float cardWidth=(workWidth-11.0f*(columns-1))/columns;
    for(size_t i=0;i<shown.size();i+=columns){
      auto cards=row().gap(11);
      size_t count=std::min(size_t(columns),shown.size()-i);
      for(size_t j=0;j<count;j++)cards.child(selectCard(ui,p,*shown[i+j],wide?286:250,cardWidth));
      for(size_t j=count;j<size_t(columns);j++)cards.child(div().w(px(cardWidth)).shrink(0));
      workspace.child(cards);
    }
    workspace.child(button(ui,tr("Simular operação","Simulate operation"),p.accent,p.accentInk,[]{m.simulated=true;},54));
    workspace.child(label(tr("Prévia segura: nenhum comando de manutenção será executado.","Safe preview: no maintenance command will run."),16,p.dim));
    body.child(workspace);
    const auto t=selected();auto det=panel(p).gap(14).p(20);
    if(stacked)det.w(pct(100));else det.w(px(detailWidth)).shrink(0);
    det.child(label(tr("Detalhes da ferramenta","Tool details"),25,p.ink,730));
    auto titleRow=row().items_center().gap(12);
    titleRow.child(div().size(px(56),px(56)).rounded(12).bg(p.soft).items_center().justify_center().child(icon(navIcon(t.id==3?3:t.category),iconColor(),32)));
    titleRow.child(col().grow().min_w(px(0)).gap(4).child(label(title(t),23,p.ink,730)).child(label(t.read_only?tr("Consulta","Inspection"):tr("Simulação","Simulation"),16,p.accent,600)));
    det.child(titleRow).child(label(detail(t),18,p.dim)).child(div().h(px(1)).bg(p.line));
    det.child(label(tr("Plano de simulação","Simulation plan"),21,p.ink,700));
    for(auto line:{tr("Rever a descrição da ferramenta","Review the tool description"),tr("Verificar a selecção","Confirm the selected tool"),tr("Nenhuma alteração real","No actual system changes")}){
      det.child(row().items_center().gap(10).child(icon("<rect x=\"3\" y=\"3\" width=\"18\" height=\"18\" rx=\"3\"/><path d=\"m7 12 3 3 7-7\"/>",iconColor(),23)).child(label(line,17,p.ink)));
    }
    auto note=col().bg(p.soft).rounded(10).p(12).gap(6);
    note.child(label(m.simulated?tr("Simulação concluída","Simulation complete"):tr("Modo seguro activo","Safe mode is active"),18,p.accent,700));
    note.child(label(m.simulated?tr("0 operações reais, 0 ficheiros modificados.","0 real operations, 0 files modified."):tr("A manutenção permanece desactivada nesta prévia.","Maintenance remains disabled in this preview."),16,p.dim));
    det.child(note);body.child(det);main.child(body);
    main.child(label(tr("SpeedDisc · DanielPro  |  Prévia BamboUI — Focus","SpeedDisc · DanielPro  |  BamboUI preview — Focus"),14,p.dim));root.child(main);return root;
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
    WindowOptions w;w.title="SpeedDisc | Focus";w.width=1400;w.height=900;w.size_limits.min_width=850;w.size_limits.min_height=620;
    w.app.app_id="dev.danielpro.speeddisc.preview";w.app.wm_class="SpeedDiscPreview";w.app.desktop.name="SpeedDisc";w.app.install_user_desktop=false;
    std::ifstream ico(assetDir/"speeddisc.ico",std::ios::binary);if(ico)w.app.icon.ico.assign(std::istreambuf_iterator<char>(ico),{});
    return App::run(w,Theme::light(),view);
}
