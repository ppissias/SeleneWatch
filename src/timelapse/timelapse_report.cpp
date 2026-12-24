#include "timelapse/timelapse_report.h"

#include "recording/event_metadata.h"
#include "recording/metadata_text.h"
#include "recording/moon_report.h"
#include "recording/nightly_report_style.h"
#include "timelapse/fits_io.h"
#include "timelapse/moon_size.h"
#include "timelapse/stack_processor.h"

#include <QtCore/QBuffer>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QSaveFile>
#include <QtCore/QTextStream>
#include <QtGui/QImage>
#include <QtGui/QPainter>

#include <algorithm>
#include <array>
#include <cmath>

namespace {

using MoonReport::signedNumber;

// Entered optics that are further off than this are named as wrong. Focal
// lengths are often a few percent from what is printed on the tube.
constexpr double kScaleTolerance = 0.05;
constexpr int kPictureSide = 1600;

constexpr auto reportCss = R"CSS(
.pair{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,420px),1fr));gap:14px}.pair figure{margin:0;min-width:0}
.pair.one{grid-template-columns:1fr}.pair.one figure{grid-area:1/1}.pair.one figure.off{visibility:hidden}
.pic{position:relative;border:1px solid var(--line);border-radius:6px;overflow:hidden;background:#000}.pic img,.pic svg{display:block;width:100%}
.pic svg{position:absolute;inset:0;height:100%}figcaption{padding:6px 2px;color:var(--muted);font-size:.9rem}
.tools button{cursor:pointer}.tools button[aria-pressed=true]{background:var(--accent);color:var(--bg);border-color:var(--accent)}
video{width:100%;max-width:960px;display:block;border:1px solid var(--line);border-radius:6px;background:#000}
.plotCard{position:relative;max-width:980px}.plotCard svg{display:block;width:100%}.legend{display:flex;flex-wrap:wrap;gap:6px 22px;color:var(--ink);font-size:.86rem;margin-bottom:8px}
.legend i{display:inline-block;vertical-align:middle;margin-right:7px}.legend .line{width:20px;border-top:2px solid var(--c)}.legend .dot{width:9px;height:9px;border-radius:50%;background:var(--c)}
#tip{position:absolute;pointer-events:none;background:#192632;border:1px solid var(--line);border-radius:6px;padding:6px 10px;font-size:.82rem;white-space:nowrap}
#tip b{font-variant-numeric:tabular-nums}
)CSS";

constexpr auto reportJs = R"JS(
(()=>{const pair=document.getElementById('pair');if(!pair)return;
 const [a,b]=pair.querySelectorAll('figure'),buttons=[...document.querySelectorAll('[data-view]')];let timer=0;
 const show=last=>{a.classList.toggle('off',last);b.classList.toggle('off',!last)};
 const view=v=>{clearInterval(timer);pair.classList.toggle('one',v!=='side');
  if(v==='side'){a.classList.remove('off');b.classList.remove('off')}else show(v==='end');
  if(v==='blink'){let last=false;timer=setInterval(()=>show(last=!last),900)}
  buttons.forEach(x=>x.setAttribute('aria-pressed',x.dataset.view===v))};
 buttons.forEach(x=>x.addEventListener('click',()=>view(x.dataset.view)))})();
(()=>{const svg=document.getElementById('plot');if(!svg)return;
 const rows=JSON.parse(document.getElementById('plotData').textContent),tip=document.getElementById('tip'),line=document.getElementById('cross');
 const show=i=>{const r=rows[i];line.setAttribute('x1',r.x);line.setAttribute('x2',r.x);line.removeAttribute('visibility');
  tip.replaceChildren();[r.time+' UTC',...r.lines].forEach((t,n)=>{const d=document.createElement(n?'div':'b');d.textContent=t;tip.append(d)});
  tip.hidden=false;const box=svg.getBoundingClientRect(),card=svg.parentElement.getBoundingClientRect(),x=box.left-card.left+r.x*box.width/svg.viewBox.baseVal.width;
  tip.style.top='60px';tip.style.left=Math.min(x+12,card.width-tip.offsetWidth-8)+'px'};
 const hide=()=>{tip.hidden=true;line.setAttribute('visibility','hidden')};let at=0;
 svg.addEventListener('pointermove',e=>{const box=svg.getBoundingClientRect(),x=(e.clientX-box.left)*svg.viewBox.baseVal.width/box.width;
  at=rows.reduce((best,r,i)=>Math.abs(r.x-x)<Math.abs(rows[best].x-x)?i:best,0);show(at)});
 svg.addEventListener('pointerleave',hide);svg.addEventListener('focus',()=>show(at));svg.addEventListener('blur',hide);
 svg.addEventListener('keydown',e=>{const d=e.key==='ArrowRight'?1:e.key==='ArrowLeft'?-1:0;if(d){at=Math.min(rows.length-1,Math.max(0,at+d));show(at);e.preventDefault()}})})();
)JS";

