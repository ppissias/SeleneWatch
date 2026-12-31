#include "ui/acknowledgements_dialog.h"

#include "ui/widgets/theme.h"

#include <QtCore/QEvent>
#include <QtCore/QFile>
#include <QtGui/QFontDatabase>
#include <QtGui/QPalette>
#include <QtGui/QPixmap>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QTabWidget>
#include <QtWidgets/QTextBrowser>
#include <QtWidgets/QVBoxLayout>

namespace {

QTextBrowser* makeHtmlBrowser(QWidget* parent, const QString& objectName)
{
    auto* browser = new QTextBrowser(parent);
    browser->setObjectName(objectName);
    browser->setOpenExternalLinks(true);
    browser->setFrameShape(QFrame::NoFrame);
    browser->document()->setDocumentMargin(14);
    return browser;
}

QColor mutedColorFor(const QPalette& pal)
{
    const QColor fg = pal.color(QPalette::WindowText);
    const QColor bg = pal.color(QPalette::Base);
    return QColor(
        (fg.red() * 68 + bg.red() * 32) / 100,
        (fg.green() * 68 + bg.green() * 32) / 100,
        (fg.blue() * 68 + bg.blue() * 32) / 100);
}

QColor ruleColorFor(const QPalette& pal)
{
    const QColor fg = pal.color(QPalette::WindowText);
    const QColor bg = pal.color(QPalette::Base);
    return QColor(
        (fg.red() * 25 + bg.red() * 75) / 100,
        (fg.green() * 25 + bg.green() * 75) / 100,
        (fg.blue() * 25 + bg.blue() * 75) / 100);
}

} // namespace

AcknowledgementsDialog::AcknowledgementsDialog(QWidget* parent)
    : QDialog(parent)
{
    setObjectName("acknowledgementsDialog");
    setWindowTitle("Credits & Acknowledgements");
    setModal(false);
    resize(820, 640);

    auto* layout = new QVBoxLayout(this);
    tabs_ = new QTabWidget(this);
    tabs_->setObjectName("acknowledgementsTabs");

    softwareBrowser_ = makeHtmlBrowser(tabs_, "acknowledgementsSoftwareBrowser");
    referencesBrowser_ = makeHtmlBrowser(tabs_, "acknowledgementsReferencesBrowser");
    formatsBrowser_ = makeHtmlBrowser(tabs_, "acknowledgementsFormatsBrowser");

    tabs_->addTab(softwareBrowser_, "Software && Utilities");
    tabs_->addTab(referencesBrowser_, "Scientific References");
    tabs_->addTab(formatsBrowser_, "Formats && Standards");
    layout->addWidget(tabs_, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::close);
    layout->addWidget(buttons);

    populateTabs();
}

void AcknowledgementsDialog::changeEvent(QEvent* event)
{
    QDialog::changeEvent(event);
    if (event && (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange))
        populateTabs();
}

void AcknowledgementsDialog::populateTabs()
{
    if (!softwareBrowser_ || !referencesBrowser_ || !formatsBrowser_) return;
    softwareBrowser_->setHtml(wrapHtml(softwareUtilitiesHtml()));
    referencesBrowser_->setHtml(wrapHtml(scientificReferencesHtml()));
    formatsBrowser_->setHtml(wrapHtml(formatsStandardsHtml()));
}

QString AcknowledgementsDialog::wrapHtml(const QString& body) const
{
    const QPalette pal = palette();
    const QString textHex = pal.color(QPalette::WindowText).name();
    const QString linkHex = pal.color(QPalette::Link).name();
    const QString mutedHex = mutedColorFor(pal).name();
    const QString ruleHex = ruleColorFor(pal).name();
    return QString(
        "<html><head><style>"
        "body { font-family: sans-serif; font-size: 10pt; color: %1; }"
        "h3 { margin-top: 10px; margin-bottom: 6px; font-size: 11pt; }"
        "h4 { margin-top: 10px; margin-bottom: 4px; font-size: 10pt; }"
        "p { margin-top: 4px; margin-bottom: 8px; line-height: 1.4; }"
        "ul { margin-top: 4px; margin-bottom: 8px; }"
        "li { margin-bottom: 6px; line-height: 1.35; }"
        "a { color: %2; text-decoration: underline; }"
        ".muted { color: %3; font-size: 9pt; }"
        "hr { border: 0; border-top: 1px solid %4; margin: 12px 0 8px 0; }"
        "</style></head><body>%5</body></html>")
        .arg(textHex, linkHex, mutedHex, ruleHex, body);
}

QString AcknowledgementsDialog::logoCard(const QString& resourcePath, int width, int height,
    const QString& contentHtml) const
{
    // A white badge keeps dark-ink logos readable in dark theme; soften it in Red night vision.
    const bool nightRed = currentUiTheme() == UiTheme::NightRed;
    const QString badgeBg = nightRed ? QStringLiteral("#4a1515") : QStringLiteral("#ffffff");
    const QString badgeBorder = nightRed ? QStringLiteral("#7a2525") : QStringLiteral("#777777");
    return QString(
        "<table cellpadding='0' cellspacing='0' border='0' width='100%' style='margin-bottom: 8px;'>"
        "<tr>"
        "<td width='84' valign='middle'>"
        "  <table cellpadding='4' cellspacing='0' border='0' bgcolor='%1' "
        "         style='border: 1px solid %2;' width='80'>"
        "    <tr><td align='center' valign='middle' height='40'>"
        "      <img src='%3' width='%4' height='%5'>"
        "    </td></tr>"
        "  </table>"
        "</td>"
        "<td width='12'>&nbsp;</td>"
        "<td valign='middle'>%6</td>"
        "</tr>"
        "</table>")
        .arg(badgeBg, badgeBorder, resourcePath)
        .arg(width).arg(height)
        .arg(contentHtml);
}

