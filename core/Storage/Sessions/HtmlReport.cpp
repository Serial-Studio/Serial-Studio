/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020-2025 Alex Spataru
 *
 * This file is licensed under the Serial Studio Commercial License.
 *
 * For commercial terms, see LICENSES/LicenseRef-SerialStudio-Commercial.txt.
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

#ifdef BUILD_COMMERCIAL

#  include "Sessions/HtmlReport.h"

#  include <algorithm>
#  include <cmath>
#  include <map>
#  include <QByteArray>
#  include <QCoreApplication>
#  include <QDateTime>
#  include <QDir>
#  include <QFile>
#  include <QFileInfo>
#  include <QImage>
#  include <QJsonArray>
#  include <QJsonDocument>
#  include <QJsonObject>
#  include <QMarginsF>
#  include <QMimeDatabase>
#  include <QPageLayout>
#  include <QPageSize>
#  include <QtDebug>
#  include <QTemporaryFile>
#  include <QTextStream>
#  include <QTimer>
#  include <QUrl>

#  ifdef SERIAL_STUDIO_WITH_WEBENGINE
#    include <QWebEnginePage>
#    include <QWebEngineProfile>
#  endif

#  include "Core/DataModel/Frame.h"
#  include "Sessions/LossLedger.h"

//--------------------------------------------------------------------------------------------------
// File-local helpers
//--------------------------------------------------------------------------------------------------

/**
 * @brief Escapes user-supplied text for safe placement in HTML body content.
 */
static QString escapeHtml(const QString& in)
{
  QString out;
  out.reserve(in.size());
  for (const QChar& c : in) {
    switch (c.unicode()) {
      case '&':
        out += QStringLiteral("&amp;");
        break;
      case '<':
        out += QStringLiteral("&lt;");
        break;
      case '>':
        out += QStringLiteral("&gt;");
        break;
      case '"':
        out += QStringLiteral("&quot;");
        break;
      case '\'':
        out += QStringLiteral("&#39;");
        break;
      default:
        out += c;
    }
  }
  return out;
}

/**
 * @brief Escapes text for a double-quoted CSS string inside the report's style element: '<' goes
 * out as a hex escape because an HTML parser closes that element at the first closing style tag,
 * and a raw line break would end the string and turn the rest of the text into declarations.
 */
static QString escapeCssString(QString s)
{
  s.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
  s.replace(QLatin1Char('"'), QStringLiteral("\\\""));
  s.replace(QLatin1Char('<'), QStringLiteral("\\3c "));
  s.replace(QLatin1Char('\n'), QStringLiteral("\\a "));
  s.replace(QLatin1Char('\r'), QStringLiteral("\\d "));
  return s;
}

/**
 * @brief Formats a double for tabular display (used in the cell text + the
 *        data-sort-value attribute that drives the sortable table comparator).
 */
static QString formatNumber(double v)
{
  if (!std::isfinite(v))
    // code-verify off
    return QStringLiteral("—");
  // code-verify on

  const double abs_v = std::fabs(v);
  if (abs_v != 0.0 && (abs_v < 1.0e-3 || abs_v >= 1.0e6))
    return QString::number(v, 'e', 2);

  return QString::number(v, 'f', 3);
}

/**
 * @brief Formats a millisecond duration as HH:MM:SS.
 */
static QString formatDuration(qint64 ms)
{
  if (ms <= 0)
    // code-verify off
    return QStringLiteral("—");
  // code-verify on

  const qint64 totalSeconds = ms / 1000;
  const qint64 hours        = totalSeconds / 3600;
  const qint64 minutes      = (totalSeconds / 60) % 60;
  const qint64 seconds      = totalSeconds % 60;

  return QString::asprintf("%02lld:%02lld:%02lld",
                           static_cast<long long>(hours),
                           static_cast<long long>(minutes),
                           static_cast<long long>(seconds));
}

/**
 * @brief Re-formats an ISO 8601 timestamp in the DB Explorer's display style.
 */
static QString formatDate(const QString& iso)
{
  if (iso.isEmpty())
    // code-verify off
    return QStringLiteral("—");
  // code-verify on

  const auto dt = QDateTime::fromString(iso, Qt::ISODate);
  if (!dt.isValid())
    return iso;

  // code-verify off
  return dt.toString(QStringLiteral("MMM d, yyyy — h:mm:ss AP"));
  // code-verify on
}

//--------------------------------------------------------------------------------------------------
// Constructor & destructor
//--------------------------------------------------------------------------------------------------

/**
 * @brief Creates an idle renderer. @c render() kicks the pipeline.
 */
Sessions::HtmlReport::HtmlReport(QObject* parent)
  : QObject(parent)