QString h(const QString& text) { return text.toHtmlEscaped(); }
QString number(double value, int decimals) { return QString::number(value, 'f', decimals); }

// The folder the capture made, or its stacks were rebuilt into: only its stacks
// still have the Moon's own size. A processed folder lies somewhere below it.
QString originalSession(const QString& folder)
{
    QDir dir(folder);
    for (int up = 0; up < 6; ++up)
    {
        if (QFileInfo(dir.filePath("timelapse.txt")).isFile() && QFileInfo(dir.filePath("stacks")).isDir()) return dir.absolutePath();
        if (!dir.cdUp()) break;
    }
    return {};
}

// What the capture wrote about the site and the instrument.
ObservingSite siteOf(const QMap<QString, QString>& log)
{
    const auto value = [&log](const char* key) -> std::optional<double> {
        bool ok = false;
        const double v = log.value(key).toDouble(&ok);
        return ok ? std::optional(v) : std::nullopt;
    };
    ObservingSite site;
    site.latitudeDeg = value("site_latitude_deg");
    site.longitudeDeg = value("site_longitude_deg");
    site.heightM = value("site_height_m");
    site.focalLengthMm = value("focal_length_mm").value_or(0);
    site.pixelSizeUm = value("pixel_size_um").value_or(0);
    return site;
}

// One stack of the session with its time.
struct DatedStack
{
    QString path;
    FitsMetadata meta;
};

std::chrono::system_clock::time_point middleOf(const FitsMetadata& meta)
{
    return meta.dateAvg > meta.dateObs ? meta.dateAvg : meta.dateObs;
}

// The first and the last picture, on top of each other except for size and light.
struct Comparison
{
    std::array<QByteArray, 2> jpeg;
    QSize size;
    double shown{1}; // display pixels per picture pixel
    QString problem;
};