QString AcknowledgementsDialog::softwareUtilitiesHtml() const
{
    return QString(
        "<h3>Open Source Software &amp; Libraries</h3>"
        "<p>SeleneWatch is built with the following open-source libraries and components. "
        "Full license texts ship in the <i>licenses</i> folder beside SeleneWatch.exe, and "
        "<code>THIRD_PARTY_LICENSES.md</code> gives each project's source and obligations.</p>"
        "<ul>"
        "  <li><b>Qt 6</b> by The Qt Company and contributors (<a href='https://www.qt.io'>qt.io</a>) &mdash; "
        "      Desktop interface, images, networking and threads, dynamically linked under the GNU LGPL v3.</li>"
        "  <li><b>OpenCV</b> by the OpenCV team (<a href='https://opencv.org'>opencv.org</a>) &mdash; "
        "      Edge-aware debayering, phase-correlation burst alignment and live Lunar Atlas drift tracking, "
        "      rigid Euclidean/ECC lunar alignment, pyramidal Lucas&ndash;Kanade point matching for tile alignment, "
        "      Lanczos resampling, bilateral pre-denoise, linear unsharp "
        "      masking, morphological/distance-transform region masking, median filtering and connected-component "
        "      segmentation for time-lapse levels and planet masks, normalised template matching for re-aligning stacks, "
        "      SIFT/FLANN/RANSAC/CLAHE orthographic template matching for the offline local lunar plate solver, and "
        "      TIFF decoding of Lunar Atlas stills, under the Apache License 2.0. The libraries built into OpenCV "
        "      (among them LibTIFF, libjpeg-turbo, libpng, OpenJPEG, zlib and Intel IPP) keep their own notices in the "
        "      <i>licenses</i> folder.</li>"
        "  <li><b>CFITSIO</b> by NASA/GSFC HEASARC (<a href='https://heasarc.gsfc.nasa.gov/fitsio/'>heasarc.gsfc.nasa.gov/fitsio</a>) &mdash; "
        "      Reading and writing linear 32-bit floating-point FITS stacks with astronomy metadata headers, and reading "
        "      8- and 16-bit integer and 32-bit floating-point FITS stills in Lunar Atlas, "
        "      under the NASA permissive open-source license.</li>"
        "  <li><b>FFmpeg</b> by the FFmpeg developers (<a href='https://ffmpeg.org'>ffmpeg.org</a>) &mdash; "
        "      External LGPLv3 shared build (<code>win64-lgpl-shared</code>, with <code>libopenh264</code>) for "
        "      encoding MP4, palette-optimized GIF time-lapses and compact event clip previews.</li>"
        "  <li><b>QR Code generator library</b> by Project Nayuki "
        "      (<a href='https://www.nayuki.io/page/qr-code-generator-library'>nayuki.io</a>) &mdash; "
        "      Generates the QR code for <b>Session &rarr; Status on your phone</b>, under the MIT License.</li>"
        "  <li><b>Go standard library &amp; <code>modernc.org/sqlite</code></b> "
        "      (<a href='https://go.dev/'>go.dev</a>, <a href='https://pkg.go.dev/modernc.org/sqlite'>pkg.go.dev/modernc.org/sqlite</a>) &mdash; "
        "      Pure-Go HTTP/JSON server and embedded SQLite database compiled into the standalone "
        "      <code>SeleneWatchServer.exe</code> collaboration server together with the small Go modules they need, "
        "      under BSD-3-Clause, MIT and SQLite Public Domain.</li>"
        "</ul>"
        "<h3>Camera &amp; Mount Software</h3>"
        "<p>Camera SDKs for <b>ZWO</b> (bundled under its MIT-worded license), <b>QHYCCD</b>, "
        "<b>Player One</b> and <b>ToupTek</b> cameras (observer-installed runtimes), and the "
        "<a href='https://ascom-standards.org/'><b>ASCOM Platform</b></a> for mount guiding.</p>"
        "<p><a href='https://www.hnsky.org/astap.htm'><b>ASTAP</b></a> by Han Kleijn and "
        "<a href='https://github.com/Jusas/WatneyAstrometry'><b>Watney Astrometry</b></a> by Jussi Saarivirta are star-field "
        "plate solvers: separate programs that the observer installs. SeleneWatch starts the one chosen in "
        "<b>Settings &rarr; Configure plate solving&hellip;</b>. The stars of the simulated camera are read from the star "
        "database of ASTAP on this PC, which was made from data of the European Space Agency (ESA) mission "
        "<a href='https://www.cosmos.esa.int/gaia'><b>Gaia</b></a>, processed by the Gaia Data Processing and Analysis "
        "Consortium (DPAC).</p>"
        "<p>The orbits of the planets follow Simon and others (1994), with the numbers of "
        "<a href='https://github.com/liberfa/erfa'><b>ERFA</b></a> (BSD 3-Clause License).</p>"
        "<h3>External Online Services</h3>"
        "<ul>"
        "  <li><b>SkySolver</b> (<a href='https://skysolver.app'>skysolver.app</a>) &mdash; "
        "      Optional free, anonymous lunar plate-solving REST API (<code>/api/v1/solve/moon</code>) used only "
        "      when the observer selects <b>Local &rarr; SkySolver fallback</b> or <b>SkySolver (online)</b> in the "
        "      <b>Lunar Atlas</b> workspace, selects <b>Local -&gt; SkySolver fallback</b> or <b>SkySolver only</b> "
        "      under <b>Determine Lunar Coordinates</b> in <b>Flashes</b>, or clicks <b>Solve lunar position (SkySolver)</b> "
        "      in a lunar flash candidate report (<code>flash-&lt;n&gt;.html</code>), to determine selenographic coordinates, "
        "      orientation and pixel scale. The default offline local solver runs entirely on bundled NASA LRO/LOLA maps.</li>"
        "</ul>"
        "<p>To find the star of an asteroid occultation by its name, SeleneWatch asks these services, only when the "
        "observer looks for a star:</p>")
        + logoCard(":/docs/images/logos/esa.png", 72, 28,
            "<b>European Space Agency (ESA)</b> &mdash; <a href='https://www.cosmos.esa.int/web/gaia'>Gaia DR3</a>: "
            "place, movement and brightness of the star and of its neighbours, from the "
            "<a href='https://gea.esac.esa.int/archive/'>Gaia archive of ESA</a>, from VizieR and from "
            "<a href='https://gaia.ari.uni-heidelberg.de/'>ARI Heidelberg</a>."
            "<p class='muted'>Credit: ESA/Gaia/DPAC. Gaia data are processed by the "
            "<a href='https://www.cosmos.esa.int/web/gaia/dpac/consortium'>Data Processing and Analysis Consortium</a>; "
            "national institutions support DPAC through the Gaia Multilateral Agreement. Requested references: "
            "<a href='https://doi.org/10.1051/0004-6361/201629272'>Gaia Collaboration (2016), mission paper</a>, and "
            "<a href='https://doi.org/10.1051/0004-6361/202243940'>Gaia Collaboration (2023), DR3 release paper</a>. "
            "<a href='https://gea.esac.esa.int/archive/documentation/GDR3/Miscellaneous/sec_credit_and_citation_instructions/'>"
            "Gaia citation guidance</a>.</p>")
        + logoCard(":/docs/images/logos/cds.png", 67, 40,
            "<b>CDS (Centre de Donn&eacute;es astronomiques de Strasbourg)</b> &mdash; "
            "<a href='https://simbad.cds.unistra.fr/simbad/'>SIMBAD</a> for the names of stars "
            "(<a href='https://doi.org/10.1051/aas:2000332'>Wenger et al. 2000</a>) and "
            "<a href='https://vizier.cds.unistra.fr/'>VizieR</a> for UCAC4, Tycho-2 and Gaia DR3 "
            "(<a href='https://doi.org/10.1051/aas:2000169'>Ochsenbein, Bauer &amp; Marcout 2000</a>; "
            "<a href='https://doi.org/10.26093/cds/vizier'>service DOI</a>), also from their copies in the USA and South Africa.")
        + QString("<h3>Development &amp; Packaging</h3>"
        "<p><a href='https://cmake.org/'>CMake</a> and <a href='https://ninja-build.org/'>Ninja</a> build the "
        "application; <b>Qt Test</b> and <b>CTest</b> run the automated suites; CPack and "
        "<a href='https://wixtoolset.org/'>WiX Toolset 3</a> create the Windows <code>.msi</code> installer "
        "and <code>.zip</code> archive.</p>"
        "<hr>"
        "<h3>AI Coding Assistants</h3>"
        "<p>The development of SeleneWatch has been supported by these AI coding assistants:</p>")
        + logoCard(":/docs/images/logos/claude.png", 36, 36,
            "<b>Claude</b> by Anthropic (<a href='https://www.anthropic.com/claude'>Claude</a>).")
        + logoCard(":/docs/images/logos/openai.png", 36, 36,
            "<b>Codex</b> by OpenAI (<a href='https://openai.com/codex/'>Codex</a>).")
        + logoCard(":/docs/images/logos/gemini.png", 36, 36,
            "<b>Gemini</b> by Google (<a href='https://gemini.google.com/'>Gemini</a>).")
        + "<p><b>DeepSeek</b> by DeepSeek (<a href='https://www.deepseek.com/'>DeepSeek</a>).</p>"
          "<p class='muted'>Logos are trademarks of their respective owners.</p>";
}