#  ifdef SERIAL_STUDIO_WITH_WEBENGINE
  , m_page(nullptr)
  , m_printStarted(false)
  , m_readinessAttempts(0)
#  endif
{}

/**
 * @brief Deletes the off-screen WebEngine page, if one was spun up.
 */
Sessions::HtmlReport::~HtmlReport()
{
#  ifdef SERIAL_STUDIO_WITH_WEBENGINE
  cleanupTempHtml();
  if (m_page) {
    m_page->deleteLater();
    m_page = nullptr;
  }
#  endif
}

//--------------------------------------------------------------------------------------------------
// Resource loading
//--------------------------------------------------------------------------------------------------

/**
 * @brief Reads a UTF-8 text resource from the Qt resource system.
 */
QString Sessions::HtmlReport::readResource(const QString& path)
{
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
    return QString();

  return QString::fromUtf8(file.readAll());
}

//--------------------------------------------------------------------------------------------------
// Entry point
//--------------------------------------------------------------------------------------------------

/**
 * @brief Orchestrates the render.
 */
void Sessions::HtmlReport::render(const ReportData& data,
                                  std::vector<DatasetSeries> series,
                                  const HtmlReportOptions& opts)
{
  if (!data.valid || opts.outputPath.isEmpty()) {
    Q_EMIT finished(QString(), false, tr("No session data or output path was provided."));
    return;
  }

  m_data   = data;
  m_series = std::move(series);
  m_opts   = opts;

#  ifndef SERIAL_STUDIO_WITH_WEBENGINE
  m_opts.format = HtmlReportOptions::Format::Html;
#  endif

  Q_EMIT progress(tr("Assembling report…"), 0.10);

  m_htmlCache = buildHtml();
  if (m_htmlCache.isEmpty()) {
    Q_EMIT finished(QString(), false, tr("Could not load the report template resources."));
    return;
  }

  Q_EMIT progress(tr("Writing output…"), 0.30);

  const QFileInfo outInfo(opts.outputPath);
  const QString stem = outInfo.completeBaseName();
  const QString dir  = outInfo.absolutePath();
  m_pdfPath          = opts.outputPath.endsWith(".pdf", Qt::CaseInsensitive)
                       ? opts.outputPath
                       : QStringLiteral("%1/%2.pdf").arg(dir, stem);
  m_htmlPath         = opts.outputPath.endsWith(".html", Qt::CaseInsensitive)
                       ? opts.outputPath
                       : QStringLiteral("%1/%2.html").arg(dir, stem);

  bool htmlOk = true;
  if (m_opts.format == HtmlReportOptions::Format::Html
      || m_opts.format == HtmlReportOptions::Format::Both)
    writeHtmlArtifact(m_htmlPath, m_htmlCache, htmlOk);

  const QString writeError =
    htmlOk ? QString()
           : tr("Could not write the report file. Verify that the destination folder is "
                "writable.");

  if (m_opts.format == HtmlReportOptions::Format::Html) {
    Q_EMIT finished(m_htmlPath, htmlOk, writeError);
    return;
  }

#  ifdef SERIAL_STUDIO_WITH_WEBENGINE
  if (!htmlOk && m_opts.format == HtmlReportOptions::Format::Both) {
    Q_EMIT finished(m_htmlPath, false, writeError);
    return;
  }

  startPdfRender(m_htmlCache, m_pdfPath);
#  endif
}

//--------------------------------------------------------------------------------------------------
// HTML assembly
//--------------------------------------------------------------------------------------------------

/**
 * @brief Loads the template + stylesheet + runtime + Chart.js and expands every ``{{PLACEHOLDER}}``
 * with the concrete value.
 */