Comparison comparisonPictures(const std::array<QString, 2>& files, const std::array<QTransform, 2>& turnAndShift,
    const SharpeningSettings& sharpening, const VideoToneSettings& tone)
{
    Comparison out;
    std::array<QImage, 2> pictures;
    QRect common;
    double black = 0, white = 1;
    std::array<double, 3> channelBlack{};
    bool perChannel = false;
    FitsImage first;
    for (size_t i = 0; i < 2; ++i)
    {
        FitsImage stack;
        if (!readFitsFloat(files[i], stack, out.problem)) return out;
        const QRect valid = fitsValidOverlapRect(stack);
        if (i == 0) perChannel = resolveStretchLevels(stack, tone, valid, black, white, channelBlack);
        stack = applyLinearSharpening(stack, sharpening, &tone);
        if (i == 0) first = stack;
        const QImage tones = toneMapFitsToImage(stack, black, white, tone.gamma, 1.0, {}, 0, &first, tone.brightnessMode, true,
            perChannel ? &channelBlack : nullptr, &tone);
        if (tones.isNull()) { out.problem = "The pictures could not be made."; return out; }
        // Painting counts from a pixel's corner, the match from its middle.
        const QTransform back = QTransform::fromTranslate(-0.5, -0.5) * turnAndShift[i].inverted() * QTransform::fromTranslate(0.5, 0.5);
        pictures[i] = QImage(tones.size(), QImage::Format_RGB32);
        pictures[i].fill(Qt::black);
        QPainter painter(&pictures[i]);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.setTransform(back);
        painter.drawImage(0, 0, tones);
        painter.end();
        // The largest upright rectangle around the middle that both pictures fill.
        QRectF inside = pictures[i].rect();
        const QPolygonF area = back.map(QPolygonF(QRectF(valid)));
        while (inside.width() > 16 && inside.height() > 16
            && !(area.containsPoint(inside.topLeft(), Qt::OddEvenFill) && area.containsPoint(inside.topRight(), Qt::OddEvenFill)
                && area.containsPoint(inside.bottomLeft(), Qt::OddEvenFill) && area.containsPoint(inside.bottomRight(), Qt::OddEvenFill)))
            inside.adjust(1, 1, -1, -1);
        common = i == 0 ? inside.toAlignedRect() : common.intersected(inside.toAlignedRect());
    }
    if (common.width() < 32 || common.height() < 32) { out.problem = "The first and the last picture have too little in common."; return out; }
    out.size = common.size();
    if (std::max(out.size.width(), out.size.height()) > kPictureSide) out.size.scale(kPictureSide, kPictureSide, Qt::KeepAspectRatio);
    out.shown = static_cast<double>(out.size.width()) / common.width();
    for (size_t i = 0; i < 2; ++i)
    {
        QImage cut = pictures[i].copy(common);
        if (cut.size() != out.size) cut = cut.scaled(out.size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        QBuffer buffer(&out.jpeg[i]);
        buffer.open(QIODevice::WriteOnly);
        if (!cut.save(&buffer, "JPG", 88)) { out.problem = "The pictures could not be saved."; return out; }
    }
    return out;
}

// A scale bar and an arrow to the zenith over one picture.
QString pictureMarks(const QSize& size, double kmPerPixel, QPointF up)
{
    if (kmPerPixel <= 0) return {};
    double km = 10;
    for (const double longer : {20., 50., 100., 200., 500., 1000.})
        if (longer / kmPerPixel < size.width() * 0.25) km = longer;
    const double w = size.width(), hgt = size.height(), bar = km / kmPerPixel, unit = w / 100;
    const QString shape = "stroke='#fff' stroke-width='" + number(unit * 0.3, 1) + "' fill='none' stroke-linecap='round'";
    const QString shadow = " style='filter:drop-shadow(0 0 2px #000)'";
    const QString text = "fill='#fff' font-size='" + number(unit * 2.2, 1) + "' font-family='Segoe UI,system-ui,sans-serif'";
    QString out = QString("<svg viewBox='0 0 %1 %2' aria-hidden='true'><g%3>").arg(size.width()).arg(size.height()).arg(shadow);
    const double x = unit * 3, y = hgt - unit * 3;
    out += QString("<path d='M%1 %2h%3' %4/><text x='%1' y='%5' %6>%7 km</text>").arg(number(x, 1), number(y, 1), number(bar, 1), shape,
        number(y - unit * 1.2, 1), text, number(km, 0));
    // The arrow, in the lower right corner.
    const QPointF middle(w - unit * 9, hgt - unit * 9), tip = middle + up * unit * 5, tail = middle - up * unit * 5;
    const QPointF side(-up.y(), up.x()), neck = tip - up * unit * 1.8;
    const auto at = [](QPointF p) { return number(p.x(), 1) + " " + number(p.y(), 1); };
    out += "<path d='M" + at(tail) + "L" + at(tip) + "M" + at(neck + side * unit) + "L" + at(tip) + "L" + at(neck - side * unit) + "' " + shape + "/>";
    out += QString("<text x='%1' y='%2' text-anchor='end' %3>up</text>").arg(number(middle.x() - unit * 2.5, 1), number(middle.y() + unit, 1), text);
    return out + "</g></svg>";
}

// Colours that stay apart for colour-blind readers on this dark background.
constexpr auto kWidthColour = "#3987e5";
constexpr auto kHeightColour = "#d95926";

// Measured dots over calculated lines: the width and the height of the disk
// against the calculated values of the first stack.
void writeSizeChart(QTextStream& out, const std::vector<MoonSizeSample>& samples)
{
    const auto secondsOf = [&](std::chrono::system_clock::time_point at) {
        return std::chrono::duration<double>(at - samples.front().moon.utc).count();
    };
    const double span = secondsOf(samples.back().moon.utc);
    const MoonSizePercent zero = samples.front().calculated;
    double low = 0, high = 0;
    for (const MoonSizeSample& s : samples)
        for (const double v : {s.measured.level - zero.level, s.measured.upDown - zero.upDown, s.calculated.level - zero.level,
                 s.calculated.upDown - zero.upDown})
        {
            low = std::min(low, v);
            high = std::max(high, v);
        }
    double step = 0.05;
    for (const double wider : {0.1, 0.2, 0.5, 1., 2., 5.})
        if ((high - low) / step > 6) step = wider;
    low = std::floor(low / step) * step;
    high = std::ceil(high / step) * step;

    constexpr double kLeft = 62, kRight = 840, kTop = 12, kBottom = 300, kWidth = 920, kHeight = 336;
    const auto x = [&](double seconds) { return kLeft + (kRight - kLeft) * seconds / span; };
    const auto y = [&](double value) { return kTop + (kBottom - kTop) * (high - value) / (high - low); };

    out << "<div class='plotCard'><div class='legend'><span><i class='line' style='--c:" << kWidthColour << "'></i>Width, calculated</span>"
        << "<span><i class='dot' style='--c:" << kWidthColour << "'></i>Width, measured</span><span><i class='line' style='--c:" << kHeightColour
        << "'></i>Height, calculated</span><span><i class='dot' style='--c:" << kHeightColour << "'></i>Height, measured</span></div>"
        << "<svg id='plot' tabindex='0' viewBox='0 0 " << kWidth << " " << kHeight
        << "' role='img' aria-label='Change of the width and the height of the Moon&#39;s disk during the time-lapse, measured and calculated'>"
        << "<g font-size='13' font-family='Segoe UI,system-ui,sans-serif' fill='#afc3ca'>";
    for (double v = low; v < high + step / 2; v += step)
    {
        const bool atZero = std::abs(v) < step / 2;
        out << "<path d='M" << kLeft << " " << number(y(v), 1) << "H" << kRight << "' stroke='" << (atZero ? "#5a7380" : "#263844") << "'/>"
            << "<text x='" << kLeft - 8 << "' y='" << number(y(v) + 4, 1) << "' text-anchor='end'>" << signedNumber(v, step < 0.1 ? 2 : 1) << " %</text>";
    }
    // Whole steps of the clock.
    double minutes = 1;
    for (const double wider : {2., 5., 10., 15., 30., 60., 120., 240.})
        if (span / 60 / minutes > 8) minutes = wider;
    const double start = std::chrono::duration<double>(samples.front().moon.utc.time_since_epoch()).count();
    for (double t = std::ceil(start / 60 / minutes) * minutes * 60 - start; t <= span; t += minutes * 60)
    {
        const auto at = samples.front().moon.utc + std::chrono::milliseconds(static_cast<long long>(std::llround(t * 1000)));
        out << "<text x='" << number(x(t), 1) << "' y='" << kBottom + 22 << "' text-anchor='middle'>" << utcDateTime(at).toString("HH:mm") << "</text>";
    }
    out << "</g><line id='cross' visibility='hidden' x1='0' x2='0' y1='"
        << kTop << "' y2='" << kBottom << "' stroke='#afc3ca' stroke-opacity='.6'/>";

    const auto draw = [&](double MoonSizePercent::* part, const char* colour, const QString& name) {
        QString path;
        for (size_t i = 0; i < samples.size(); ++i)
            path += (i ? "L" : "M") + number(x(secondsOf(samples[i].moon.utc)), 1) + " " + number(y(samples[i].calculated.*part - zero.*part), 1);
        out << "<path d='" << path << "' fill='none' stroke='" << colour << "' stroke-width='2'/>";
        for (const MoonSizeSample& s : samples)
            out << "<circle cx='" << number(x(secondsOf(s.moon.utc)), 1) << "' cy='" << number(y(s.measured.*part - zero.*part), 1)
                << "' r='4' fill='" << colour << "' stroke='#0c141d' stroke-width='1.5'/>";
        return "<text x='" + number(kRight + 8, 0) + "' y='" + number(y(samples.back().calculated.*part - zero.*part) + 4, 1)
            + "' font-size='13' font-family='Segoe UI,system-ui,sans-serif' fill='#eff4f5'>" + name + "</text>";
    };
    const QString names = draw(&MoonSizePercent::level, kWidthColour, "Width") + draw(&MoonSizePercent::upDown, kHeightColour, "Height");
    out << names << "</svg><div id='tip' hidden></div>";

    QJsonArray rows;
    QString table;
    for (const MoonSizeSample& s : samples)
    {
        const QString time = utcDateTime(s.moon.utc).toString("HH:mm:ss");
        const QString w = signedNumber(s.measured.level - zero.level, 2), wc = signedNumber(s.calculated.level - zero.level, 2);
        const QString t = signedNumber(s.measured.upDown - zero.upDown, 2), tc = signedNumber(s.calculated.upDown - zero.upDown, 2);
        rows.append(QJsonObject{{"x", x(secondsOf(s.moon.utc))}, {"time", time},
            {"lines", QJsonArray{"Width " + w + " % (calculated " + wc + " %)", "Height " + t + " % (calculated " + tc + " %)"}}});
        table += "<tr><th>" + time + "</th><td>" + w + " %</td><td>" + wc + " %</td><td>" + t + " %</td><td>" + tc + " %</td><td>"
            + QString::number(s.points) + "</td></tr>";
    }
    out << "<script id='plotData' type='application/json'>" << QJsonDocument(rows).toJson(QJsonDocument::Compact) << "</script></div>"
        << "<details><summary>All values</summary><table class='kv figures'><thead><tr><th>UTC</th><td>Width measured</td><td>calculated</td>"
           "<td>Height measured</td><td>calculated</td><td>Places compared</td></tr></thead><tbody>" << table << "</tbody></table></details>";
}

QString row(const QString& name, const QString& value)
{
    return value.isEmpty() ? QString() : "<tr><th>" + h(name) + "</th><td>" + h(value) + "</td></tr>";
}

QString alignmentText(const std::optional<ProcessingRecord>& record)
{
    switch (record ? record->alignment.mode : StackRealignMode::Off)
    {
    case StackRealignMode::Tiles: return "Every part of the picture by itself (tiles)";
    case StackRealignMode::AutoMultiPoint: return "Shift and turn, from many points";
    case StackRealignMode::FeatureBox: return "Shift and turn, from a drawn box";
    case StackRealignMode::Off: break;
    }
    return "As saved during the capture";
}

// Calculated and measured beside each other, from the first stack to the last.
void writeMeasured(QTextStream& out, const MoonSizeMeasurement& size, const ObservingSite& site)
{
    out << "<h3>Measured in the pictures</h3>";
    if (!size.measured())
    {
        out << "<p>Not measured. " << h(size.notMeasured) << "</p>";
        return;
    }
    const auto& first = size.samples.front();
    const auto& last = size.samples.back();
    const double disk = first.moon.diameterArcsec / size.arcsecPerPixel; // px
    const auto value = [&](double percent) {
        return signedNumber(percent, 2) + " % · " + signedNumber(percent / 100 * disk, 1) + " px";
    };
    const auto measured = [&](double percent, double error) {
        return signedNumber(percent, 2) + " ± " + number(error, 2) + " % · " + signedNumber(percent / 100 * disk, 1) + " ± "
            + number(error / 100 * disk, 1) + " px";
    };
    out << "<p>Places all over the lit ground were found again in " << size.samples.size() << " stacks and compared with the sharpest stack from the "
           "middle of the time-lapse. This shows how much the Moon grew or shrank, although only a part of it may be in the picture.</p>"
        << "<table class='kv figures'><thead><tr><th>" << utcDateTime(first.moon.utc).toString("HH:mm") << " to "
        << utcDateTime(last.moon.utc).toString("HH:mm") << " UTC, whole disk</th><td>Calculated</td><td>Measured</td></tr></thead><tbody>"
        << "<tr><th>Width (level)</th><td>" << value(size.calculatedChange.level) << "</td><td>"
        << measured(size.measuredChange.level, size.changeError.level) << "</td></tr>"
        << "<tr><th>Height (top to bottom)</th><td>" << value(size.calculatedChange.upDown) << "</td><td>"
        << measured(size.measuredChange.upDown, size.changeError.upDown) << "</td></tr></tbody></table>"
        << "<p class='hint'>± is one standard error, from how much the stacks scatter. The height changes more than the width because the air presses the "
           "disk flat; how much it does also depends on the weather, which the calculation does not know. The slow turn of the Moon's face "
           "(libration) is taken out.</p>";
    writeSizeChart(out, size.samples);

    const auto entered = site.arcsecPerPixel();
    out << "<h3>Scale of the pictures</h3><p>" << number(size.arcsecPerPixel, 3) << "″ per pixel, from matching " << h(size.referenceFile)
        << " with the lunar maps. The whole disk was " << number(disk, 0) << " pixels wide.";
    if (!entered) out << " The focal length and the pixel size are not entered.";
    else if (std::abs(size.arcsecPerPixel / *entered - 1) <= kScaleTolerance)
        out << " The entered focal length and pixel size give " << number(*entered, 3) << "″.";
    out << "</p>";
    if (entered && std::abs(size.arcsecPerPixel / *entered - 1) > kScaleTolerance)
        out << "<p class='warn'>The entered focal length (" << number(site.focalLengthMm, 0) << " mm) and pixel size (" << number(site.pixelSizeUm, 2)
            << " µm) give " << number(*entered, 3) << "″ per pixel, which does not fit the pictures. With that pixel size, the focal length was about "
            << number(206.264806 * site.pixelSizeUm / size.arcsecPerPixel, 0) << " mm. Check Settings → Site and instrument…; this report uses the measured "
               "scale.</p>";
}

} // namespace

