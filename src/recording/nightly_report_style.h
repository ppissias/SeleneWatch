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

// Feature-46: a link the report's script turns into selenewatch:open,
// selenewatch:show or selenewatch:view, so the file opens in its own program
// or in SeleneWatch's viewer instead of being downloaded. Without the script
// it stays a plain link.
inline QString reportOpenLinkHtml(const QString& href, const QString& action, const QString& title)
{
    const QString tip = action == "show" ? "Shows the file in Explorer, through SeleneWatch. The browser asks first."
        : action == "view" ? "Opens the SER recording in SeleneWatch's viewer and GIF exporter. The browser asks first."
        : "Opens the file with its program, through SeleneWatch. The browser asks first.";
    return "<a data-open='" + action + "' target=\"_blank\" rel=\"noopener\" title='" + tip + "' href=\""
        + reportUrlEncode(href) + "\">" + title.toHtmlEscaped() + "</a> ";
}

// Feature-89: an Open in SeleneWatch link. Only SER recordings can open in
// the in-app viewer; other files get no link.
inline QString reportViewLinkHtml(const QString& href, const QString& title = QStringLiteral("Open in SeleneWatch"))
{
    if (!href.endsWith(".ser", Qt::CaseInsensitive)) return {};
    return reportOpenLinkHtml(href, "view", title);
}

// Batch-report variant for opening, showing or viewing a source SER/AVI recording via
// selenewatch:open/show/view, carrying the relative path to batch_summary.json so
// SeleneWatch can verify the file belongs to that batch.
inline QString reportBatchOpenLinkHtml(const QString& localPath, const QString& batchSummaryHref,
    const QString& action, const QString& title)
{
    const QString tip = action == "show" ? "Shows the recording in Explorer, through SeleneWatch. The browser asks first."
        : action == "view" ? "Opens the SER recording in SeleneWatch's viewer and GIF exporter. The browser asks first."
        : "Opens the recording with its program (e.g. SER Player), through SeleneWatch. The browser asks first.";
    const QString fileUrl = QString::fromLatin1(QUrl::fromLocalFile(localPath).toEncoded());
    return "<a data-open='" + action + "' data-batch=\"" + reportUrlEncode(batchSummaryHref) + "\" target=\"_blank\" "
        "rel=\"noopener\" title='" + tip + "' href=\"" + fileUrl.toHtmlEscaped() + "\">" + title.toHtmlEscaped() + "</a> ";
}

constexpr auto reportOpenLinksHint =
    "<p class='hint'><b>Open in SeleneWatch</b> plays a SER recording inside SeleneWatch with stretch, zoom, a crop "
    "and frame range, and exports an animated GIF, an AVI or a part of the SER. <b>Open SER</b> and <b>Show in folder</b> go through SeleneWatch, so "
    "the file opens in its own program instead of being downloaded. The browser asks first. They work on the computer "
    "where SeleneWatch last ran.</p>";