QString Sessions::HtmlReport::buildHtml() const
{
  QString html           = readResource(QStringLiteral(":/templates/reports/session-report.html"));
  const QString css      = readResource(QStringLiteral(":/templates/reports/session-report.css"));
  const QString js       = readResource(QStringLiteral(":/templates/reports/session-report.js"));
  const QString chartJs  = readResource(QStringLiteral(":/chartjs/chart.umd.min.js"));
  const QString brandSvg = readResource(QStringLiteral(":/logo/icon.svg"));

  if (html.isEmpty() || css.isEmpty() || js.isEmpty() || chartJs.isEmpty())
    return QString();

  const QString coverHtml    = m_opts.includeCover ? buildCoverSection() : QString();
  const QString metadataHtml = m_opts.includeMetadata ? buildMetadataSection() : QString();
  const QString summaryHtml  = m_opts.includeStats ? buildSummarySection() : QString();
  const QString chartsHtml =
    (m_opts.includeCharts && !m_series.empty()) ? buildChartsSection() : QString();

  html.replace(QStringLiteral("{{CHART_JS}}"), chartJs);
  html.replace(QStringLiteral("{{REPORT_CSS}}"), css);
  html.replace(QStringLiteral("{{REPORT_JS}}"), js);
  html.replace(QStringLiteral("{{BRAND_ICON_SVG}}"), brandSvg);
  html.replace(
    QStringLiteral("{{DOCUMENT_TITLE}}"),
    escapeHtml(m_opts.documentTitle.isEmpty() ? tr("Session Report") : m_opts.documentTitle));
  html.replace(QStringLiteral("{{COVER_SECTION}}"), coverHtml);
  html.replace(QStringLiteral("{{METADATA_SECTION}}"), metadataHtml);
  html.replace(QStringLiteral("{{SUMMARY_SECTION}}"), summaryHtml);
  html.replace(QStringLiteral("{{CHARTS_SECTION}}"), chartsHtml);
  html.replace(QStringLiteral("{{REPORT_DATA_JSON}}"), buildReportDataJson());

  html.replace(QStringLiteral("{{PAGE_SIZE_CSS}}"), pageSizeCssValue());
  html.replace(QStringLiteral("{{PRINT_FOOTER_LEFT}}"), buildPrintFooterLeft());
  html.replace(QStringLiteral("{{PRINT_FOOTER_RIGHT}}"), buildPrintFooterRight());

  const auto chartMm = chartPagePrintableSize();
  html.replace(QStringLiteral("{{CHART_PAGE_WIDTH_MM}}"), QString::number(chartMm.width(), 'f', 1));
  html.replace(QStringLiteral("{{CHART_PAGE_HEIGHT_MM}}"),
               QString::number(chartMm.height(), 'f', 1));

  return html;
}

//--------------------------------------------------------------------------------------------------
// Section: cover
//--------------------------------------------------------------------------------------------------

/**
 * @brief Loads the cover logo as a base64 data URI img tag, SVG included: markup inlined into the
 * page would run any script the file carries, while an image never executes.
 */
QString Sessions::HtmlReport::buildCoverLogoMarkup() const
{
  if (m_opts.logoPath.isEmpty() || !QFileInfo::exists(m_opts.logoPath))
    return QString();

  const QString dataUri = encodeLogoAsDataUri(m_opts.logoPath);
  if (dataUri.isEmpty())
    return QString();

  return QStringLiteral("<img src=\"%1\" alt=\"\">").arg(dataUri);
}

/**
 * @brief Builds the first-page cover fragment: logo, company, title, subtitle.
 */
QString Sessions::HtmlReport::buildCoverSection() const
{
  const QString logoMarkup = buildCoverLogoMarkup();

  const QString title =
    escapeHtml(m_opts.documentTitle.isEmpty() ? tr("Session Report") : m_opts.documentTitle);

  const QString project =
    escapeHtml(m_data.projectTitle.isEmpty() ? tr("Untitled project") : m_data.projectTitle);

  const QString subtitleLeft = escapeHtml(formatDate(m_data.startedAt));

  QString authorLine;
  if (!m_opts.authorName.isEmpty())
    authorLine = QStringLiteral("<div>%1 <span class=\"author\">%2</span></div>")
                   .arg(escapeHtml(tr("Prepared by")), escapeHtml(m_opts.authorName));

  const QString generated =
    tr("Generated on %1")
      .arg(QDateTime::currentDateTime().toString(QStringLiteral("MMM d, yyyy h:mm AP")));

  const QString company =
    m_opts.companyName.isEmpty()
      ? QString()
      : QStringLiteral("<div class=\"company\">%1</div>").arg(escapeHtml(m_opts.companyName));

  const QString logoBlock = logoMarkup.isEmpty()
                            ? QString()
                            : QStringLiteral("<div class=\"logo\">%1</div>").arg(logoMarkup);

  const QString facts =
    QStringLiteral(
      "<div class=\"cover-facts\">"
      "<div><div class=\"fact-label\">%1</div><div class=\"fact-value\">#%2</div></div>"
      "<div><div class=\"fact-label\">%3</div><div class=\"fact-value\">%4</div></div>"
      "<div><div class=\"fact-label\">%5</div><div class=\"fact-value\">%6</div></div>"
      "<div><div class=\"fact-label\">%7</div><div class=\"fact-value\">%8</div></div>"
      "<div><div class=\"fact-label\">%9</div><div class=\"fact-value\">%10</div></div>"
      "<div><div class=\"fact-label\">%11</div><div class=\"fact-value\">%12</div></div>"
      "</div>")
      .arg(escapeHtml(tr("Test ID")),
           QString::number(m_data.sessionId),
           escapeHtml(tr("Duration")),
           escapeHtml(formatDuration(m_data.durationMs)),
           escapeHtml(tr("Samples")),
           QString::number(m_data.frameCount),
           escapeHtml(tr("Parameters")),
           QString::number(m_data.datasets.size()),
           escapeHtml(tr("Started")),
           escapeHtml(formatDate(m_data.startedAt)),
           escapeHtml(tr("Ended")),
           escapeHtml(formatDate(m_data.endedAt)));

  return QStringLiteral("<section class=\"cover\">"
                        "%1"
                        "<div class=\"cover-body\">"
                        "%2"
                        "<h1 class=\"title\">%3</h1>"
                        "<div class=\"subtitle\"><strong>%4</strong> &middot; %5</div>"
                        "%6"
                        "</div>"
                        "<div class=\"cover-footer\">"
                        "%7"
                        "<div>%8</div>"
                        "</div>"
                        "</section>")
    .arg(
      logoBlock, company, title, project, subtitleLeft, facts, authorLine, escapeHtml(generated));
}