QString AcknowledgementsDialog::scientificReferencesHtml() const
{
    return QString(
        "<h3>Scientific References &amp; Algorithms</h3>"
        "<p>SeleneWatch's design is original work. References below cover established methods and published "
        "reference values implemented directly in SeleneWatch's own code (algorithms and formats supplied by "
        "libraries such as OpenCV and CFITSIO are credited through those libraries on the <i>Software &amp; Utilities</i> "
        "tab). Each entry identifies its contribution; related literature is omitted unless it supplies an additional "
        "method used here. File formats and interfaces implemented directly in SeleneWatch are on the "
        "<i>Formats &amp; Standards</i> tab.</p>"
        "<h4>Detecting changes in the image</h4>"
        "<ul>"
        "  <li><b>Wren, Azarbayejani, Darrell &amp; Pentland (1997)</b> &mdash; "
        "      <i>Pfinder: Real-Time Tracking of the Human Body</i>, "
        "      <a href='https://doi.org/10.1109/34.598236'>IEEE TPAMI 19(7), 780&ndash;785</a>.<br>"
        "      <span class='muted'>Per-pixel running Gaussian background model in <code>FlashDetector</code> "
        "      and <code>clip_overview</code>, forgetting with a time constant in seconds and holding firing pixels out of the model.</span></li>"
        "  <li><b>Hampel (1974)</b> &mdash; <i>The Influence Curve and Its Role in Robust Estimation</i>, "
        "      <a href='https://doi.org/10.1080/01621459.1974.10482962'>JASA 69(346), 383&ndash;393</a>.<br>"
        "      <span class='muted'>Robust MAD &times; 1.4826 scale estimator for the sampled noise floor in "
        "      <code>FlashDetector</code> and <code>clip_overview</code>, structured-scene noise in <code>FeatureLock</code>, "
        "      outlier rejection in the lunar-limb fit (<code>lunar_limb</code>), residual, wavelet (the finest layer's, "
        "      or each layer's with the earlier shared threshold) and dual-region sky noise scales in <code>stack_processor</code>, and sigma-clipped sky-annulus "
        "      photometry in <code>flash_photometry</code>.</span></li>"
        "  <li><b>Welford (1962)</b> &mdash; <i>Note on a Method for Calculating Corrected Sums of Squares and Products</i>, "
        "      <a href='https://doi.org/10.1080/00401706.1962.10490022'>Technometrics 4(3), 419&ndash;420</a>.<br>"
        "      <span class='muted'>One-pass running mean and variance used in <code>FrameTimingMeter</code> "
        "      and <code>auto_tune</code>.</span></li>"
        "  <li><b>Turin (1960)</b> &mdash; <i>An Introduction to Matched Filters</i>, "
        "      <a href='https://doi.org/10.1109/TIT.1960.1057571'>IRE Trans. Inf. Theory 6(3), 311&ndash;329</a>.<br>"
        "      <span class='muted'>The faint search (<code>FaintFlashSearch</code>): the difference from the learned "
        "      picture, in multiples of its noise, is matched with a spot as wide as a point of light, on one frame and in "
        "      the sum of three.</span></li>"
        "  <li><b>Stetson (1987)</b> &mdash; <i>DAOPHOT: A Computer Program for Crowded-Field Stellar Photometry</i>, "
        "      <a href='https://doi.org/10.1086/131977'>PASP 99, 191&ndash;222</a>.<br>"
        "      <span class='muted'>Telling a point of light from a particle hit by fitting both a Gaussian spot and "
        "      something narrower: in the enhanced flash detection and the recovery checks of <b>Watch together</b> "
        "      (<code>fitFlashSpot</code>), and for the faint search's too sharp spots.</span></li>"
        "  <li><b>Gumbel (1958)</b> &mdash; <i>Statistics of Extremes</i>, "
        "      <a href='https://doi.org/10.7312/gumb92958'>Columbia University Press</a>.<br>"
        "      <span class='muted'>The law for the largest of many chance values, with which <b>Measure noise level</b> and "
        "      auto-tune work out how high the noise reaches about once a minute (<code>noise_level</code>).</span></li>"
        "  <li><b>Reichenbach, Park &amp; Narayanswamy (1991)</b> &mdash; <i>Characterizing Digital Image Acquisition "
        "      Devices</i>, "
        "      <a href='https://doi.org/10.1117/12.55783'>Optical Engineering 30(2), 170&ndash;177</a>.<br>"
        "      <span class='muted'>The slanted-edge method: an edge that crosses the pixels at an angle shows the blur more "
        "      finely than one pixel. <b>Measure on the Moon's limb</b> uses it on the sunlit and the earthlit limb "
        "      (<code>point_spread</code>).</span></li>"
        "</ul>"
        "<h4>Keeping the field (feature lock &amp; guiding)</h4>"
        "<ul>"
        "  <li><b>Lewis (1995)</b> &mdash; <i>Fast Normalized Cross-Correlation</i>, Vision Interface 1995 "
        "      (<a href='https://www.scribblethink.org/Work/nvisionInterface/nip.html'>author's expanded version</a>).<br>"
        "      <span class='muted'>Zero-mean normalised cross-correlation in <code>FeatureLock</code>, with the paper's "
        "      running-sum tables (integral images) giving each window's mean and variance; the cross term is summed "
        "      directly rather than by FFT, and the peak is refined by a parabolic sub-pixel fit.</span></li>"
        "  <li><b>Immerk&aelig;r (1996)</b> &mdash; <i>Fast Noise Variance Estimation</i>, "
        "      <a href='https://doi.org/10.1006/cviu.1996.0060'>CVIU 64(2), 300&ndash;302</a>.<br>"
        "      <span class='muted'>The 3&times;3 second-difference operator (factor 6), paired with Hampel's MAD &times; 1.4826 "
        "      scale instead of the paper's mean, in <code>FeatureLock::pixelNoise</code> to measure pixel noise on structured lunar scenes.</span></li>"
        "  <li><b>Harris &amp; Stephens (1988)</b> &mdash; <i>A Combined Corner and Edge Detector</i>, "
        "      <a href='https://doi.org/10.5244/C.2.23'>Alvey Vision Conference, 23.1&ndash;23.6</a>.<br>"
        "      <span class='muted'>The two eigenvalues of the summed gradient products tell detail in both directions from "
        "      a straight edge. <code>FeatureLock</code> refuses a box whose detail runs in one direction only.</span></li>"
        "  <li><b>Keys (1981)</b> &mdash; <i>Cubic Convolution Interpolation for Digital Image Processing</i>, "
        "      <a href='https://doi.org/10.1109/TASSP.1981.1163711'>IEEE Trans. Acoust., Speech, Signal Process. 29(6), 1153&ndash;1160</a>.<br>"
        "      <span class='muted'>Reading the learned picture between its pixels while the faint search follows the "
        "      drifting Moon (<code>FaintFlashSearch</code>).</span></li>"
        "</ul>"
        "<h4>Time-lapse brightness levelling, sharpening &amp; tone-mapping</h4>"
        "<ul>"
        "  <li><b>Huber (1964)</b> &mdash; <i>Robust Estimation of a Location Parameter</i>, "
        "      <a href='https://doi.org/10.1214/aoms/1177703732'>Ann. Math. Statist. 35(1), 73&ndash;101</a>.<br>"
        "      <span class='muted'>Huber-reweighted iteratively reweighted least squares (IRLS) implemented in "
        "      <code>stack_processor</code> to fit affine brightness levelling between aligned stacks without cloud-edge bias.</span></li>"
        "  <li><b>Starck, Fadili &amp; Murtagh (2007)</b> &mdash; <i>The Undecimated Wavelet Decomposition and its Reconstruction</i>, "
        "      <a href='https://doi.org/10.1109/TIP.2006.887733'>IEEE TIP 16(2), 297&ndash;309</a>.<br>"
        "      <span class='muted'>Six-layer isotropic undecimated (<i>&agrave; trous</i>) B3-spline "
        "      (<code>[1, 4, 6, 4, 1]/16</code>) wavelet decomposition, with dyadic or linear layer sizes, and additive "
        "      reconstruction implemented directly in <code>stack_processor</code> (<code>applyLinearSharpening</code>).</span></li>"
        "  <li><b>Starck &amp; Murtagh (1998)</b> &mdash; <i>Automatic Noise Estimation from the Multiresolution Support</i>, "
        "      <a href='https://doi.org/10.1086/316124'>PASP 110(744), 193&ndash;199</a>.<br>"
        "      <span class='muted'>The default wavelet noise floor in <b>Process time-lapse</b>: each layer's noise as the image "
        "      noise times that layer's white-noise ratio (computed from the B3 kernels in <code>waveletNoiseRatios</code>), with the "
        "      image noise taken from the finest layer, in <code>stack_processor</code>.</span></li>"
        "  <li><b>Richardson (1972)</b> &mdash; <i>Bayesian-Based Iterative Method of Image Restoration</i>, "
        "      <a href='https://doi.org/10.1364/JOSA.62.000055'>JOSA 62(1), 55&ndash;59</a>, &amp; "
        "      <b>Lucy (1974)</b> &mdash; <i>An iterative technique for the rectification of observed distributions</i>, "
        "      <a href='https://doi.org/10.1086/111605'>AJ 79, 745&ndash;754</a>.<br>"
        "      <span class='muted'>The same iteration, found independently, credited to both: <b>Deconvolution &rarr; "
        "      Lucy&ndash;Richardson</b> in <b>Process time-lapse</b>, implemented in <code>stack_processor</code>.</span></li>"
        "  <li><b>Dey, Blanc-F&eacute;raud, Zimmer, Roux, Kam, Olivo-Marin &amp; Zerubia (2006)</b> &mdash; "
        "      <i>Richardson-Lucy algorithm with total variation regularization for 3D confocal microscope deconvolution</i>, "
        "      <a href='https://doi.org/10.1002/jemt.20294'>Microsc. Res. Tech. 69(4), 260&ndash;266</a>.<br>"
        "      <span class='muted'>The total-variation term that holds back noise in the Lucy&ndash;Richardson iterations: "
        "      <b>Regularisation</b> under <b>Deconvolution &rarr; Lucy&ndash;Richardson</b>, in <code>stack_processor</code>.</span></li>"
        "  <li><b>Wiener (1949)</b> &mdash; <i>Extrapolation, Interpolation, and Smoothing of Stationary Time Series</i>, Technology Press of MIT &amp; John Wiley &amp; Sons.<br>"
        "      <span class='muted'><b>Deconvolution &rarr; Wiener</b> in <b>Process time-lapse</b>: one-step deconvolution with a "
        "      constant noise-to-signal ratio (<b>Regularisation</b>), in <code>stack_processor</code>.</span></li>"
        "  <li><b>Moffat (1969)</b> &mdash; <i>A Theoretical Investigation of Focal Stellar Images in the Photographic Emulsion "
        "      and Application to Photographic Photometry</i>, "
        "      <a href='https://ui.adsabs.harvard.edu/abs/1969A%26A.....3..455M'>A&amp;A 3, 455</a>.<br>"
        "      <span class='muted'>The <b>Moffat</b> blur shape (with <b>Moffat beta</b>) for deconvolution in "
        "      <b>Process time-lapse</b>, in <code>stack_processor</code>.</span></li>"
        "  <li><b>Levenberg (1944)</b> &mdash; <i>A Method for the Solution of Certain Non-Linear Problems in Least Squares</i>, "
        "      <a href='https://doi.org/10.1090/qam/10666'>Q. Appl. Math. 2(2), 164&ndash;168</a>, &amp; "
        "      <b>Marquardt (1963)</b> &mdash; <i>An Algorithm for Least-Squares Estimation of Nonlinear Parameters</i>, "
        "      <a href='https://doi.org/10.1137/0111030'>J. SIAM 11(2), 431&ndash;441</a>.<br>"
        "      <span class='muted'>The damped least-squares fit of a blurred step to brightness profiles across the lunar limb: "
        "      <b>Measure on limb</b> in <b>Process time-lapse</b> (<code>measureLimbPsf</code> in <code>stack_processor</code>).</span></li>"
        "  <li><b>Donoho (1995)</b> &mdash; <i>De-Noising by Soft-Thresholding</i>, "
        "      <a href='https://doi.org/10.1109/18.382009'>IEEE Trans. Inf. Theory 41(3), 613&ndash;627</a>.<br>"
        "      <span class='muted'>Per-layer soft-threshold wavelet noise shrinkage (paired with Hampel's MAD &times; 1.4826 "
        "      noise-floor scale) in <code>stack_processor</code>.</span></li>"
        "  <li><b>Lupton, Blanton, Fekete, Hogg, O'Mullane, Szalay &amp; Wherry (2004)</b> &mdash; "
        "      <i>Preparing Red-Green-Blue Images from CCD Data</i>, "
        "      <a href='https://doi.org/10.1086/382245'>PASP 116(816), 133&ndash;137</a>.<br>"
        "      <span class='muted'>Colour-preserving luminance-ratio <code>asinh</code> stretch with hue-preserving "
        "      highlight scaling implemented directly in <code>stack_processor</code> (<code>applyStretchCurve</code>) "
        "      for global and dual-region planet/moon video tone-mapping.</span></li>"
        "  <li><b>Kabsch (1976)</b> &mdash; <i>A Solution for the Best Rotation to Relate Two Sets of Vectors</i>, "
        "      <a href='https://doi.org/10.1107/S0567739476001873'>Acta Cryst. A 32(5), 922&ndash;923</a>.<br>"
        "      <span class='muted'>The best shift and rotation between two sets of points, in its form for a plane, when "
        "      stacks are aligned (<code>tile_alignment</code>).</span></li>"
        "  <li><b>Kalal, Mikolajczyk &amp; Matas (2010)</b> &mdash; <i>Forward-Backward Error: Automatic Detection of "
        "  Tracking Failures</i>, "
        "      <a href='https://doi.org/10.1109/ICPR.2010.675'>ICPR 2010, 2756&ndash;2759</a>.<br>"
        "      <span class='muted'>Tile alignment matches each point to the picture and back, and drops a point that does "
        "      not return to its place (<code>tile_alignment</code>).</span></li>"
        "  <li><b>Westerweel &amp; Scarano (2005)</b> &mdash; <i>Universal Outlier Detection for PIV Data</i>, "
        "      <a href='https://doi.org/10.1007/s00348-005-0016-6'>Experiments in Fluids 39(6), 1096&ndash;1100</a>.<br>"
        "      <span class='muted'>Tile alignment drops a point whose movement is far from the median of its neighbours, "
        "      measured by their own scatter (<code>tile_alignment</code>).</span></li>"
        "</ul>"
        "<h4>Sun, Moon positions &amp; offline lunar shading</h4>"
        "<ul>"
        "  <li><b>Meeus (1998)</b> &mdash; <a href='https://shopatsky.com/products/astronomical-algorithms-2nd-edition'><i>Astronomical Algorithms</i>, 2nd ed.</a>, Willmann-Bell.<br>"
        "      <span class='muted'>Through NOAA's Solar Calculator (<a href='https://gml.noaa.gov/grad/solcalc/calcdetails.html'>calculation details</a>) "
        "      for <code>sunAltitudeDegrees</code> (dusk-to-dawn scheduling), GMST in <code>moonAltitudeDegrees</code>, "
        "      and Chapters 12, 25, 47 (truncated ELP-2000/82 periodic series) and 53 (optical libration &amp; selenographic "
        "      solar coordinates) in <code>computeLunarEphemeris</code> (<code>local_lunar_solver</code>).</span></li>"
        "  <li><b>S&aelig;mundsson (1986)</b> &mdash; <i>Atmospheric Refraction</i>, Sky &amp; Telescope 72, 70.<br>"
        "      <span class='muted'>The refraction in <code>refractionDegrees</code>, also used for how much the air flattens "
        "      the Moon's disk in the reports.</span></li>"
        "  <li><b>Lommel (1887)</b> &mdash; <i>Die Photometrie der diffusen Zur&uuml;ckwerfung</i>, "
        "      Sitzungsber. K. Bayer. Akad. Wiss. 17, 95&ndash;132, &amp; <b>Seeliger (1887)</b> &mdash; "
        "      <i>Zur Theorie der Beleuchtung der grossen Planeten, insbesondere des Saturn</i>, "
        "      Abh. K. Bayer. Akad. Wiss. 16(2), 405&ndash;516.<br>"
        "      <span class='muted'>Lommel&ndash;Seeliger lunar photometric scattering law (&mu;<sub>0</sub> / (&mu;<sub>0</sub> + &mu;)) "
        "      blended with Lambertian shading over LOLA DEM surface slopes and LROC WAC albedo in <code>LocalLunarSolver</code> "
        "      to render phase-matched orthographic lunar templates for offline plate solving and crater relief thumbnails.</span></li>"
        "  <li><b>Snyder (1987)</b> &mdash; <i>Map Projections&mdash;A Working Manual</i>, "
        "      <a href='https://doi.org/10.3133/pp1395'>USGS Professional Paper 1395</a>.<br>"
        "      <span class='muted'>Forward and inverse spherical orthographic projection formulas used in "
        "      <code>LunarView</code> and <code>LocalLunarSolver</code> to project selenographic coordinates onto the camera frame.</span></li>"
        "  <li><b>The Astronomical Almanac</b> (USNO / HMNAO), <i>Low-Precision Formulae for Geocentric Coordinates of the Moon</i> &mdash; "
        "      adapted from <b>Van Flandern &amp; Pulkkinen (1979)</b>, <i>Low-Precision Formulae for Planetary Positions</i>, "
        "      <a href='https://doi.org/10.1086/190623'>ApJS 41, 391&ndash;411</a>.<br>"
        "      <span class='muted'>Geocentric lunar longitude, latitude and horizontal parallax series with topocentric parallax correction "
        "      in <code>moonAltitudeDegrees</code>, for ending a session when the Moon sets below a chosen altitude.</span></li>"
        "  <li><b>K&aring;sa (1976)</b> &mdash; <i>A Circle Fitting Procedure and Its Error Analysis</i>, "
        "      <a href='https://doi.org/10.1109/TIM.1976.6312298'>IEEE Trans. Instrum. Meas. IM-25(1), 8&ndash;14</a>.<br>"
        "      <span class='muted'>The circle through the points of the Moon's limb in "
        "      <code>LocalLunarSolver</code>.</span></li>"
        "  <li><b>Lieske, Lederle, Fricke &amp; Morando (1977)</b> &mdash; <i>Expressions for the Precession Quantities "
        "  Based upon the IAU (1976) System of Astronomical Constants</i>, "
        "      <a href='https://ui.adsabs.harvard.edu/abs/1977A%26A....58....1L'>A&amp;A 58, 1&ndash;16</a>.<br>"
        "      <span class='muted'>Star positions of J2000 brought to the date of the observation, in "
        "      <code>polar_alignment</code>.</span></li>"
        "  <li><b>Reda &amp; Andreas (2004)</b> &mdash; <i>Solar position algorithm for solar radiation applications</i>, "
        "      <a href='https://doi.org/10.1016/j.solener.2003.12.003'>Solar Energy 76(5), 577&ndash;589</a>.<br>"
        "      <span class='muted'>Worked example used as a reference value in the automated tests of <code>sunAltitudeDegrees</code>; the algorithm itself is not implemented.</span></li>"
        "  <li><b>NASA JPL Horizons</b> (<a href='https://ssd.jpl.nasa.gov/horizons/'>ssd.jpl.nasa.gov/horizons</a>).<br>"
        "      <span class='muted'>Published topocentric lunar altitude tables serve as reference values in the automated tests of <code>moonAltitudeDegrees</code>; "
        "      SeleneWatch does not query Horizons at run time.</span></li>"
        "</ul>");
}

