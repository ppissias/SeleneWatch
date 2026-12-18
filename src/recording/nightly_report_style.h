#pragma once

// Shared offline HTML report styling, selenewatch: link helpers, and nightly-report
// layout assets used by both nightly_report.cpp and flash_photometry.cpp so both
// reports stay visually and functionally consistent without network dependencies.

#include <QtCore/QString>
#include <QtCore/QUrl>

inline QString reportUrlEncode(const QString& path)
{
    return QString::fromLatin1(QUrl::toPercentEncoding(path, "/"));
}

inline QString reportFileLinkHtml(const QString& href, const QString& title)
{
    return "<a href=\"" + reportUrlEncode(href) + "\" target=\"_blank\" rel=\"noopener\">" + title.toHtmlEscaped() + "</a> ";
}

// Feature-46: a link the report's script turns into selenewatch:open or
// selenewatch:show, so the file opens in its own program instead of being
// downloaded. Without the script it stays a plain link.
inline QString reportOpenLinkHtml(const QString& href, const QString& action, const QString& title)
{
    const QString tip = action == "show" ? "Shows the file in Explorer, through SeleneWatch. The browser asks first."
                                         : "Opens the file with its program, through SeleneWatch. The browser asks first.";
    return "<a data-open='" + action + "' target=\"_blank\" rel=\"noopener\" title='" + tip + "' href=\""
        + reportUrlEncode(href) + "\">" + title.toHtmlEscaped() + "</a> ";
}

// Batch-report variant for opening or showing a source SER/AVI recording via
// selenewatch:open/show, carrying the relative path to batch_summary.json so
// SeleneWatch can verify the file belongs to that batch.
inline QString reportBatchOpenLinkHtml(const QString& localPath, const QString& batchSummaryHref,
    const QString& action, const QString& title)
{
    const QString tip = action == "show" ? "Shows the recording in Explorer, through SeleneWatch. The browser asks first."
                                         : "Opens the recording with its program (e.g. SER Player), through SeleneWatch. The browser asks first.";
    const QString fileUrl = QString::fromLatin1(QUrl::fromLocalFile(localPath).toEncoded());
    return "<a data-open='" + action + "' data-batch=\"" + reportUrlEncode(batchSummaryHref) + "\" target=\"_blank\" "
        "rel=\"noopener\" title='" + tip + "' href=\"" + fileUrl.toHtmlEscaped() + "\">" + title.toHtmlEscaped() + "</a> ";
}

constexpr auto reportOpenLinksHint =
    "<p class='hint'><b>Open SER</b> and <b>Show in folder</b> go through SeleneWatch, so the file opens in its own "
    "program instead of being downloaded. The browser asks first. They work on the computer where SeleneWatch last ran.</p>";

constexpr auto reportBatchOpenLinksHint =
    "<p class='hint'><b>Open SER / Open AVI</b> and <b>Show in folder</b> go through SeleneWatch, so the recording opens in its own "
    "program (such as SER Player) instead of being downloaded. The browser asks first. They work on the computer where SeleneWatch last ran.</p>";

// Feature-46: SeleneWatch opens these files in their own programs.
constexpr auto reportOpenLinksJs = R"JS(document.querySelectorAll('a[data-open]').forEach(a=>{
  const batch=a.dataset.batch?'&batch='+encodeURIComponent(new URL(a.dataset.batch,location.href).href):'';
  a.href='selenewatch:'+a.dataset.open+'?file='+encodeURIComponent(new URL(a.getAttribute('href'),location.href).href)+batch;
});)JS";