//--------------------------------------------------------------------------------------------------
// Section: test information
//--------------------------------------------------------------------------------------------------

/**
 * @brief One loss total as a sentence fragment (spec 0144). A site this build does not know keeps
 *        its stored name and unit, so a newer archive still reports what it lost.
 */
static QString lossPhrase(const Sessions::LossSummary& loss)
{
  const QString amount = QString::number(loss.amount);
  if (loss.site == QLatin1String(Sessions::lossSiteName(Sessions::LossSite::LinkQueue)))
    return Sessions::HtmlReport::tr("%1 frames dropped by a full link queue").arg(amount);

  if (loss.site == QLatin1String(Sessions::lossSiteName(Sessions::LossSite::StreamBlock)))
    return Sessions::HtmlReport::tr("%1 stream blocks lost before publication").arg(amount);

  if (loss.site == QLatin1String(Sessions::lossSiteName(Sessions::LossSite::RecorderQueue)))
    return Sessions::HtmlReport::tr("%1 blocks discarded by a full recorder queue").arg(amount);

  if (loss.site == QLatin1String(Sessions::lossSiteName(Sessions::LossSite::RawQueue)))
    return Sessions::HtmlReport::tr("%1 raw byte chunks discarded").arg(amount);

  if (loss.site == QLatin1String(Sessions::lossSiteName(Sessions::LossSite::SnapshotQueue)))
    return Sessions::HtmlReport::tr("%1 variable snapshots discarded").arg(amount);

  return QStringLiteral("%1 %2 (%3)").arg(amount, loss.unit, loss.site);
}

/**
 * @brief The session's marks, one line each at its time from the session start (spec 0146). A
 *        report lists the first 200, since a session may hold thousands, and says how many follow.
 */
static QString marksBlock(const std::vector<Sessions::MarkSummary>& marks, const QString& title)
{
  constexpr size_t kListed = 200;
  if (marks.empty())
    return QString();

  QStringList lines;
  const size_t listed = std::min(marks.size(), kListed);
  for (size_t i = 0; i < listed; ++i) {
    const auto& mark     = marks[i];
    const qint64 tenths  = std::max<qint64>(0, mark.timestampNs / 100'000'000);
    auto line            = QString::asprintf("%lld:%02lld:%02lld.%lld  ",
                                             static_cast<long long>(tenths / 36000),
                                             static_cast<long long>((tenths / 600) % 60),
                                             static_cast<long long>((tenths / 10) % 60),
                                             static_cast<long long>(tenths % 10));
    line                += mark.label;
    if (!mark.note.trimmed().isEmpty())
      line += QStringLiteral(": ") + mark.note.simplified();

    lines.append(escapeHtml(line));
  }

  if (marks.size() > listed)
    lines.append(QStringLiteral("+ %1").arg(marks.size() - listed));

  return QStringLiteral("<div class=\"notes-label\">%1</div><div class=\"notes\">%2</div>")
    .arg(escapeHtml(title), lines.join(QLatin1Char('\n')));
}

/**
 * @brief Builds the definition-grid block plus tags, notes and marks.
 */
