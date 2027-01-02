'use strict'
const $=s=>document.querySelector(s), page=$('#page'), dialog=$('dialog'), sheet=$('#sheet')
const paths={
 home:'M3 10l9-7 9 7v11h-6v-7H9v7H3z',disk:'M3 4h18v16H3zM7 9h10M7 14h3',memory:'M5 5h14v14H5zM9 9h6v6H9zM9 2v3m6-3v3M9 19v3m6-3v3M2 9h3m-3 6h3m14-6h3m-3 6h3',
 diagnostics:'M2 12h5l3-9 4 18 3-9h5',network:'M2 8q10-9 20 0M5 12q7-6 14 0M8 16q4-4 8 0M12 19v1',
 processes:'M4 20V9m5 11V4m6 16V11m5 9V6',commands:'M2 4h20v16H2zM6 9l3 3-3 3m6 0h5',
 history:'M3 12a9 9 0 1 1 3 7M3 5v7h7m2-5v6l4 2',settings:'M3 6h6m4 0h8M3 12h11m4 0h3M3 18h4m4 0h10M9 4v4m7 2v4m-7 2v4',
 end:'M12 2v9M6 5a9 9 0 1 0 12 0',arrow:'M3 12h18m-7-7 7 7-7 7',refresh:'M20 9a8.5 8.5 0 1 0 0 7m0-13v6h-6',
 moon:'M20 16A9 9 0 0 1 8 4a9 9 0 1 0 12 12',sun:'M7 12a5 5 0 1 0 10 0 5 5 0 1 0-10 0M12 2v2m0 16v2M2 12h2m16 0h2M5 5l1 1m12 12 1 1M5 19l1-1M18 6l1-1',
 lang:'M3 5h12M9 2v3m4 0Q12 14 4 17M6 9l6 6m1 6 4-11 5 11m-7-4h5',
 copy:'M8 8h12v13H8zM4 16H3V3h12v1',play:'M6 4l13 8-13 8z',shield:'M12 2l8 3v7q0 6-8 10-8-4-8-10V5zM8 12l3 3 5-6',file:'M5 3h9l5 5v13H5zM14 3v6h5M8 14h8m-8 3h6',
 'temp-estimate':'M3 5h7l2 3h9v12H3zM8 14h8', 'large-files':'M4 4h10l4 4v4M4 4v16h6m2-5a4 4 0 1 0 8 0 4 4 0 0 0-8 0m7 3 3 3'
}
function icon(k){
 const svg=document.createElementNS('http://www.w3.org/2000/svg','svg'),p=document.createElementNS(svg.namespaceURI,'path')
 svg.setAttribute('viewBox','0 0 24 24');svg.setAttribute('aria-hidden','true')
 p.setAttribute('d',paths[k]||paths.file);svg.append(p);return svg
}
function el(tag,css,...children){
 const node=document.createElement(tag);if(css)node.className=css
 node.append(...children.filter(x=>x!=null));return node
}
const txt=(tag,s)=>el(tag,'',s),row=(...kids)=>el('div','row',...kids)
function button(label,action,key,css){
 const b=el('button',css,key?icon(key):null,label);b.type='button';b.onclick=action;return b
}
let lang='pt',theme=matchMedia('(prefers-color-scheme:dark)').matches?'dark':'light',zoom=100,view='home',query='',filter='all'
let metrics,tasks=[],commands=[],historyList=[],busy=false,pending=0,saving=Promise.resolve(),closed=false
const tr=(pt,en)=>lang==='en'?en:pt
const labels=()=>({home:tr('Início','Home'),disk:tr('Armazenamento','Storage'),diagnostics:tr('Diagnóstico','Diagnostics'),commands:tr('Comandos','Commands'),history:tr('Histórico','History'),settings:tr('Definições','Settings'),end:tr('Encerrar','End session'),all:tr('Todos','All'),memory:tr('Memória e CPU','Memory & CPU'),system:tr('Sistema','System'),network:tr('Rede','Network')})
const normal=s=>s.toLowerCase().normalize('NFD').replace(/[\u0300-\u036f]/g,'')
async function api(name,data){
 const r=await fetch('api/'+name,data?{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(data)}:{})
 if(!r.ok)throw Error(String(r.status))
 return r.json()
}
const warn=s=>{$('#notice').textContent=s}
function size(){
 document.documentElement.style.fontSize=17*zoom/100+'px'
 $('#app').classList.toggle('compact',innerWidth<zoom*9.9)
 $('#app').classList.toggle('huge',innerWidth<zoom*2.72)
 document.body.classList.toggle('huge',innerWidth<zoom*2.72)
}
function save(){
 if(!metrics||metrics.demo)return
 const v={lang,theme,zoom}
 saving=saving.then(()=>api('preferences',v)).catch(()=>warn(tr('Não foi possível guardar as preferências.','Could not save preferences.')))
}
function scale(n){
 if(!Number.isInteger(n)||n<60||n>500)return
 zoom=n;size();save();if($('#zoom'))$('#zoom').value=n
}
addEventListener('resize',size)
addEventListener('keydown',e=>{
 if(!e.ctrlKey||e.altKey||!['+','=','-','0'].includes(e.key)||closed)return
 e.preventDefault();scale(e.key==='0'?100:Math.max(60,Math.min(500,zoom+(e.key==='-'?-5:5))))
})
function nav(to){
 view=to;query='';filter='all';warn('');draw();scrollTo(0,0)
 $('h1').focus({preventScroll:true})
}
function changeTheme(){theme=theme==='dark'?'light':'dark';save();draw()}
async function changeLang(){
 const next=lang==='pt'?'en':'pt'
 try{await catalogue(next);lang=next;save();draw()}catch{disconnected()}
}
function draw(){
 const l=labels()
 document.documentElement.lang=lang
 document.documentElement.classList.toggle('dark',theme==='dark')
 size()
 const n=$('nav');n.replaceChildren()
 for(const key of ['home','disk','diagnostics','commands','history','settings','end']){
  const b=button(l[key],()=>key==='end'?finish():nav(key),key)
  b.dataset.nav=key;if(view===key)b.setAttribute('aria-current','page')
  n.append(b)
 }
 $('h1').textContent=view==='home'?tr('Visão geral','Overview'):l[view]
 const dark=theme==='dark'
 $('#bar').replaceChildren(button(tr('EN','PT'),changeLang,'lang'),button(dark?tr('Claro','Light'):tr('Escuro','Dark'),changeTheme,dark?'sun':'moon'))
 $('#demo').hidden=!metrics?.demo
 $('#demo').textContent=tr('Demonstração · dados fictícios','Demo · fictional data')
 page.replaceChildren()
 if(view==='home')home()
 else if(view==='history')history()
 else if(view==='settings')settings()
 else cataloguePage()
}
function meter(label,r){
 const fmt=n=>(n/1073741824).toLocaleString(lang,{maximumFractionDigits:1})+' GiB'
 const bar=el('progress');bar.max=r.Total||1;bar.value=r.Free;bar.setAttribute('aria-label',label)
 return el('div','meter',row(txt('span',label),txt('strong',r.Total?fmt(r.Free)+' / '+fmt(r.Total):tr('Indisponível','Unavailable'))),r.Total?bar:null)
}
function home(){
 const featured=el('div','panel feature',el('small','',icon('diagnostics'),tr('ANÁLISE RÁPIDA','QUICK SCAN')),txt('h2',tr('Quanto espaço ocupam os temporários?','How much space do temporary files use?')),txt('p',tr('Estime o tamanho dos seus ficheiros em /tmp sem apagar nada.','Estimate the size of your files in /tmp without deleting anything.')),button(tr('Analisar agora','Scan now'),()=>run(byID('temp-estimate')),'arrow'))
 const pc=el('div','panel',row(txt('h3',tr('Este computador','This computer')),button(tr('Actualizar','Refresh'),async e=>{
  e.currentTarget.disabled=true;try{metrics=await api('overview');if(view==='home')draw()}catch{disconnected()}
 },'refresh')),meter(tr('Disco disponível','Disk available'),metrics.disk),meter(tr('RAM disponível','RAM available'),metrics.ram),el('div','metrics',icon('shield'),tr('Análise local · apenas leitura','Local analysis · read only')))
 page.append(el('div','hero',featured,pc),el('div','shortcuts',...['large-files','processes','network','commands'].map(id=>button(({ 'large-files':tr('Ficheiros grandes','Large files'),processes:tr('Processos','Processes'),network:labels().network,commands:labels().commands })[id],()=>id==='commands'?nav(id):run(byID(id)),id))))
 page.append(el('div','title',txt('h2',tr('Diagnósticos rápidos','Quick diagnostics')),txt('small',tr('Sem privilégios de administrador','No root access required'))),el('div','grid',...['disk','memory','processes','network'].map(id=>card(byID(id)))))
}
const byID=id=>tasks.find(t=>t.id===id)
function card(t){
 const b=button(tr('Analisar','Analyse'),()=>run(t));b.append(icon('arrow'))
 return el('article','card',row(el('span','tile',icon(t.id)),txt('small',labels()[t.category])),txt('h3',t.title),txt('p',t.detail),el('div','foot',b))
}
async function copy(t,b){
 const s=b.querySelector('span')
 try{
  await navigator.clipboard.writeText(t.command);s.textContent=tr('Copiado','Copied')
  setTimeout(()=>{s.textContent=tr('Copiar','Copy')},1800)
 }catch{
  const r=document.createRange();r.selectNodeContents(b.querySelector('code'));getSelection().removeAllRanges();getSelection().addRange(r)
  s.textContent=tr('Prima Ctrl+C','Press Ctrl+C')
 }
}
function command(t){
 const c=button(txt('code',t.command),()=>copy(t,c),'copy','copy')
 const live=txt('span',tr('Copiar','Copy'));live.setAttribute('aria-live','polite');c.append(live)
 const b=button(tr('Executar','Run'),()=>run(t),'play');b.disabled=t.missing
 return el('article','command',row(c,b),txt('p',t.detail),t.missing?el('p','warn',tr('Utilitário em falta · ','Missing utility · ')+t.command.split(' ')[0]):null)
}
function cataloguePage(){
 const cmd=view==='commands',list=cmd?commands:tasks.filter(t=>t.category===view)
 const search=el('input');search.type='search';search.value=query;search.placeholder=tr('Pesquisar por nome ou função','Search by name or purpose');search.setAttribute('aria-label',search.placeholder)
 const out=el('div',cmd?'list':'grid'),count=el('small'),chips=el('div','controls')
 count.setAttribute('aria-live','polite')
 function update(){
  const found=list.filter(t=>(!cmd||filter==='all'||t.category===filter)&&normal(t.title+' '+t.detail+' '+t.command).includes(normal(query.trim())))
  count.textContent=found.length+' / '+list.length
  out.replaceChildren(...found.map(cmd?command:card))
  if(!found.length)out.append(el('p','empty',tr('Sem resultados. Altere a pesquisa ou o filtro.','No matches. Try another search or filter.')))
  for(const b of chips.children)b.setAttribute('aria-pressed',String(b.dataset.tab===filter))
 }
 search.oninput=()=>{query=search.value;update()}
 if(cmd){
  page.append(txt('p',tr('Clique no comando para copiar. «Executar» mostra o resultado aqui, sem sudo.','Click a command to copy. Run shows the output here without sudo.')))
  for(const id of ['all','disk','memory','system','network']){
   const b=button(labels()[id],()=>{filter=id;update()});b.dataset.tab=id;chips.append(b)
  }
 }
 page.append(el('div','tools',search,button(tr('Limpar','Clear'),()=>{query=search.value='';filter='all';update();search.focus()}),count),chips,el('div','title'),out);update()
}
function settings(){
 const input=el('input');input.type='number';input.min=60;input.max=500;input.value=zoom;input.id='zoom';input.setAttribute('aria-label',tr('Percentagem','Percentage'))
 function apply(){input.required=true;if(input.reportValidity())scale(input.valueAsNumber)}
 input.onkeydown=e=>{if(e.key==='Enter')apply()}
 page.append(el('div','settings',el('div','panel',txt('h2',tr('Escala da interface','Interface scale')),txt('p',tr('De 60% a 500%. Ctrl + e Ctrl − ajustam a escala. Ctrl 0 repõe 100%.','From 60% to 500%. Ctrl + and Ctrl − adjust zoom. Ctrl 0 restores 100%.')),el('div','controls',button('−',()=>scale(Math.max(60,zoom-5))),input,'%',button('+',()=>scale(Math.min(500,zoom+5))),button(tr('Aplicar','Apply'),apply,null,'primary'),button('100%',()=>scale(100)))),
 el('div','panel',txt('h2','SpeedDisc Linux '+metrics.version),txt('p',tr('Os dados dos relatórios ficam nesta sessão. A sessão termina após 30 minutos de inactividade. Apenas o idioma, o tema e a escala são guardados nas preferências.','Reports stay in this session. The session expires after 30 idle minutes. Only language, theme and zoom are saved in preferences.')),button(labels().end,finish,'end'))))
}
function history(){
 page.append(txt('p',tr('Últimos oito resultados desta sessão.','Last eight results from this session.')))
 for(const r of historyList){
  const b=button(r.title,()=>result(r),r.cmd?'commands':'file','history')
  b.append(txt('small',r.status+' · '+r.time));page.append(b)
 }
 if(!historyList.length)page.append(el('div','title',txt('p',tr('Ainda não executou nenhuma análise.','No analyses yet.'))))
}
function modal(title,...kids){
 const heading=txt('h2',title);heading.id='heading'
 sheet.replaceChildren(heading,...kids)
 if(!dialog.open)dialog.showModal()
 dialog.scrollTop=0
}
const dismiss=()=>button(tr('Fechar','Close'),()=>dialog.close())
dialog.oncancel=e=>{if(busy)e.preventDefault()}
function result(r){
 const table=el('dl')
 for(const x of r.rows)table.append(el('div','',txt('dt',x.label),txt('dd',x.value)))
 const downloads=['txt','pdf'].map(format=>{
  const a=el('a','',icon('file'),format.toUpperCase());a.href='api/report?id='+encodeURIComponent(r.id)+'&format='+format;a.download='';return a
 })
 modal(r.title,txt('p',r.status+' · '+r.duration),r.cmd?txt('pre',r.rows.map(x=>x.value).join('\n')):table,txt('small',tr('Reveja nomes, endereços e caminhos antes de partilhar o relatório.','Review names, addresses and paths before sharing reports.')),row(el('div','controls',...downloads),dismiss()))
}
async function run(t){
 if(busy||t.missing)return
 busy=true
 modal(t.title,txt('p',tr('A analisar…','Analysing…')),el('progress'))
 try{
  const r=await api('run',{id:t.id,lang});r.cmd=t.id.startsWith('cmd-');r.time=new Date().toLocaleTimeString(lang)
  historyList.unshift(r);historyList.length=Math.min(8,historyList.length)
  if(view==='history')history()
  result(r)
 }catch(e){modal(t.title,txt('p',e.message==='409'?tr('Já existe uma análise em curso.','Another analysis is in progress.'):tr('Não foi possível concluir. Se a sessão expirou, volte a abrir o SpeedDisc.','Unable to finish. If your session expired, reopen SpeedDisc.')),dismiss())}
 finally{busy=false}
}
function finish(){
 modal(tr('Encerrar sessão?','End session?'),txt('p',tr('Os relatórios não guardados deixarão de estar disponíveis.','Unsaved reports will no longer be available.')),row(dismiss(),button(labels().end,async()=>{
  try{await saving;await api('close',{});closed=true;dialog.close();document.body.replaceChildren(el('main','',txt('h1','SpeedDisc'),txt('p',tr('Sessão encerrada. Pode fechar este separador.','Session ended. You can close this tab.'))))}
  catch{modal('SpeedDisc',txt('p',tr('Não foi possível encerrar a sessão.','Could not end the session.')),dismiss())}
 },'end','primary')))
}
async function catalogue(locale){
 const both=await Promise.all(['tasks','commands'].map(k=>api(k+'?lang='+locale)));[tasks,commands]=both
}
function disconnected(){
 warn(tr('Sem ligação à aplicação local. Se a sessão expirou, reabra o SpeedDisc.','Local app unavailable. If your session expired, reopen SpeedDisc.'))
 page.replaceChildren(button(tr('Tentar novamente','Retry'),start,'refresh'))
}
async function start(){
 try{
  warn('');metrics=await api('overview')
  const prefs=metrics.demo?null:await api('preferences').catch(()=>null)
  if(prefs){lang=prefs.lang;theme=prefs.theme;zoom=prefs.zoom}
  await catalogue(lang);draw()
 }catch{disconnected()}
}
start()
