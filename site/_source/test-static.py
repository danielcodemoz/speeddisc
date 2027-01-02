from pathlib import Path
from html.parser import HTMLParser
from urllib.parse import urlparse,unquote
import ast,json,hashlib,re
root=Path(__file__).resolve().parents[1]
class Parse(HTMLParser):
 def __init__(self):super().__init__();self.ids=[];self.links=[];self.assets=[];self.lang=None;self.h1=0;self.platforms={};self.console_downloads=[]
 def handle_starttag(self,tag,attrs):
  a=dict(attrs)
  if 'id' in a:self.ids.append(a['id'])
  if tag=='a' and 'href'in a:self.links.append(a['href'])
  if tag=='a' and 'windows-console-download' in a.get('class','').split():
   self.console_downloads.append(a.get('href'))
  if tag=='a' and 'platform-download' in a.get('class','').split():
   for name in ('windows','linux'):
    if 'platform-'+name in a['class'].split():
     assert name not in self.platforms
     self.platforms[name]=a.get('href')
  if tag in ['script','img'] and a.get('src'):self.assets.append(a['src'])
  if tag=='link' and a.get('rel') in ['stylesheet','icon','preload']:self.assets.append(a['href'])
  if tag=='html':self.lang=a.get('lang')
  if tag=='h1':self.h1+=1
FRIENDLY_ROUTES={path:root/(path.lstrip('/')+'.html') for path in ["/comandos","/en/guides/disk-full","/en/guides/printer-not-printing","/en/guides/school-pc-preparation","/en/guides/slow-startup","/en/guides/wifi-no-internet","/guias/arranque-lento","/guias/disco-cheio","/guias/impressora-nao-imprime","/guias/preparar-pc-escolar","/guias/wifi-sem-internet"]}
pages=[root/'index.html',root/'en/index.html',root/'comandos.html',*root.glob('guias/*.html'),*root.glob('en/guides/*.html')];errors=[];parsed={}
for p in pages:
 d=Parse();d.feed(p.read_text(encoding="utf-8"));parsed[p]=d
 if d.h1!=1:errors.append(f'{p}: h1 count {d.h1}')
 if len(d.ids)!=len(set(d.ids)):errors.append(f'{p}: duplicate ids')
 for asset in d.assets:
  target=root/urlparse(asset).path.lstrip('/')
  if not target.exists():errors.append(f'Missing asset {asset}')
for p,d in parsed.items():
 for link in d.links:
  u=urlparse(link)
  if u.scheme or u.netloc:continue
  path=u.path
  target=(root/path.lstrip('/')) if path.startswith('/') else p.parent/path
  if path in FRIENDLY_ROUTES:target=FRIENDLY_ROUTES[path]
  if not path:target=p
  if target.is_dir():target/= 'index.html'
  if not target.exists():errors.append(f'Missing link {link} from {p.name}')
  if u.fragment and target in parsed and unquote(u.fragment) not in parsed[target].ids:errors.append(f'Missing anchor {link}')
for route,target in FRIENDLY_ROUTES.items():
 assert target.is_file(),route
 html=target.read_text(encoding='utf-8')
 assert f'https://speeddisc.danielpro.dev{route}' in html,route
 assert not any(link.startswith(tuple(r+'.html' for r in FRIENDLY_ROUTES)) for link in parsed[target].links),route
assert all('.html' not in link for page in parsed.values() for link in page.links if any(link.startswith(route) for route in FRIENDLY_ROUTES))
sitemap=(root/'sitemap.xml').read_text(encoding='utf-8')
assert all(f'<loc>https://speeddisc.danielpro.dev{r}</loc>' in sitemap and f'{r}.html</loc>' not in sitemap for r in FRIENDLY_ROUTES)
build=ast.parse((root/'_source/build.py').read_text(encoding='utf-8'))
def setting(name):
 return next(ast.literal_eval(n.value) for n in build.body if isinstance(n,ast.Assign) and any(isinstance(t,ast.Name) and t.id==name for t in n.targets))