QString Sessions::HtmlReport::buildMetadataSection() const
{
  struct Row {
    QString label;
    QString value;
  };

  std::vector<Row> rows = {
    // code-verify off
    {          tr("Project"), m_data.projectTitle.isEmpty() ? QStringLiteral("—") : m_data.projectTitle},
    // code-verify on
    {  tr("Test identifier"),                               QStringLiteral("#%1").arg(m_data.sessionId)},
    {       tr("Start time"),                                              formatDate(m_data.startedAt)},
    {         tr("End time"),                                                formatDate(m_data.endedAt)},
    {   tr("Total duration"),                                         formatDuration(m_data.durationMs)},
    { tr("Samples acquired"),                                        QString::number(m_data.frameCount)},
    {tr("Parameters logged"),                                   QString::number(m_data.datasets.size())},
  };

  QStringList lost;
  for (const auto& loss : m_data.losses)
    lost.append(lossPhrase(loss));

  if (!lost.isEmpty())
    rows.push_back({tr("Data lost while recording"), lost.join(QStringLiteral(", "))});

  QString defs;
  for (const auto& row : rows) {
    defs +=
      QStringLiteral("<dt>%1</dt><dd>%2</dd>").arg(escapeHtml(row.label), escapeHtml(row.value));
  }

  QString tagsBlock;
  if (!m_data.tags.isEmpty()) {
    QString chips;
    for (const QString& t : m_data.tags)
      chips += QStringLiteral("<span class=\"tag\">%1</span>").arg(escapeHtml(t));

    tagsBlock = QStringLiteral("<dt>%1</dt><dd><div class=\"tags\">%2</div></dd>")
                  .arg(escapeHtml(tr("Classification")), chips);
  }

  QString notesBlock;
  if (!m_data.notes.trimmed().isEmpty()) {
    notesBlock = QStringLiteral("<div class=\"notes-label\">%1</div>"
                                "<div class=\"notes\">%2</div>")
                   .arg(escapeHtml(tr("Notes")), escapeHtml(m_data.notes));
  }

  return QStringLiteral("<section class=\"section\">"
                        "<h2>%1</h2>"
                        "<dl class=\"defs\">%2%3</dl>"
                        "%4%5"
                        "</section>")
    .arg(escapeHtml(tr("Test Information")),
         defs,
         tagsBlock,
         notesBlock,
         marksBlock(m_data.marks, tr("Marks")));
}

//--------------------------------------------------------------------------------------------------
// Section: measurement summary
//--------------------------------------------------------------------------------------------------

/**
 * @brief Builds the sortable stats table.
 */
QString Sessions::HtmlReport::buildSummarySection() const
{
  if (m_data.datasets.empty())
    return QString();

  const bool anyUnits = std::any_of(m_data.datasets.begin(),
                                    m_data.datasets.end(),
                                    [](const DatasetStats& d) { return !d.units.isEmpty(); });

  QString header = QStringLiteral("<thead><tr>")
                 + QStringLiteral("<th class=\"align-left\" data-sort-type=\"text\">%1</th>")
                     .arg(escapeHtml(tr("Parameter")));
  if (anyUnits) {
    header += QStringLiteral("<th class=\"align-left\" data-sort-type=\"text\">%1</th>")
                .arg(escapeHtml(tr("Units")));
  }
  header += QStringLiteral("<th data-sort-type=\"numeric\">%1</th>"
                           "<th data-sort-type=\"numeric\">%2</th>"
                           "<th data-sort-type=\"numeric\">%3</th>"
                           "<th data-sort-type=\"numeric\">%4</th>"
                           "<th data-sort-type=\"numeric\">%5</th>"
                           "</tr></thead>")
              .arg(escapeHtml(tr("Samples")),
                   escapeHtml(tr("Minimum")),
                   escapeHtml(tr("Maximum")),
                   escapeHtml(tr("Mean")),
                   escapeHtml(tr("Std. Deviation")));

  QString body;
  for (const auto& ds : m_data.datasets) {
    QString fullName =
      ds.group.isEmpty() ? ds.title : QStringLiteral("%1 / %2").arg(ds.group, ds.title);
    if (!ds.sourceTitle.isEmpty())
      fullName = QStringLiteral("%1 / %2").arg(ds.sourceTitle, fullName);

    const bool numeric = ds.numericSamples > 0;
    // code-verify off
    const QString dash = QStringLiteral("—");
    // code-verify on

    auto numCell = [&](double v) {
      if (!numeric)
        return QStringLiteral("<td class=\"numeric dim\">%1</td>").arg(dash);

      return QStringLiteral("<td class=\"numeric\" data-sort-value=\"%1\">%2</td>")
        .arg(QString::number(v, 'g', 17), escapeHtml(formatNumber(v)));
    };

    const qint64 totalSamples = ds.numericSamples + ds.stringSamples;

    QString row = QStringLiteral("<tr>")
                + QStringLiteral("<td class=\"align-left\">%1</td>").arg(escapeHtml(fullName));
    if (anyUnits) {
      row += QStringLiteral("<td class=\"align-left %1\">%2</td>")
               .arg(ds.units.isEmpty() ? QStringLiteral("dim") : QString(),
                    escapeHtml(ds.units.isEmpty() ? dash : ds.units));
    }
    row  += QStringLiteral("<td class=\"numeric\" data-sort-value=\"%1\">%2</td>")
              .arg(QString::number(totalSamples), QString::number(totalSamples));
    row  += numCell(ds.minValue);
    row  += numCell(ds.maxValue);
    row  += numCell(ds.mean);
    row  += numCell(ds.stddev);
    row  += QStringLiteral("</tr>");
    body += row;
  }

  return QStringLiteral("<section class=\"section\">"
                        "<h2>%1 <span class=\"muted screen-only\">%2</span></h2>"
                        "<table class=\"summary-table\">%3<tbody>%4</tbody></table>"
                        "</section>")
    .arg(escapeHtml(tr("Measurement Summary")),
         escapeHtml(tr("click a column to sort")),
         header,
         body);
}