QString AcknowledgementsDialog::formatsStandardsHtml() const
{
    return QString(
        "<h3>Formats, Protocols &amp; Interfaces</h3>"
        "<p>File formats and observatory interfaces implemented directly in SeleneWatch:</p>"
        "<ul>"
        "  <li><b>SER Format (v3)</b> &mdash; Heiko Wilkens &amp; Grischa Hahn "
        "      (<a href='https://www.grischa-hahn.homepage.t-online.de/astro/ser/SER%20Doc%20V3b.pdf'>SER format specification</a>).<br>"
        "      <span class='muted'>Lossless astronomical video format with 100-ns UTC frame timestamps read and written by <code>SerReader</code> and <code>SerWriter</code>.</span></li>"
        "  <li><b>AVI 1.0 (RIFF) &amp; OpenDML AVI 2.0</b> &mdash; Microsoft RIFF AVI specification &amp; "
        "      OpenDML AVI M-JPEG File Format Subcommittee (<i>OpenDML AVI File Format Extensions, v1.02</i>).<br>"
        "      <span class='muted'>Uncompressed 8-bit/YUY2/RGB AVI and multi-part <code>AVIX</code>/<code>indx</code> "
        "      reading and writing implemented directly in <code>AviReader</code> and <code>AviWriter</code>.</span></li>"
        "  <li><b>ITU-R BT.709-6</b> (06/2015) &mdash; <i>Parameter values for the HDTV standards for production and "
        "      international programme exchange</i> (<a href='https://www.itu.int/rec/R-REC-BT.709'>itu.int</a>).<br>"
        "      <span class='muted'>The luminance weights 0.2126, 0.7152 and 0.0722 (item 3.2), applied to linear data to give "
        "      the brightness of colour frames and stacks in <code>stack_processor</code>: frame ranking and alignment while "
        "      stacking, re-alignment, brightness levelling, auto stretch, dual-region masks, <b>Sharpen brightness only</b> "
        "      and <b>Measure on limb</b>.</span></li>"
        "  <li><b>ASCOM Telescope Interface</b> &mdash; <a href='https://ascom-standards.org/'>ASCOM Initiative</a>.<br>"
        "      <span class='muted'>Late-bound COM calls in <code>ascom_mount</code> to read mount state and send guide pulses.</span></li>"
        "  <li><b>FireCapture</b> by Torsten Edelmann (<a href='https://www.firecapture.de/'>firecapture.de</a>).<br>"
        "      <span class='muted'>Companion FireCapture <code>.txt</code> capture logs parsed by <code>firecapture_log</code> during SER/AVI replay to recover camera settings and timestamps.</span></li>"
        "</ul>"
        "<hr>"
        "<h3>Sample Astronomical Imagery &amp; Data</h3>"
        "<p>Astronomical recordings and maps used as sample and test data to verify and illustrate SeleneWatch's "
        "watches in the documentation and website, and maps bundled for Lunar Atlas:</p>"
        "<ul>"
        "  <li><b>NASA / Joel Kowsky</b> (NASA Headquarters) &mdash; International Space Station lunar transit "
        "      sequence (16 March 2019, <code>NHQ201903160004</code>, "
        "      <a href='https://commons.wikimedia.org/wiki/File:ISS_Lunar_Transit_(NHQ201903160004).webm'>Wikimedia Commons</a>) "
        "      and solar transit sequence (24 June 2020, <code>NHQ202006240004</code>, "
        "      <a href='https://commons.wikimedia.org/wiki/File:ISS_Solar_Transit_(NHQ202006240004).webm'>Wikimedia Commons</a>).<br>"
        "      <span class='muted'>Replayed as sample data to verify and illustrate the shadows watch.</span></li>"
        "  <li><b>NASA's Marshall Space Flight Center (Meteoroid Environment Office) &amp; "
        "      NASA's Goddard Space Flight Center (Scientific Visualization Studio)</b> &mdash; "
        "      17 March 2013 Mare Imbrium lunar impact flash telescope recording "
        "      (<code>SVS 11806</code>, <a href='https://svs.gsfc.nasa.gov/11806'>svs.gsfc.nasa.gov/11806</a>).<br>"
        "      <span class='muted'>Replayed as sample data to verify and illustrate the lunar impact flashes watch.</span></li>"
        "  <li><b>NASA Scientific Visualization Studio &mdash; CGI Moon Kit (LROC WAC &amp; LOLA)</b> "
        "      (<a href='https://svs.gsfc.nasa.gov/4720'>svs.gsfc.nasa.gov/4720</a>, Ernie Wright, NASA / GSFC) &mdash; "
        "      Public-domain albedo and digital elevation maps bundled in <code>data/lunar_atlas/</code> powering "
        "      SeleneWatch's offline local lunar plate solver, north-up LRO crater close-ups and LOLA elevation profiles: "
        "      <b>LROC WAC</b> global albedo mosaic (NASA / GSFC / Arizona State University; "
        "      <b>Robinson et al. (2010)</b>, <i>Lunar Reconnaissance Orbiter Camera (LROC) Instrument Overview</i>, "
        "      <a href='https://doi.org/10.1007/s11214-010-9634-2'>Space Sci. Rev. 150, 81&ndash;124</a>) and "
        "      <b>LOLA</b> 16 px/deg DEM (NASA / GSFC LOLA Science Team; "
        "      <b>Smith et al. (2010)</b>, <i>The Lunar Orbiter Laser Altimeter Investigation on the Lunar Reconnaissance Orbiter Mission</i>, "
        "      <a href='https://doi.org/10.1007/s11214-009-9512-y'>Space Sci. Rev. 150, 209&ndash;241</a>).</li>"
        "  <li><b>IAU / USGS Gazetteer of Planetary Nomenclature</b> "
        "      (<a href='https://planetarynames.wr.usgs.gov/'>planetarynames.wr.usgs.gov</a>) &amp; "
        "      published historic lunar mission landing-site coordinates (Apollo, Surveyor, Luna / Lunokhod, "
        "      Chang'e, Chandrayaan-3) &mdash; "
        "      Public-domain selenographic coordinates and diameters for the curated nearside feature catalog "
        "      in <b>Lunar Atlas</b>.</li>"
        "  <li><b>Yanagisawa &amp; Kakinuma (2022)</b> &mdash; <i>A low-dispersion spectral video camera for observing "
        "      lunar impact flashes</i>, <a href='https://doi.org/10.1186/s40623-022-01575-9'>Earth, Planets and Space 74, 22</a>.<br>"
        "      <span class='muted'>Published <code>Flash170201.ser</code> recording used as an optional local CLI replay "
        "      regression fixture (not shipped).</span></li>"
        "  <li><b>NELIOTA</b> (<a href='https://neliota.astro.noa.gr/'>neliota.astro.noa.gr</a>) &mdash; "
        "      <i>The Lunar Impact Flashes Database was developed by the NELIOTA project, which was funded by the "
        "      European Space Agency (ESA) during its first two phases, and by the European Union&rsquo;s Horizon Europe "
        "      Programme in its third phase, with implementation by ESA.</i><br>"
        "      <span class='muted'>Earthshine lunar impact flash videos used as local test recordings for the flashes watch "
        "      and its detector benchmarks (not shipped).</span></li>"
        "  <li><b>Thejll, Gleisner &amp; Flynn (2016)</b> &mdash; <i>Lunar images using Earthshine telescopes</i>, "
        "      Mendeley Data v1, <a href='https://doi.org/10.17632/67tyxkj4sh.1'>doi:10.17632/67tyxkj4sh.1</a> (CC0 1.0).<br>"
        "      <span class='muted'>Frames of the Danish Meteorological Institute's earthshine telescope at Mauna Loa "
        "      (27 April 2012), made into a local test recording of an earthshine crescent with glare for area measurements "
        "      (not shipped).</span></li>"
        "</ul>"
        "<p class='muted'>All NASA imagery listed above is in the public domain; its use does not imply endorsement by NASA.</p>");
}