// Base visual theme shared by both the nightly report and lunar flash candidate pages.
constexpr auto reportBaseCss = R"CSS(
:root{color-scheme:dark;--bg:#101822;--panel:#192632;--ink:#eff4f5;--muted:#afc3ca;--line:#344954;--accent:#86e0c4}
*{box-sizing:border-box}html{scroll-behavior:smooth}body{margin:0;background:var(--bg);color:var(--ink);font:16px/1.5 "Segoe UI",system-ui,sans-serif}
main{max-width:1320px;margin:auto;padding:40px clamp(16px,4vw,56px)}header{border-top:3px solid var(--accent);padding:24px 0 8px}
.brand{letter-spacing:.16em;font-size:.75rem;font-weight:700;color:var(--accent)}h1{font:normal clamp(2.8rem,6vw,5rem)/1.06 Georgia,serif;margin:14px 0 0}
header p,.hint,.ends,#count{color:var(--muted)}h2{font:normal 2rem Georgia,serif;margin:0 0 18px}h3{font-size:.96rem}
.stats{display:grid;grid-template-columns:repeat(auto-fit,minmax(140px,1fr));gap:1px;background:var(--line);border:1px solid var(--line);border-radius:8px;overflow:hidden}
.stats div{background:var(--panel);padding:14px;color:var(--muted);font-size:.86rem}.stats strong{display:block;font-size:1.5rem;color:var(--ink);font-variant-numeric:tabular-nums}
a,summary{color:var(--accent)}a:focus-visible,button:focus-visible,summary:focus-visible,select:focus-visible{outline:2px solid white;outline-offset:2px}
nav,footer,.tools,.row,.ends{display:flex;gap:16px;align-items:center;flex-wrap:wrap}nav{padding:18px 0;border-bottom:1px solid var(--line)}
section{padding:30px 0;border-bottom:1px solid var(--line);scroll-margin:15px}.ends,.row{justify-content:space-between}.ends,.hint{font-size:.83rem}
.tools{margin:0 0 18px}button,select{font:inherit;color:var(--ink);background:var(--panel);border:1px solid var(--line);border-radius:5px;padding:3px 9px}
footer{border-top:1px solid var(--line);padding-top:10px;font-size:.86rem}[hidden]{display:none!important}
.configGrid{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,300px),1fr));gap:16px}
.configCard{background:var(--panel);border:1px solid var(--line);border-radius:10px;padding:16px 18px}
.configCard h3{margin:0 0 10px;font-size:.98rem;color:var(--accent)}
.kv{width:100%;border-collapse:collapse;font-size:.86rem}
.kv th{text-align:left;color:var(--muted);font-weight:500;padding:4px 10px 4px 0;vertical-align:top;white-space:nowrap}
.kv td{color:var(--ink);padding:4px 0;overflow-wrap:anywhere}
.kv tr+tr th,.kv tr+tr td{border-top:1px solid rgba(52,73,84,.55)}
.warn{color:#f78c6b;font-weight:600}
.guideChart,.plotCard{background:#0c141d;border:1px solid var(--line);border-radius:10px;padding:12px 14px;margin:16px 0 8px}
)CSS";

// Nightly-report-only styles layered on top of reportBaseCss. Shared by the
// CLI batch report and meteor review too, so every finding card looks the same.
constexpr auto reportNightlyCss = R"CSS(
nav{position:sticky;top:0;background:var(--bg);z-index:20}
.flashFilters{display:flex;flex-wrap:wrap;gap:8px;margin:18px 0 12px}
.flashFilters button{cursor:pointer;padding:7px 12px;border-radius:8px}
.flashFilters b{margin-left:6px;font-variant-numeric:tabular-nums}
.flashFilters button:hover{border-color:var(--accent)}
.flashFilters button[aria-pressed=true]{background:var(--accent);color:var(--bg);border-color:var(--accent)}
.ruler{position:relative;background:var(--line);height:16px;margin:14px 6px 6px;border-radius:3px}
.ruler a{position:absolute;top:-3px;bottom:-3px;width:4px;background:var(--accent);transform:translateX(-50%)}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(min(100%,460px),1fr));gap:16px;align-items:start}article{background:var(--panel);border:1px solid var(--line);border-radius:10px;overflow:hidden;scroll-margin:12px}
.picture{display:block;background:#080d11}.picture img{width:100%;aspect-ratio:1.9;object-fit:contain;display:block}.body{padding:14px 16px}.row h3{margin:0}.actions{display:flex;gap:8px;align-items:center}.gifToggle{cursor:pointer}.gifToggle[aria-pressed=true]{color:var(--accent);border-color:var(--accent)}.gifToggle{font-size:.82rem;padding:2px 8px}.cardGif{background:#080d11;border-top:1px solid var(--line)}.cardGif img{width:100%;max-height:360px;object-fit:contain;display:block}
.tag{border:1px solid var(--line);padding:2px 6px;border-radius:4px;font-size:.8rem}summary{cursor:pointer}details{margin:10px 0}li{overflow-wrap:anywhere}article ul{max-height:18rem;overflow:auto;padding-left:18px;font-size:.86rem}
.animation img{max-width:100%}
.coverage{position:relative;height:14px;background:var(--line);border-radius:3px;overflow:hidden}.coverage span{position:absolute;top:0;bottom:0;background:var(--accent)}
.summary{font-size:1.1rem;color:var(--ink)}.strip{display:block;overflow:hidden;background:#080d11}.strip img{width:100%;display:block}
.badge{display:inline-block;border-radius:4px;padding:0 7px;margin-right:7px;font-size:.78rem;font-weight:700;color:#0b1218;vertical-align:1px}
.badge.brief,.ruler a.brief{background:#ffd166}.badge.moving,.ruler a.moving,.badge.reject{background:#8fb3c4}.badge.wide,.ruler a.wide{background:#f78c6b}.badge.other,.ruler a.other{background:#c5b3e6}
.badge.likely{background:#86e0c4}.badge.review{background:#ffd166}
.groupBlock{margin:28px 0 8px;scroll-margin:15px}.groupTitle{font-size:1.2rem;margin:0 0 2px}.facts{margin:8px 0;font-size:.92rem}
ol.clips{padding-left:20px;margin:6px 0}ol.clips>li{margin:10px 0;padding-top:8px;border-top:1px solid var(--line);font-size:.9rem}
.guideChart svg{width:100%;height:auto;display:block}
.legend{display:flex;gap:16px;flex-wrap:wrap;font-size:.82rem;color:var(--muted);margin-top:8px;align-items:center}
.swatch{display:inline-block;width:12px;height:3px;border-radius:2px;vertical-align:middle;margin-right:6px}
.swatch.box{height:10px;width:10px;border-radius:2px}
.thumbs{display:flex;flex-wrap:wrap;gap:8px;margin:10px 0 6px}
.thumbs a{display:block;width:132px;color:var(--muted);font-size:.72rem;line-height:1.25;text-decoration:none}
.thumbs img{width:132px;height:78px;object-fit:contain;background:#080d11;border:1px solid var(--line);border-radius:4px;display:block}
.thumbs a:hover img{border-color:var(--accent)}
.thumbs b{display:block;font-weight:500;padding-top:2px;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.links{display:flex;flex-wrap:wrap;gap:8px 14px;align-items:center;font-size:.84rem;border-top:1px solid var(--line);padding-top:8px;margin-top:8px}
.links footer{border:0;padding:0;margin:0;display:flex;gap:12px;flex-wrap:wrap;font-size:.84rem}
.sheets{display:flex;flex-wrap:wrap;gap:4px 10px;align-items:center;font-size:.78rem}
.sheets .lbl{color:var(--muted)}
.sheet{display:inline-flex;gap:4px;align-items:baseline;white-space:nowrap}
.sheet a.chip{border:1px solid var(--line);border-radius:4px;padding:0 6px;text-decoration:none}
.sheet a.chip:hover{border-color:var(--accent)}
.sheet a.mini{font-size:.7rem;color:var(--muted)}
.evsum{margin:8px 0 2px;font-size:.8rem;color:var(--muted)}
.evsum code,.filelist code{font-size:.78rem}
.filelist{columns:2;font-size:.78rem}
.ctx{color:var(--muted);font-size:.82rem}
html{scroll-padding-top:56px}
.ilinks{white-space:normal}
.ilinks a{font-size:.78rem}
.indexTitle{margin:18px 0 4px}.indexWrap{max-height:24rem;overflow:auto;border:1px solid var(--line);border-radius:8px;margin:8px 0 18px}
table.indexTable{border-collapse:collapse;width:100%;font-size:.82rem}
table.indexTable th{position:sticky;top:0;background:#14202b;color:var(--muted);text-align:left;padding:6px 8px;border-bottom:1px solid var(--line);font-weight:600;z-index:1}
table.indexTable td{padding:4px 8px;border-bottom:1px solid rgba(52,73,84,.5);vertical-align:top}
table.indexTable tr:hover td{background:rgba(134,224,196,.06)}
table.indexTable td.num,table.indexTable th.num{text-align:right;font-variant-numeric:tabular-nums}
table.indexTable td.tagcell{color:var(--muted);font-size:.76rem}
details.moreThumbs{margin:4px 0 8px}
details.clipsFold>summary{cursor:pointer}
)CSS";

// Nightly-report filter, GIF toggle and findings-index script; reportOpenLinksJs
// is appended after it. The selected view, open details and scroll position are
// kept in the address hash so refresh and Back restore them offline.
constexpr auto reportNightlyScriptBody = R"JS(
const cards=[...document.querySelectorAll('article')];
const filter=document.querySelector('#filter');
const views=[...document.querySelectorAll('.flashFilters button')];
const details=[...document.querySelectorAll('details')];
if(filter||views.length){
  if(filter){
    const tags=new Set(cards.flatMap(c=>c.dataset.tags.split('|').filter(Boolean)));
    for(const tag of [...tags].sort()) filter.add(new Option(tag,tag));
  }
  let selected='';
  let restoring=false;
  function setCardGif(c,show){
    const box=c.querySelector('.cardGif'),btn=c.querySelector('.gifToggle');
    if(!box||!btn)return;
    const img=box.querySelector('img');
    box.hidden=!show;
    if(show){if(!img.getAttribute('src'))img.src=img.dataset.src;}else img.removeAttribute('src');
    btn.setAttribute('aria-pressed',String(show));
    btn.textContent=show?'■ Hide GIF':'▶ Play GIF';
  }
  function update(value){
    selected=value;
    if(filter)filter.value=value;
    for(const b of views)b.setAttribute('aria-pressed',String(b.value===value));
    let shown=0;
    for(const c of cards){
      const categories=filter?c.dataset.tags.split('|'):c.dataset.views.split(' ');
      c.hidden=!!value&&!categories.includes(value);
      if(!c.hidden)shown++;
    }
    for(const g of document.querySelectorAll('.groupBlock'))g.hidden=![...g.querySelectorAll('article')].some(c=>!c.hidden);
    for(const d of document.querySelectorAll('details.folded')){
      d.hidden=![...d.querySelectorAll('article')].some(c=>!c.hidden);
      if(value&&!d.hidden)d.open=true;
    }
    document.querySelector('#count').textContent=shown+' of '+cards.length+' events';
  }
  function stateHash(){
    const p=new URLSearchParams();
    if(selected)p.set('view',selected);
    const y=Math.round(window.scrollY);
    if(y>0)p.set('y',String(y));
    const open=details.flatMap((d,i)=>d.open?[i]:[]);
    if(open.length)p.set('open',open.join(','));
    const s=p.toString();
    return s?'#'+s:'';
  }
  function remember(){
    if(restoring)return;
    const hash=stateHash();
    try{history.replaceState(null,'',hash||(location.pathname+location.search));}
    catch(e){if(hash&&location.hash!==hash)location.hash=hash;}
  }
  function parseState(){
    const raw=location.hash.startsWith('#')?location.hash.slice(1):'';
    const p=new URLSearchParams(raw);
    return (p.has('view')||p.has('y')||p.has('open'))?p:null;
  }
  function restoreFromHash(){
    const p=parseState();
    if(!p)return false;
    restoring=true;
    const value=p.get('view')||'';
    const known=filter?[...filter.options].some(o=>o.value===value):views.some(b=>b.value===value);
    update(known?value:'');
    if(p.has('open')){
      const open=p.get('open')||'';
      const set=new Set(open?open.split(',').map(Number):[]);
      details.forEach((d,i)=>{d.open=set.has(i);});
    }
    if(p.has('y')){
      const y=Number(p.get('y'))||0;
      requestAnimationFrame(()=>{window.scrollTo(0,y);restoring=false;});
    }else restoring=false;
    return true;
  }
  function openTarget(href){
    const id=href&&href.charAt(0)==='#'?href.slice(1):'';
    if(!id)return null;
    const target=document.getElementById(id);
    if(!target)return null;
    const folded=target.closest('details.folded');
    if(folded)folded.open=true;
    return target;
  }
  function jump(a){
    const target=openTarget(a.getAttribute('href'));
    if(!target)return;
    update('');
    target.scrollIntoView({block:'start',behavior:'instant'});
    remember();
  }
  document.querySelectorAll('.ruler a, a.indexJump').forEach(a=>a.addEventListener('click',e=>{
    e.preventDefault();jump(a);
  }));
  for(const b of [...views,...document.querySelectorAll('.kindFilter')])b.addEventListener('click',()=>{update(b.value);remember();});
  for(const c of cards){
    const btn=c.querySelector('.gifToggle');
    if(btn)btn.addEventListener('click',()=>{setCardGif(c,c.querySelector('.cardGif').hidden);remember();});
  }
  if(filter)filter.addEventListener('change',()=>{update(filter.value);remember();});
  document.addEventListener('toggle',e=>{if(e.target instanceof HTMLDetailsElement)remember();},true);
  let scrollTimer=0;
  window.addEventListener('scroll',()=>{clearTimeout(scrollTimer);scrollTimer=setTimeout(remember,150);},{passive:true});
  window.addEventListener('pagehide',remember);
  window.addEventListener('pageshow',()=>{restoreFromHash();});
  window.addEventListener('popstate',()=>{restoreFromHash();});
  window.addEventListener('hashchange',()=>{if(parseState())restoreFromHash();});
  if(!restoreFromHash())update(filter?filter.value:'');
  const briefGifs=cards.filter(c=>c.dataset.tags.split('|').includes('brief')&&c.querySelector('.cardGif'));
  if(briefGifs.length>0&&briefGifs.length<=20)briefGifs.forEach(c=>setCardGif(c,true));
}
document.querySelectorAll('.animation').forEach(d=>d.ontoggle=()=>{
  const img=d.querySelector('img');if(d.open)img.src=img.dataset.src;else img.removeAttribute('src');
});
)JS";

// Batch report and meteor review have no filters; this opens a folded group
// before an in-page jump reaches a card inside it.
constexpr auto reportFoldedAnchorJs = R"JS(document.querySelectorAll('a[href^="#"]').forEach(a=>a.addEventListener('click',()=>{
  const id=a.getAttribute('href').slice(1),t=id&&document.getElementById(id),d=t&&t.closest('details.folded');
  if(d)d.open=true;
}));)JS";