//--------------------------------------------------------------------------------------------------
// Section: parameter trends (charts grid)
//--------------------------------------------------------------------------------------------------

/**
 * @brief Builds one Chart.js canvas per numeric series, wrapped in cards.
 */
QString Sessions::HtmlReport::buildChartsSection() const
{
  QString cards;
  for (const auto& s : m_series) {
    QString fullName =
      s.group.isEmpty() ? s.title : QStringLiteral("%1 / %2").arg(s.group, s.title);
    if (!s.sourceTitle.isEmpty())
      fullName = QStringLiteral("%1 / %2").arg(s.sourceTitle, fullName);

    const QString units =
      s.units.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(escapeHtml(s.units));

    const double duration = s.timesSec.empty() ? 0.0 : s.timesSec.back();
    const QString sub     = tr("%1 samples over %2 seconds")
                              .arg(QString::number(static_cast<qulonglong>(s.totalSamples)),
                                   QString::number(duration, 'f', 2));

    cards += QStringLiteral("<div class=\"chart-card\">"
                            "<h3>%1%2</h3>"
                            "<div class=\"chart-sub\">%3</div>"
                            "<div class=\"chart-box\"><canvas id=\"chart-%4\"></canvas></div>"
                            "</div>")
               .arg(escapeHtml(fullName), units, escapeHtml(sub), QString::number(s.uniqueId));
  }

  const QString overlay =
    m_series.size() >= 2
      ? QStringLiteral("<section class=\"section screen-only overlay-section\">"
                       "<h2>%1 <span class=\"muted\">%2</span></h2>"
                       "<div class=\"overlay-box\"><canvas id=\"chart-overlay\"></canvas></div>"
                       "</section>")
          .arg(escapeHtml(tr("Combined Parameter View")),
               escapeHtml(tr("click legend items to toggle signals")))
      : QString();

  return QStringLiteral("%1"
                        "<section class=\"section new-page\">"
                        "<h2 id=\"parameter-trends-heading\">%2</h2>"
                        "<div class=\"charts-grid\">%3</div>"
                        "</section>")
    .arg(overlay, escapeHtml(tr("Parameter Trends")), cards);
}

//--------------------------------------------------------------------------------------------------
// JSON payload (consumed by session-report.js)
//--------------------------------------------------------------------------------------------------

/**
 * @brief Serialises all chart series into a compact JSON blob with every '<' written as its JSON
 * unicode escape: the blob lands inside a script element, which an HTML parser closes at the first
 * closing script tag whatever the element's type, and the titles in it come from the device.
 */
QString Sessions::HtmlReport::buildReportDataJson() const
{
  std::map<int, const DatasetStats*> statsByUid;
  for (const auto& d : m_data.datasets)
    statsByUid.emplace(d.uniqueId, &d);

  QJsonArray seriesArr;
  for (const auto& s : m_series) {
    QJsonArray times;
    QJsonArray values;
    for (double t : s.timesSec)
      times.append(t);

    for (double v : s.values)
      values.append(std::isfinite(v) ? v : 0.0);

    QJsonObject entry;
    entry[Keys::UniqueId] = s.uniqueId;
    QString seriesTitle =
      s.group.isEmpty() ? s.title : QStringLiteral("%1 / %2").arg(s.group, s.title);
    if (!s.sourceTitle.isEmpty())
      seriesTitle = QStringLiteral("%1 / %2").arg(s.sourceTitle, seriesTitle);

    entry["title"]  = seriesTitle;
    entry["units"]  = s.units;
    entry["times"]  = times;
    entry["values"] = values;

    const auto it = statsByUid.find(s.uniqueId);
    if (it != statsByUid.end() && it->second->numericSamples > 0) {
      QJsonObject stats;
      stats["min"]   = std::isfinite(it->second->minValue) ? it->second->minValue : 0.0;
      stats["max"]   = std::isfinite(it->second->maxValue) ? it->second->maxValue : 0.0;
      stats["mean"]  = std::isfinite(it->second->mean) ? it->second->mean : 0.0;
      entry["stats"] = stats;
    }

    seriesArr.append(entry);
  }

  QJsonObject style;
  style["lineWidth"] = m_opts.lineWidth > 0 ? m_opts.lineWidth : 1.4;
  style["lineStyle"] = m_opts.lineStyle.isEmpty() ? QStringLiteral("solid") : m_opts.lineStyle;

  QJsonObject statsLabels;
  statsLabels["min"]  = tr("Min");
  statsLabels["max"]  = tr("Max");
  statsLabels["mean"] = tr("Mean");

  QJsonObject options;
  options["showStatsOverlay"] = m_opts.includeStatsOverlay;
  options["statsLabels"]      = statsLabels;

  QJsonObject root;
  root["series"]  = seriesArr;
  root["style"]   = style;
  root["options"] = options;

  QString json = QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Compact));
  json.replace(QLatin1Char('<'), QStringLiteral("\\u003c"));
  return json;
}