QString writeTimelapseReport(const TimelapseReportRequest& request, QString& error,
    const std::function<void(int, int)>& progress, const std::atomic<bool>* cancel)
{
    error.clear();
    const QString session = originalSession(request.sourceDir);
    const QDir stackDir(QDir(session.isEmpty() ? request.sourceDir : session).filePath("stacks"));
    std::vector<DatedStack> stacks;
    for (const QString& name : stackDir.entryList({"*.fits", "*.fit"}, QDir::Files, QDir::Name))
    {
        if (!request.keptFiles.isEmpty() && !request.keptFiles.contains(name)) continue;
        DatedStack stack{stackDir.filePath(name), {}};
        int w = 0, hgt = 0, channels = 0;
        QString ignored; // an unreadable stack is left out
        if (readFitsMetadata(stack.path, stack.meta, w, hgt, channels, ignored)) stacks.push_back(std::move(stack));
    }
    if (stacks.empty() || stacks.front().meta.targetPreset != timelapsePresetName(TimelapsePreset::Moon)) return {};

    const QMap<QString, QString> log = session.isEmpty() ? QMap<QString, QString>{}
        : EventMetadata::inspect(QDir(session), ".", "timelapse.txt").info;
    const ObservingSite site = siteOf(log);
    const FitsMetadata &first = stacks.front().meta, &last = stacks.back().meta;
    const bool dated = !first.sourceRelativeSeconds && !last.sourceRelativeSeconds
        && first.dateObs != std::chrono::system_clock::time_point{};

    MoonSizeMeasurement size;
    if (session.isEmpty()) size.notMeasured = "The original stacks of the session were not found.";
    else if (!dated) size.notMeasured = "The recording has no capture time.";
    else
    {
        std::vector<QString> paths;
        for (const DatedStack& stack : stacks) paths.push_back(stack.path);
        size = measureMoonSize(paths, site, progress, cancel);
    }
    if (cancel && cancel->load()) return {};
    std::array<QTransform, 2> turnAndShift;
    std::array<QString, 2> ends{stacks.front().path, stacks.back().path};
    std::array<std::chrono::system_clock::time_point, 2> endTimes{middleOf(first), middleOf(last)};
    if (size.measured())
    {
        turnAndShift = {size.samples.front().turnAndShift, size.samples.back().turnAndShift};
        ends = {stackDir.filePath(size.samples.front().file), stackDir.filePath(size.samples.back().file)};
        endTimes = {size.samples.front().moon.utc, size.samples.back().moon.utc};
    }
    const Comparison pictures = stacks.size() < 2 ? Comparison{} : comparisonPictures(ends, turnAndShift, request.sharpening, request.tone);

    const QDir folder(request.outputDir);
    QSaveFile file(folder.filePath("report.html"));
    if (!file.open(QIODevice::WriteOnly)) { error = file.errorString(); return {}; }
    QTextStream out(&file);
    const QString when = dated ? utcDateTime(first.dateObs).toString("d MMMM yyyy") : QString("no date");
    out << "<!doctype html><html lang='en'><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Moon time-lapse · "
        << h(when) << "</title><style>" << QString::fromUtf8(reportBaseCss) << QString::fromUtf8(reportCss)
        << "</style><main><header><div class='brand'>SELENEWATCH &nbsp; / &nbsp; TIME-LAPSE REPORT</div><h1>Moon time-lapse</h1><p>" << h(when);
    const auto end = last.dateEnd > last.dateObs ? last.dateEnd : last.dateObs;
    if (dated)
        out << " &nbsp;·&nbsp; " << utcDateTime(first.dateObs).toString("HH:mm:ss") << " to " << utcDateTime(end).toString("HH:mm:ss") << " UTC";
    out << "</p></header>";

    const QString video = QFileInfo(folder.filePath("timelapse.mp4")).isFile() ? "timelapse.mp4" : QString();
    if (!video.isEmpty()) out << "<section id='video'><h2>Video</h2><video controls loop preload='metadata' src='" << video << "'></video></section>";

    out << "<section id='moon'><h2>The Moon during this time-lapse</h2>";
    if (!site.hasPosition())
        out << "<p>Not calculated: the latitude and longitude of the site were not entered for this session.</p>";
    else if (!dated)
        out << "<p>Not calculated: the recording has no capture time.</p>";
    else
    {
        const MoonReport::Period period = MoonReport::period(middleOf(first), middleOf(last), *site.latitudeDeg, *site.longitudeDeg,
            site.heightM.value_or(0));
        if (!period.aboveHorizon())
            out << "<p class='warn'>At this site and time the Moon was below the horizon. Check the site and the clock.</p>";
        out << "<h3>Calculated</h3>";
        if (size.measured()) MoonReport::write(out, period, size.arcsecPerPixel, "measured in the pictures");
        else MoonReport::write(out, period, site.arcsecPerPixel(), "from the entered focal length and pixel size");
        if (!period.isShort() || !size.measured()) writeMeasured(out, size, site);
    }
    out << "</section>";

    out << "<section id='pictures'><h2>First and last picture</h2>";
    if (pictures.jpeg[1].isEmpty())
        out << "<p>" << h(pictures.problem.isEmpty() ? QString("There is only one stack.") : pictures.problem) << "</p>";
    else
    {
        out << "<div class='tools'><button data-view='side' aria-pressed='true'>Side by side</button><button data-view='blink' aria-pressed='false'>Blink"
               "</button><button data-view='start' aria-pressed='false'>First</button><button data-view='end' aria-pressed='false'>Last</button></div>"
               "<div class='pair' id='pair'>";
        const double kmPerPixel = size.measured() ? size.view.scaleKmPerPx / pictures.shown : 0;
        for (size_t i = 0; i < 2; ++i)
        {
            const QString name = i ? "Last" : "First";
            out << "<figure><div class='pic'><img alt='" << name << " picture' src='data:image/jpeg;base64," << pictures.jpeg[i].toBase64() << "'>"
                << (size.measured() ? pictureMarks(pictures.size, kmPerPixel, (i ? size.samples.back() : size.samples.front()).up) : QString())
                << "</div><figcaption>" << name << (dated ? " · " + utcDateTime(endTimes[i]).toString("HH:mm:ss") + " UTC" : QString()) << "</figcaption></figure>";
        }
        out << "</div><p class='hint'>From the original stacks, with the sharpening and the brightness of the video. ";
        out << (size.measured() ? "The last picture is turned and shifted onto the first one but keeps its size. In <b>Blink</b>, what moves is the change of "
                                  "size, the slow turn of the Moon's face, and the shadows."
                                : "They lie on each other as the capture aligned them.");
        out << (size.measured() ? " The arrow points up, to the zenith.</p>" : "</p>");
    }
    out << "</section>";

    out << "<section id='session'><h2>Session</h2><div class='configGrid'><div class='configCard'><h3>Capture</h3><table class='kv'>";
    if (dated)
    {
        const qint64 seconds = std::chrono::duration_cast<std::chrono::seconds>(end - first.dateObs).count();
        out << row("Length", QString("%1 h %2 min").arg(seconds / 3600).arg(seconds / 60 % 60));
    }
    out << row("Stacks", QString("%1 used%2").arg(stacks.size()).arg(request.dropped ? QString(", %1 left out").arg(request.dropped) : QString()));
    if (log.contains("interval_seconds"))
        out << row("One stack every", log.value("interval_seconds") + " s, from " + log.value("capture_window_seconds") + " s of frames");
    out << row("Frames in the first stack", QString("the best %1 of %2").arg(first.framesKept).arg(first.framesCaptured))
        << row("Camera", QString::fromStdString(first.camera)) << row("Telescope", QString::fromStdString(first.telescope))
        << row("Exposure", number(first.exptimeSeconds * 1000, 2) + " ms") << row("Gain", first.hasGain ? number(first.gain, 0) : QString())
        << "</table></div><div class='configCard'><h3>Processing</h3><table class='kv'>" << row("Alignment", alignmentText(request.record))
        << row("Sharpening profile", request.sharpening.profileName) << row("Video speed", QString("%1 pictures per second").arg(request.tone.fps));
    if (request.shake.known())
        out << row("Shake from stack to stack", number(request.shake.before, 2) + " px before, " + number(request.shake.after, 2) + " px after");
    out << "</table><footer>";
    for (const auto& [name, title] : {std::pair{"timelapse.mp4", "MP4 video"}, {"timelapse.gif", "GIF"}, {"timelapse.ser", "SER"},
             {"sharpening_profile.json", "Settings of this run"}})
        if (QFileInfo(folder.filePath(name)).isFile()) out << reportFileLinkHtml(name, title);
    out << "</footer></div></div><p class='hint'>Made by SeleneWatch from the stacks of the session, which are unchanged.</p></section></main><script>"
        << QString::fromUtf8(reportJs) << "</script></html>";
    out.flush();
    if (out.status() != QTextStream::Ok || !file.commit()) { error = "The report could not be saved: " + file.errorString(); return {}; }
    return folder.filePath("report.html");
}