AboutDialog::AboutDialog(QWidget* parent, const QString& release, const QString& revision,
    std::function<void()> openAcknowledgements, std::function<void()> openAboutQt)
    : QDialog(parent)
{
    setObjectName("aboutDialog");
    setWindowTitle("About SeleneWatch");
    setModal(false);
    resize(620, 520);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 16, 16, 14);
    root->setSpacing(10);

    auto* headerRow = new QHBoxLayout;
    headerRow->setSpacing(16);

    auto* logoLabel = new QLabel(this);
    const QPixmap logo(":/icons/selenewatch-256.png");
    if (!logo.isNull())
        logoLabel->setPixmap(logo.scaled(88, 88, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    logoLabel->setAlignment(Qt::AlignTop | Qt::AlignHCenter);
    headerRow->addWidget(logoLabel);

    auto* metaCol = new QVBoxLayout;
    metaCol->setSpacing(4);
    auto* title = new QLabel(QString("<b>SeleneWatch %1</b>").arg(release), this);
    QFont titleFont = title->font();
    titleFont.setPointSizeF(titleFont.pointSizeF() * 1.4);
    title->setFont(titleFont);
    metaCol->addWidget(title);

    metaCol->addWidget(new QLabel(QString("Source revision %1  &middot;  Qt %2 (LGPLv3)").arg(revision, qVersion()), this));

    auto* summary = new QLabel(
        "Watches the Moon for impact flashes and shadows, explores lunar terrain with Live Lunar Atlas, "
        "watches the sky for meteors, aircraft, satellites and lightning, makes lunar and planetary time-lapses, "
        "scans recorded archives in batches, and keeps the evidence of each candidate.",
        this);
    summary->setWordWrap(true);
    metaCol->addWidget(summary);

    auto* repo = new QLabel(
        "Copyright &copy; 2026, Petros Pissias. Open source under the BSD 2-Clause License, shown below.<br>"
        "<a href=\"https://github.com/ppissias/SeleneWatch\">github.com/ppissias/SeleneWatch</a>",
        this);
    repo->setOpenExternalLinks(true);
    metaCol->addWidget(repo);
    headerRow->addLayout(metaCol, 1);
    root->addLayout(headerRow);

    auto* licenseEdit = new QPlainTextEdit(licenseText(), this);
    licenseEdit->setObjectName("aboutLicenseText");
    licenseEdit->setReadOnly(true);
    licenseEdit->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    root->addWidget(licenseEdit, 1);

    auto* notice = new QLabel(
        "The license texts of Qt and of the other bundled libraries are in the <i>licenses</i> folder beside "
        "SeleneWatch.exe, and <code>THIRD_PARTY_LICENSES.md</code> says where their source code is.",
        this);
    notice->setWordWrap(true);
    root->addWidget(notice);

    auto* bottomRow = new QHBoxLayout;
    bottomRow->setSpacing(8);
    bottomRow->addStretch(1);

    auto* ackButton = new QPushButton("Acknowledgements", this);
    ackButton->setObjectName("aboutAcknowledgementsButton");
    ackButton->setToolTip("Credits for libraries, tools, scientific methods and standards used by SeleneWatch.");
    connect(ackButton, &QPushButton::clicked, this, [openAcknowledgements = std::move(openAcknowledgements)] {
        if (openAcknowledgements) openAcknowledgements();
    });
    bottomRow->addWidget(ackButton);

    auto* qtButton = new QPushButton("About Qt", this);
    qtButton->setObjectName("aboutQtButton");
    connect(qtButton, &QPushButton::clicked, this, [openAboutQt = std::move(openAboutQt)] {
        if (openAboutQt) openAboutQt();
    });
    bottomRow->addWidget(qtButton);

    auto* closeButton = new QPushButton("Close", this);
    closeButton->setDefault(true);
    connect(closeButton, &QPushButton::clicked, this, &QDialog::close);
    bottomRow->addWidget(closeButton);

    root->addLayout(bottomRow);
}

QString AboutDialog::licenseText()
{
    QFile file(":/LICENSE");
    if (file.open(QIODevice::ReadOnly))
        return QString::fromUtf8(file.readAll()).replace("\r\n", "\n").trimmed();
    return QStringLiteral(
        "BSD 2-Clause License\n\n"
        "The full text is in LICENSE.txt beside SeleneWatch.exe and at "
        "https://github.com/ppissias/SeleneWatch.");
}