//--------------------------------------------------------------------------------------------------
// Small helpers
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns the landscape CSS @page size token for the selected paper.
 */
QString Sessions::HtmlReport::pageSizeCssValue() const
{
  const QString key  = QPageSize(m_opts.pageSize).key();
  const QString name = key.isEmpty() ? QStringLiteral("A4") : key;
  return name + QStringLiteral(" landscape");
}

/**
 * @brief Printable area of the chart page in millimetres.
 */
QSizeF Sessions::HtmlReport::chartPagePrintableSize() const
{
  QSizeF paper = QPageSize(m_opts.pageSize).size(QPageSize::Millimeter);
  if (paper.width() < paper.height())
    paper = QSizeF(paper.height(), paper.width());

  const double printableW = std::max(50.0, paper.width() - 32.0);
  const double printableH = std::max(50.0, paper.height() - 32.0);
  return QSizeF(printableW, printableH);
}

/**
 * @brief Short text used in the print-only @bottom-left page box.
 */
QString Sessions::HtmlReport::buildPrintFooterLeft() const
{
  const QString docPart =
    m_opts.documentTitle.isEmpty() ? tr("Session Report") : m_opts.documentTitle;

  // code-verify off
  const QString s = QStringLiteral("Serial Studio · %1").arg(docPart);
  // code-verify on
  return escapeCssString(s);
}

/**
 * @brief Builds the translated CSS @c content expression for the right-side page footer ("Page X of
 * Y").
 */
QString Sessions::HtmlReport::buildPrintFooterRight() const
{
  QString fallback = QStringLiteral("\"Page \" counter(page) \" of \" counter(pages)");

  const QString tmpl = tr("Page %1 of %2");
  const int p1       = tmpl.indexOf(QLatin1String("%1"));
  const int p2       = tmpl.indexOf(QLatin1String("%2"));
  if (p1 < 0 || p2 < 0 || p2 <= p1)
    return fallback;

  const QString before  = escapeCssString(tmpl.left(p1));
  const QString between = escapeCssString(tmpl.mid(p1 + 2, p2 - p1 - 2));
  const QString after   = escapeCssString(tmpl.mid(p2 + 2));

  return QStringLiteral("\"%1\" counter(page) \"%2\" counter(pages) \"%3\"")
    .arg(before, between, after);
}

/**
 * @brief Encodes a raster or SVG image as a ``data:`` URI for inlining into the HTML.
 */
QString Sessions::HtmlReport::encodeLogoAsDataUri(const QString& path) const
{
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly))
    return QString();

  const QByteArray bytes = f.readAll();
  if (bytes.isEmpty())
    return QString();

  const QString mime = QMimeDatabase().mimeTypeForFileNameAndData(path, bytes).name();

  return QStringLiteral("data:%1;base64,%2").arg(mime, QString::fromLatin1(bytes.toBase64()));
}

//--------------------------------------------------------------------------------------------------
// HTML artifact write
//--------------------------------------------------------------------------------------------------

/**
 * @brief Writes the self-contained HTML to disk.
 */
void Sessions::HtmlReport::writeHtmlArtifact(const QString& htmlPath,
                                             const QString& html,
                                             bool& success)
{
  QFile out(htmlPath);
  if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
    success = false;
    return;
  }

  QTextStream ts(&out);
  ts.setEncoding(QStringConverter::Utf8);
  ts << html;
  out.close();

  success = (out.error() == QFileDevice::NoError);
}

#  ifdef SERIAL_STUDIO_WITH_WEBENGINE

//--------------------------------------------------------------------------------------------------
// PDF render pipeline
//--------------------------------------------------------------------------------------------------

/**
 * @brief Writes the report document to a unique temporary file and returns its path, or an empty
 * string on I/O failure.
 */