constexpr auto reportBatchOpenLinksHint =
    "<p class='hint'><b>Open in SeleneWatch</b> plays a SER recording inside SeleneWatch with stretch, zoom, a crop "
    "and frame range, and exports an animated GIF, an AVI or a part of the SER. <b>Open SER / Open AVI</b> and <b>Show in folder</b> go through "
    "SeleneWatch, so the recording opens in its own program (such as SER Player) instead of being downloaded. The "
    "browser asks first. They work on the computer where SeleneWatch last ran.</p>";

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
.figures{width:auto;max-width:100%}.figures td{text-align:right;padding-left:24px;font-variant-numeric:tabular-nums}.figures thead td{color:var(--muted)}
.warn{color:#f78c6b;font-weight:600}
.guideChart,.plotCard{background:#0c141d;border:1px solid var(--line);border-radius:10px;padding:12px 14px;margin:16px 0 8px}
)CSS";

// Nightly-report styles layered on top of reportBaseCss. Shared by the CLI
// batch report and the event pages, so every finding card looks the same.
constexpr auto reportNightlyCss = R"CSS(
nav{position:sticky;top:0;background:var(--bg);z-index:20}
.flashFilters{display:flex;flex-wrap:wrap;gap:8px;margin:18px 0 12px}
.flashFilters button{cursor:pointer;padding:7px 12px;border-radius:8px}
.flashFilters b{margin-left:6px;font-variant-numeric:tabular-nums}
.flashFilters button:hover{border-color:var(--accent)}
.flashFilters button[aria-pressed=true]{background:var(--accent);color:var(--bg);border-color:var(--accent)}
.ruler{position:relative;background:var(--line);height:16px;margin:14px 6px 6px;border-radius:3px}
.ruler a{position:absolute;top:-3px;bottom:-3px;width:4px;background:var(--accent);transform:translateX(-50%)}
main{max-width:min(96vw,2300px)}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(min(100%,400px),1fr));gap:16px;align-items:start}article{background:var(--panel);border:1px solid var(--line);border-radius:10px;overflow:hidden;scroll-margin:12px}
article .overview{display:block;background:#080d11;border-bottom:1px solid var(--line)}article .overview img{width:100%;display:block;cursor:zoom-in}
article .info{padding:12px 16px 14px;min-width:0}.row h3{margin:0}.row{gap:10px}
.gifToggle{cursor:pointer;font-size:.82rem;padding:2px 8px;white-space:nowrap}.gifToggle[aria-pressed=true]{color:var(--accent);border-color:var(--accent)}
.tag{border:1px solid var(--line);padding:2px 6px;border-radius:4px;font-size:.8rem}summary{cursor:pointer}details{margin:10px 0}li{overflow-wrap:anywhere}
.tagline{margin:4px 0 6px}.evline{margin:6px 0 8px;font-size:.9rem;color:var(--muted)}
.verdicts{margin:4px 0 6px;font-size:.86rem;line-height:1.45}.flashFilters button small{opacity:.8;font-size:.78em}
.cardActions{display:flex;flex-wrap:wrap;align-items:center;gap:8px 12px;font-size:.88rem}
.detailsBtn{background:var(--accent);color:var(--bg)!important;border-radius:6px;padding:4px 12px;font-weight:700;text-decoration:none}
.evnav{display:flex;flex-wrap:wrap;gap:18px;align-items:center;padding:10px 0;margin:0 0 14px;border-bottom:1px solid var(--line)}
.evnav:last-of-type{position:static;border-bottom:0;border-top:1px solid var(--line);margin:24px 0 0}.evnav .off{color:var(--muted);opacity:.5}
.eventPage{padding-top:12px}.evhead{display:grid;grid-template-columns:minmax(0,560px) 1fr;gap:20px;align-items:start;margin-bottom:16px}
@media (max-width:900px){.evhead{grid-template-columns:1fr}}
.evhead .overview{display:block;background:#080d11;border:1px solid var(--line);border-radius:6px;overflow:hidden}.evhead .overview img{width:100%;display:block;cursor:zoom-in}
.evtitle{font:600 1.6rem "Segoe UI",system-ui,sans-serif;margin:0}.evhead .quick{display:block;margin-top:6px}
details.sec{border-top:1px solid var(--line);padding:9px 0;margin:0}details.sec>summary{font-weight:700;font-size:1.05rem}
.clipPart{border-top:2px solid var(--line);margin-top:18px;padding:6px 0 0}.clipPart h2{font:600 1.2rem "Segoe UI",system-ui,sans-serif;margin:6px 0}
.frameBlock{padding:12px 0;border-top:1px dashed var(--line)}.frameBlock:first-of-type{border-top:0}
.frameThumb img{max-width:100%;display:block;border:1px solid var(--line);border-radius:4px}.fcap{font-weight:600;margin:6px 0 8px}
.trigs{padding-left:14px;border-left:2px solid var(--line)}.trig{padding:0 0 14px}.tnum{font-weight:600;color:var(--accent)}.ttext{font-size:.92rem;line-height:1.45}
.worksheet{margin-top:10px;border:1px solid var(--accent);border-radius:8px;background:rgba(134,224,196,.05);overflow:hidden}
.wsHead{background:rgba(134,224,196,.14);padding:6px 12px;font-weight:700;color:var(--accent)}
.wsBody{display:grid;grid-template-columns:auto minmax(0,1fr);gap:16px;padding:12px}@media (max-width:1000px){.wsBody{grid-template-columns:1fr}}
.wsPics{display:flex;gap:10px;align-items:flex-start;flex-wrap:wrap}.wsImg img{width:360px;max-width:100%;display:block;border-radius:4px}
.wsZoom{width:200px;height:200px;border-radius:4px;border:1px solid var(--line);background-repeat:no-repeat;background-color:#000;image-rendering:pixelated}
.wsZoomWrap .k{font-size:.82rem;margin-top:4px}.k{color:var(--muted)}
.wsStats{display:grid;grid-template-columns:repeat(auto-fit,minmax(130px,1fr));gap:1px;background:var(--line);border:1px solid var(--line);border-radius:6px;overflow:hidden;margin-bottom:10px}
.wsStats div{background:var(--panel);padding:8px 10px;color:var(--muted);font-size:.8rem}.wsStats strong{display:block;font-size:1.15rem;color:var(--ink);font-variant-numeric:tabular-nums}
.wsInfo .fact{display:grid;grid-template-columns:130px 1fr;gap:8px;margin:0 0 6px;font-size:.9rem}.wsInfo .v.warn{color:#f78c6b;font-weight:400}
.sup{font-weight:700}.sup.bright{color:#7fe0a0}.sup.weak{color:#ffd166}.sup.low{color:#e0b070}
.wsCurve{padding:0 12px 4px}.wsCurve .k{font-size:.8rem;max-width:480px}
.spark{width:360px;max-width:100%;height:80px;display:block;background:#0b1217;border:1px solid var(--line);border-radius:4px;margin:0 0 4px}
.spark polyline{fill:none;stroke:var(--accent);stroke-width:1.4;vector-effect:non-scaling-stroke}
.spark .zero{stroke:#557;stroke-dasharray:4 4;vector-effect:non-scaling-stroke}.spark .three{stroke:rgba(134,224,196,.5);stroke-dasharray:6 4;vector-effect:non-scaling-stroke}
.spark .tmark{stroke:#f0a040;stroke-width:1.5;vector-effect:non-scaling-stroke}
.wsBtns{display:flex;flex-wrap:wrap;gap:6px;padding:4px 12px 12px}.wsBtn{border:1px solid var(--accent);border-radius:6px;padding:3px 10px;text-decoration:none;font-size:.88rem}
.wsBtn:first-child{background:var(--accent);color:var(--bg)}.meteor{margin:6px 0}
.animation img{max-width:100%}
.coverage{position:relative;height:14px;background:var(--line);border-radius:3px;overflow:hidden}.coverage span{position:absolute;top:0;bottom:0;background:var(--accent)}
.summary{font-size:1.1rem;color:var(--ink)}
.badge{display:inline-block;border-radius:4px;padding:0 7px;margin-right:7px;font-size:.78rem;font-weight:700;color:#0b1218;vertical-align:1px}
.badge.brief,.ruler a.brief{background:#ffd166}.badge.moving,.ruler a.moving,.badge.reject{background:#8fb3c4}.badge.wide,.ruler a.wide{background:#f78c6b}.badge.other,.ruler a.other{background:#c5b3e6}.badge.faint,.ruler a.faint{background:#9ed3a0}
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
.evsum{margin:8px 0 2px;font-size:.86rem;color:var(--muted)}
.evsum code,.filelist code{font-size:.78rem}
.filelist{columns:2;font-size:.78rem}
.ctx{color:var(--muted);font-size:.82rem}
html{scroll-padding-top:56px}
.indexTitle{margin:18px 0 4px}.indexWrap{max-height:24rem;overflow:auto;border:1px solid var(--line);border-radius:8px;margin:8px 0 18px}
table.indexTable{border-collapse:collapse;width:100%;font-size:.82rem}
table.indexTable th{position:sticky;top:0;background:#14202b;color:var(--muted);text-align:left;padding:6px 8px;border-bottom:1px solid var(--line);font-weight:600;z-index:1}
table.indexTable td{padding:4px 8px;border-bottom:1px solid rgba(52,73,84,.5);vertical-align:top}
table.indexTable tr:hover td{background:rgba(134,224,196,.06)}
table.indexTable td.num,table.indexTable th.num{text-align:right;font-variant-numeric:tabular-nums}
table.indexTable td.tagcell{color:var(--muted);font-size:.76rem}
)CSS";

// Nightly-report filter and findings-index script; reportCardJs comes before
// it and reportOpenLinksJs after it. The selected view, open details and scroll position are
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
  if(filter)filter.addEventListener('change',()=>{update(filter.value);remember();});
  document.addEventListener('toggle',e=>{if(e.target instanceof HTMLDetailsElement)remember();},true);
  let scrollTimer=0;
  window.addEventListener('scroll',()=>{clearTimeout(scrollTimer);scrollTimer=setTimeout(remember,150);},{passive:true});
  window.addEventListener('pagehide',remember);
  window.addEventListener('pageshow',()=>{restoreFromHash();});
  window.addEventListener('popstate',()=>{restoreFromHash();});
  window.addEventListener('hashchange',()=>{if(parseState())restoreFromHash();});
  if(!restoreFromHash())update(filter?filter.value:'');
}
document.querySelectorAll('.animation').forEach(d=>d.ontoggle=()=>{
  const img=d.querySelector('img');if(d.open)img.src=img.dataset.src;else img.removeAttribute('src');
});
)JS";

// Feature-88: Play GIF shows the animated preview in place of the overview,
// on a card or an event page.
constexpr auto reportCardJs = R"JS(function setCardGif(box,show){
  const img=box&&box.querySelector('.overview img'),src=box&&box.querySelector('.gifSrc'),btn=box&&box.querySelector('.gifToggle');
  if(!img||!src||!btn)return;
  if(!img.dataset.still)img.dataset.still=img.getAttribute('src');
  img.src=show?src.dataset.src:img.dataset.still;
  btn.setAttribute('aria-pressed',String(show));
  btn.textContent=show?'■ Stop GIF':'▶ Play GIF';
}
document.querySelectorAll('.gifToggle').forEach(b=>b.addEventListener('click',()=>{
  setCardGif(b.closest('article,.evhead'),b.getAttribute('aria-pressed')!=='true');
}));)JS";

// The batch report has no filters; this opens a folded group
// before an in-page jump reaches a card inside it.
constexpr auto reportFoldedAnchorJs = R"JS(document.querySelectorAll('a[href^="#"]').forEach(a=>a.addEventListener('click',()=>{
  const id=a.getAttribute('href').slice(1),t=id&&document.getElementById(id),d=t&&t.closest('details.folded');
  if(d)d.open=true;
}));)JS";