linux_asset=setting('LINUX_RELEASE_URL')
win_gui=setting('WINDOWS_GUI_RELEASE_URL')
assert re.fullmatch(r'https://github\.com/danielcodemoz/speeddisc/releases/download/windows-focus-v\d+\.\d+\.\d+/SpeedDisc-Setup-Focus\.exe',win_gui)
if linux_asset is not None:
 assert re.fullmatch(r'https://github\.com/danielcodemoz/speeddisc/releases/download/linux-v[^/]+/SpeedDisc-Linux-amd64\.tar\.gz',linux_asset)
for p in [root/'index.html',root/'en/index.html']:
 for alias in ['fazer','pacotes','correr','smartscreen','limites','obter','kits','main']:
  assert alias in parsed[p].ids,alias
 assert parsed[p].platforms=={'windows':win_gui,'linux':'#linux-edition'}
 assert parsed[p].console_downloads==['https://github.com/danielcodemoz/speeddisc/releases/download/v0.4.0/SpeedDisc.exe']
 assert 'linux-edition' in parsed[p].ids
 homepage=p.read_text(encoding='utf-8')
 pt=parsed[p].lang=='pt-PT'
 for asset in ('speeddisc','commands'):
  assert f"/assets/{asset}-033-{'pt' if pt else 'en'}.webp" in homepage
 assert 'speeddisc-console.png' not in homepage and '500%' in homepage and ('68 comandos' if pt else '68 commands') in homepage
 assert linux_asset and 'linux-v0.3.3/' in linux_asset
 for name in ['SpeedDisc-Linux-amd64.deb','SpeedDisc-Linux-x86_64.AppImage','SpeedDisc-Linux-amd64.tar.gz','SHA256SUMS.txt']:
  assert parsed[p].links.count(linux_asset.rsplit('/',1)[0]+'/'+name)==1
 assert ('32 comandos Linux' if pt else '32 Linux commands') in homepage
 assert 'linux-commands-'+('pt' if pt else 'en')+'.webp' in homepage
 assert 'linux-v0.1.0-preview' not in homepage
 for disclosure in (('Descarregar SpeedDisc 0.3.3','Consola estável v0.4.0','SpeedDisc para Windows','TXT ou PDF','sem assinatura digital','SHA-256') if pt else ('Download SpeedDisc 0.3.3','Stable console v0.4.0','SpeedDisc for Windows','TXT or PDF','Unsigned installer','SHA-256')):
  assert disclosure in homepage,disclosure
 assert 'id="codigo-aberto"' in homepage and 'id="oss-title"' in homepage
 assert 'https://github.com/danielcodemoz/speeddisc"' in homepage
 assert ('Código SpeedDisc aberto (Licença MIT)' in homepage and 'O código SpeedDisc está no GitHub' in homepage and 'bibliotecas e activos de terceiros' in homepage) if pt else ('SpeedDisc source is open (MIT License)' in homepage)
 assert 'apoiar.js' in homepage and 'data-apoiar-open' in homepage
 assert parsed[p].assets.count('/win-guide.js?v=2')==1
 assert parsed[p].assets.count('/win-guide.css?v=1')==1
 assert 'Content-Security-Policy' in homepage
for filename, expected in json.loads((root/'_source/legacy-sha256.json').read_text(encoding="utf-8")).items():
 assert hashlib.sha256((root/filename).read_bytes()).hexdigest()==expected,filename
commands=[json.loads(value) for value in re.findall(r'\bcmd:\s*("(?:\\.|[^"\\])*")',(root/'comandos.js').read_text(encoding="utf-8"))]
assert len(commands)==len(set(commands))==68 and all(not any(c in x for c in "\r\n") for x in commands)
assert hashlib.sha256(json.dumps(commands,ensure_ascii=False,separators=(',',':')).encode()).hexdigest()=='e96d24ec9aade48b91b580867d1c4de107d2a288f416dc8fbf368b725e98a009'
rel=json.loads((root/'release-verification.json').read_text(encoding="utf-8"));assert all(x['matches_github_digest'] for x in rel['assets'])
report={'pages_checked':len(pages),'broken_links_or_assets':errors,'legacy_files_unchanged':True,'legacy_anchor_aliases_present':True,'release_assets_verified':len(rel['assets']),'original_cmd_templates_preserved':len(commands)}
with (root/'_source/static-test-results.json').open("w", encoding="utf-8", newline="\n") as out: out.write(json.dumps(report,indent=2))
print(json.dumps(report,indent=2));assert not errors