QString Sessions::HtmlReport::writeTempHtml(const QString& html)
{
  QTemporaryFile file(QDir::tempPath() + QStringLiteral("/serial-studio-report-XXXXXX.html"));
  file.setAutoRemove(false);
  if (!file.open())
    return QString();

  QTextStream ts(&file);
  ts.setEncoding(QStringConverter::Utf8);
  ts << html;
  ts.flush();

  const QString path = file.fileName();
  const bool ok      = (file.error() == QFileDevice::NoError);
  file.close();

  if (!ok) {
    QFile::remove(path);
    return QString();
  }

  return path;
}

/**
 * @brief Deletes the staged temporary HTML document, if one exists.
 */
void Sessions::HtmlReport::cleanupTempHtml()
{
  if (m_tempHtmlPath.isEmpty())
    return;

  QFile::remove(m_tempHtmlPath);
  m_tempHtmlPath.clear();
}

/**
 * @brief Loads the HTML into an off-screen QWebEnginePage and polls __reportReady. The document is
 * staged as a temporary file and loaded via file:// because setHtml() rejects content above
 * Chromium's 2 MB data-URL cap, which multi-dataset reports routinely exceed.
 */
void Sessions::HtmlReport::startPdfRender(const QString& html, const QString& pdfPath)
{
  Q_UNUSED(pdfPath);

  Q_EMIT progress(tr("Loading rendering engine…"), 0.45);

  cleanupTempHtml();
  m_tempHtmlPath = writeTempHtml(html);
  if (m_tempHtmlPath.isEmpty()) {
    Q_EMIT finished(m_pdfPath,
                    false,
                    tr("Could not write a temporary file for the rendering "
                       "engine."));
    return;
  }

  m_page = new QWebEnginePage(QWebEngineProfile::defaultProfile(), this);

  connect(m_page, &QWebEnginePage::loadFinished, this, &HtmlReport::onLoadFinished);
  connect(m_page, &QWebEnginePage::pdfPrintingFinished, this, &HtmlReport::onPdfPrintingFinished);

  m_page->load(QUrl::fromLocalFile(m_tempHtmlPath));
}

/**
 * @brief Page parse done -- drop the staged file and probe the readiness flag.
 */
void Sessions::HtmlReport::onLoadFinished(bool ok)
{
  cleanupTempHtml();

  if (!ok) {
    Q_EMIT finished(m_pdfPath, false, tr("The rendering engine could not load the report page."));
    return;
  }

  Q_EMIT progress(tr("Rendering charts…"), 0.65);
  m_readinessAttempts = 0;
  probeReadiness();
}

/**
 * @brief Reads @c window.__reportReady every 100 ms and prints when set; the attempt ceiling
 * scales with the chart count (capped at 60 s) so many-chart reports get time to render.
 */
void Sessions::HtmlReport::probeReadiness()
{
  if (m_printStarted || !m_page)
    return;

  constexpr int kBaseAttempts   = 30;
  constexpr int kAttemptCeiling = 600;
  const int chartAttempts       = 2 * static_cast<int>(m_series.size());
  const int maxAttempts         = std::min(kBaseAttempts + chartAttempts, kAttemptCeiling);
  if (++m_readinessAttempts > maxAttempts) {
    qWarning() << "[HtmlReport] Ready flag never set -- printing anyway";
    startPrinting();
    return;
  }

  m_page->runJavaScript(QStringLiteral("window.__reportReady === true"),
                        [this](const QVariant& result) {
                          if (m_printStarted || !m_page)
                            return;

                          if (result.toBool()) {
                            startPrinting();
                            return;
                          }

                          QTimer::singleShot(100, this, &HtmlReport::probeReadiness);
                        });
}

/**
 * @brief Hands off the loaded page to Chromium's PDF printer (landscape).
 */
void Sessions::HtmlReport::startPrinting()
{
  if (m_printStarted || !m_page)
    return;

  m_printStarted = true;

  Q_EMIT progress(tr("Generating PDF…"), 0.85);

  const QPageLayout layout(QPageSize(m_opts.pageSize),
                           QPageLayout::Landscape,
                           QMarginsF(16, 16, 16, 16),
                           QPageLayout::Millimeter);
  m_page->printToPdf(m_pdfPath, layout);
}

/**
 * @brief WebEngine signal -> final @c finished() emission.
 */
void Sessions::HtmlReport::onPdfPrintingFinished(const QString& filePath, bool success)
{
  Q_UNUSED(filePath);
  Q_EMIT finished(m_pdfPath,
                  success,
                  success ? QString()
                          : tr("Could not write the PDF file. Close it in any other application "
                               "and verify that the destination folder is writable."));
}

#  endif  // SERIAL_STUDIO_WITH_WEBENGINE

#endif  // BUILD_COMMERCIAL
