/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru
 *
 * This file is licensed under the Serial Studio Commercial License.
 *
 * For commercial terms, see LICENSES/LicenseRef-SerialStudio-Commercial.txt.
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

#ifdef BUILD_COMMERCIAL

#  include "UI/Widgets/SessionExplorer.h"

#  include <algorithm>
#  include <cmath>
#  include <QCryptographicHash>
#  include <QQmlEngine>

#  include "Core/SSAssert.h"
#  include "UI/SerialStudioHelpers.h"

//--------------------------------------------------------------------------------------------------
// Constants
//--------------------------------------------------------------------------------------------------

static constexpr int kDefaultShown            = 4;
static constexpr int kCursorSettleMs          = 60;
static constexpr double kRangePadding         = 0.05;
static constexpr double kComparisonAlpha      = 0.55;
static constexpr qint64 kLineSamplesPerColumn = 4;
static constexpr double kExplorerNsPerSecond  = 1e9;
static constexpr auto kNotANumber             = std::numeric_limits<double>::quiet_NaN();
static constexpr Sessions::RangeStatistics kNoStatistics{-1, 0.0, 0.0, 0.0};

//--------------------------------------------------------------------------------------------------
// Helpers
//--------------------------------------------------------------------------------------------------

/**
 * @brief What the view says when a session cannot be explored; empty when it can.
 */
[[nodiscard]] static QString outlineMessage(Sessions::OverviewStatus status)
{
  switch (status) {
    case Sessions::OverviewStatus::LegacyFormat:
      return Widgets::SessionExplorer::tr(
        "This session was recorded in an older format. Open it with Replay instead.");
    case Sessions::OverviewStatus::NoData:
      return Widgets::SessionExplorer::tr("This session holds no numeric data.");
    case Sessions::OverviewStatus::Damaged:
      return Widgets::SessionExplorer::tr("The data of this session could not be read.");
    case Sessions::OverviewStatus::NotOpen:
    case Sessions::OverviewStatus::BadRequest:
      return Widgets::SessionExplorer::tr("The session file could not be opened.");
    case Sessions::OverviewStatus::Ok:
      break;
  }

  return QString();
}

/**
 * @brief A value range with a margin, so a trace never runs along the edge of the plot. A flat
 *        trace gets a margin from its own magnitude.
 */
[[nodiscard]] static QPointF paddedRange(double lo, double hi)
{
  const double flat = std::max(std::fabs(lo) * kRangePadding, 0.5);
  const double pad  = hi > lo ? (hi - lo) * kRangePadding : flat;
  return QPointF(lo - pad, hi + pad);
}

/**
 * @brief The value axis a trace belongs to: datasets with one unit share an axis unless the
 *        operator gave the dataset its own, and a dataset with no unit never shares.
 */
[[nodiscard]] static QString axisGroup(const QString& units, int primaryId, bool own)
{
  return (own || units.isEmpty()) ? QStringLiteral("#%1").arg(primaryId) : units;
}

/**
 * @brief The smallest and largest finite point of a trace as a padded range.
 */
[[nodiscard]] static QPointF pointsRange(const QList<QPointF>& points)
{
  double lo = std::numeric_limits<double>::infinity();
  double hi = -lo;
  for (const auto& point : points) {
    if (!std::isfinite(point.y()))
      continue;

    lo = std::min(lo, point.y());
    hi = std::max(hi, point.y());
  }

  return hi >= lo ? paddedRange(lo, hi) : QPointF(-1.0, 1.0);
}

/**
 * @brief Removes the entries a cache holds for the second session; the slot is the key's upper
 *        half.
 */
template<typename Hash>
static void dropSecondSlot(Hash& hash)
{
  for (auto it = hash.begin(); it != hash.end();)
    it = (it.key() >> 32) == 1 ? hash.erase(it) : std::next(it);
}

/**
 * @brief The marks of a session as rows for the view, timed from its first sample.
 */
[[nodiscard]] static QVariantList markRows(const Sessions::SessionOutline* outline)
{
  QVariantList rows;
  if (!outline || outline->status != Sessions::OverviewStatus::Ok)
    return rows;

  for (const auto& mark : outline->marks) {
    QVariantMap row;
    row[QStringLiteral("markId")]  = mark.markId;
    row[QStringLiteral("label")]   = mark.label;
    row[QStringLiteral("seconds")] = Sessions::overviewSeconds(mark.timestampNs, outline->firstNs);
    rows.append(row);
  }

  return rows;
}

//--------------------------------------------------------------------------------------------------
// Constructor & destructor
//--------------------------------------------------------------------------------------------------

/**
 * @brief Starts the reader thread. The worker is deleted on that thread when it finishes, which
 *        is where its connection to the file must be closed; the destructor is waiting on the
 *        thread at that moment, so the pointer read there is stable.
 */
Widgets::SessionExplorer::SessionExplorer(QObject* parent)
  : QObject(parent)
  , m_columns(0)
  , m_pending(0)
  , m_revision(0)
  , m_cursorA(false)
  , m_cursorB(false)
  , m_difference(false)
  , m_comparisonRequest(-1)
  , m_generation(1)
  , m_cursorSerial(0)
  , m_offset(0.0)
  , m_viewFrom(0.0)
  , m_viewTo(0.0)
  , m_cursorASeconds(0.0)
  , m_cursorBSeconds(0.0)
  , m_worker(new Sessions::OverviewWorker)
{
  m_worker->moveToThread(&m_thread);
  connect(&m_thread, &QThread::finished, m_worker, [this]() { m_worker->deleteLater(); });
  m_thread.start();

  m_cursorTimer.setSingleShot(true);
  m_cursorTimer.setInterval(kCursorSettleMs);
  connect(&m_cursorTimer, &QTimer::timeout, this, &SessionExplorer::requestReadouts);
  connect(this, &SessionExplorer::outlineChanged, this, &SessionExplorer::durationChanged);
}

/**
 * @brief Stops the reader thread and waits for the read in progress, so no reply can be posted
 *        to a destroyed object.
 */
Widgets::SessionExplorer::~SessionExplorer()
{
  m_thread.quit();
  m_thread.wait();
}

/**
 * @brief Registers the model with QML as `SessionExplorerModel`.
 */
void Widgets::SessionExplorer::registerQmlType()
{
  qmlRegisterType<SessionExplorer>("SerialStudio", 1, 0, "SessionExplorerModel");
}

//--------------------------------------------------------------------------------------------------
// Worker round trip
//--------------------------------------------------------------------------------------------------

/**
 * @brief Runs @p work on the reader thread and hands its result to @p done on this thread. A
 *        result that belongs to a session closed in the meantime is dropped. Capturing `this`
 *        in the worker-side functor is safe because the destructor joins the thread.
 */
template<typename Work, typename Done>
void Widgets::SessionExplorer::post(Work work, Done done)
{
  SS_ASSERT_LOG(m_worker != nullptr);

  auto* worker             = m_worker;
  const quint64 generation = m_generation;
  if (++m_pending == 1)
    Q_EMIT busyChanged();

  const auto reply = [this, generation, done](const auto& result) {
    --m_pending;
    if (generation == m_generation)
      done(result);

    if (m_pending == 0)
      Q_EMIT busyChanged();
  };

  const auto request = [this, worker, work, reply]() {
    auto result = work(*worker);
    QMetaObject::invokeMethod(this, [reply, result]() { reply(result); }, Qt::QueuedConnection);
  };

  QMetaObject::invokeMethod(worker, request, Qt::QueuedConnection);
}

//--------------------------------------------------------------------------------------------------
// Property getters
//--------------------------------------------------------------------------------------------------

/**
 * @brief True while a read is in progress.
 */
bool Widgets::SessionExplorer::busy() const noexcept
{
  return m_pending > 0;
}

/**
 * @brief True once a session is open and can be drawn.
 */
bool Widgets::SessionExplorer::ready() const noexcept
{
  return m_outline[0] && m_outline[0]->status == Sessions::OverviewStatus::Ok;
}

/**
 * @brief True while a second session is laid over the first.
 */
bool Widgets::SessionExplorer::comparing() const noexcept
{
  return ready() && m_outline[1] && m_outline[1]->status == Sessions::OverviewStatus::Ok;
}

/**
 * @brief True when each pair is drawn as the first minus the second.
 */
bool Widgets::SessionExplorer::differenceMode() const noexcept
{
  return m_difference;
}

/**
 * @brief Counts redraws; the view redraws its curves when it changes.
 */
int Widgets::SessionExplorer::revision() const noexcept
{
  return m_revision;
}

/**
 * @brief Number of curves on screen.
 */
int Widgets::SessionExplorer::traceCount() const noexcept
{
  return static_cast<int>(m_traces.size());
}

/**
 * @brief The session being explored, or -1.
 */
int Widgets::SessionExplorer::sessionId() const noexcept
{
  return m_outline[0] ? m_outline[0]->sessionId : -1;
}

/**
 * @brief The session laid over the first, or -1.
 */
int Widgets::SessionExplorer::comparisonSessionId() const noexcept
{
  return comparing() ? m_outline[1]->sessionId : -1;
}

/**
 * @brief Seconds from the first sample to the end of the later of the two sessions.
 */
double Widgets::SessionExplorer::duration() const noexcept
{
  if (!ready())
    return 0.0;

  const double first = Sessions::overviewSeconds(m_outline[0]->lastNs, m_outline[0]->firstNs);
  if (!comparing())
    return first;

  return std::max(first, Sessions::overviewSeconds(m_outline[1]->lastNs, originNs(1)));
}

/**
 * @brief Seconds the second session is shifted to the right.
 */
double Widgets::SessionExplorer::offset() const noexcept
{
  return m_offset;
}

/**
 * @brief Why nothing is drawn, or why the second session was refused; empty otherwise.
 */
QString Widgets::SessionExplorer::message() const
{
  if (!m_outline[0])
    return QString();

  if (!ready())
    return outlineMessage(m_outline[0]->status);

  if (m_outline[1] && !comparing())
    return tr("The other session cannot be compared. %1").arg(outlineMessage(m_outline[1]->status));

  return QString();
}

/**
 * @brief Wall-clock start of the session, as the file stores it.
 */
QString Widgets::SessionExplorer::startedAt() const
{
  return m_outline[0] ? m_outline[0]->startedAt : QString();
}

/**
 * @brief Marks of the session, timed from its first sample.
 */
QVariantList Widgets::SessionExplorer::marks() const
{
  return markRows(m_outline[0].get());
}

/**
 * @brief Marks of the second session, timed from its own first sample.
 */
QVariantList Widgets::SessionExplorer::comparisonMarks() const
{
  return comparing() ? markRows(m_outline[1].get()) : QVariantList();
}

/**
 * @brief Loss records of the session, timed from its first sample.
 */
QVariantList Widgets::SessionExplorer::losses() const
{
  QVariantList rows;
  if (!ready())
    return rows;

  for (const auto& loss : m_outline[0]->losses) {
    QVariantMap row;
    row[QStringLiteral("seconds")] =
      Sessions::overviewSeconds(loss.noticedNs, m_outline[0]->firstNs);
    row[QStringLiteral("text")] =
      QStringLiteral("%1: %2 %3").arg(loss.site, QString::number(loss.amount), loss.unit);
    rows.append(row);
  }

  return rows;
}

/**
 * @brief The curves on screen, in drawing order, each with the value range it is drawn against.
 */
QVariantList Widgets::SessionExplorer::traces() const
{
  QVariantList rows;
  for (const auto& trace : m_traces) {
    const int primary = trace.slot == 0 ? trace.uniqueId : trace.partnerId;
    QVariantMap row;
    row[QStringLiteral("slot")]       = trace.slot;
    row[QStringLiteral("uniqueId")]   = primary;
    row[QStringLiteral("title")]      = trace.title;
    row[QStringLiteral("units")]      = trace.units;
    row[QStringLiteral("color")]      = trace.color;
    row[QStringLiteral("yMin")]       = trace.yMin;
    row[QStringLiteral("yMax")]       = trace.yMax;
    row[QStringLiteral("ownAxis")]    = m_ownAxis.contains(primary);
    row[QStringLiteral("difference")] = trace.difference;
    rows.append(row);
  }

  return rows;
}

/**
 * @brief Every numeric dataset of the session, for the list the operator chooses from.
 */
QVariantList Widgets::SessionExplorer::datasets() const
{
  QVariantList rows;
  if (!ready())
    return rows;

  int position = 0;
  for (const auto& info : m_outline[0]->datasets) {
    QVariantMap row;
    row[QStringLiteral("uniqueId")] = info.uniqueId;
    row[QStringLiteral("title")]    = info.title;
    row[QStringLiteral("group")]    = info.group;
    row[QStringLiteral("units")]    = info.units;
    row[QStringLiteral("shown")]    = m_shown.contains(info.uniqueId);
    row[QStringLiteral("color")]    = UI::SerialStudioHelpers::getDatasetColor(++position);
    rows.append(row);
  }

  return rows;
}

/**
 * @brief What the cursors read from each curve.
 */
const QVariantList& Widgets::SessionExplorer::readouts() const noexcept
{
  return m_readouts;
}

/**
 * @brief The time of the mark nearest @p seconds when one lies within @p tolerance, else
 *        @p seconds unchanged.
 */
double Widgets::SessionExplorer::snapToMark(double seconds, double tolerance) const
{
  if (!ready())
    return seconds;

  double best     = seconds;
  double distance = tolerance;
  for (const auto& mark : m_outline[0]->marks) {
    const double at = Sessions::overviewSeconds(mark.timestampNs, m_outline[0]->firstNs);
    if (std::fabs(at - seconds) > distance)
      continue;

    best     = at;
    distance = std::fabs(at - seconds);
  }

  return best;
}

//--------------------------------------------------------------------------------------------------
// Sessions
//--------------------------------------------------------------------------------------------------

/**
 * @brief Opens @p sessionId of the session file at @p filePath, replacing what was open.
 */
void Widgets::SessionExplorer::openSession(const QString& filePath, int sessionId)
{
  resetSession();
  m_filePath = filePath;
  if (filePath.isEmpty() || sessionId < 0)
    return;

  post(
    [filePath, sessionId](Sessions::OverviewWorker& worker) -> OutlinePtr {
      if (worker.open(filePath))
        return worker.outline(sessionId);

      auto failed       = std::make_shared<Sessions::SessionOutline>();
      failed->sessionId = sessionId;
      return failed;
    },
    [this](const OutlinePtr& outline) { onOutline(0, outline); });
}

/**
 * @brief Forgets the session and releases the file, which the Historian may then replace.
 */
void Widgets::SessionExplorer::closeSession()
{
  resetSession();
  m_filePath.clear();
  QMetaObject::invokeMethod(m_worker, &Sessions::OverviewWorker::close, Qt::QueuedConnection);
}

/**
 * @brief Lays @p sessionId of the same file over the open session. A comparison already shown
 *        is taken down first, with its offset, so the view never keeps the old shift.
 */
void Widgets::SessionExplorer::compareWith(int sessionId)
{
  if (!ready() || sessionId < 0 || sessionId == m_outline[0]->sessionId)
    return;

  stopComparing();
  m_comparisonRequest = sessionId;
  post([sessionId](Sessions::OverviewWorker& worker) { return worker.outline(sessionId); },
       [this](const OutlinePtr& outline) { onOutline(1, outline); });
}

/**
 * @brief Removes the second session.
 */
void Widgets::SessionExplorer::stopComparing()
{
  dropComparison();
  rebuildTraces();
  Q_EMIT offsetChanged();
  Q_EMIT outlineChanged();
}

/**
 * @brief Clears everything held for the second session. A reply still in flight for it is
 *        recognised by its session id and dropped.
 */
void Widgets::SessionExplorer::dropComparison()
{
  m_outline[1].reset();
  m_comparisonRequest = -1;
  m_difference        = false;
  m_offset            = 0.0;

  dropSecondSlot(m_summaries);
  dropSecondSlot(m_windows);
  dropSecondSlot(m_extents);
}

/**
 * @brief Forgets every session and invalidates the replies still in flight.
 */
void Widgets::SessionExplorer::resetSession()
{
  ++m_generation;
  ++m_cursorSerial;
  m_outline[0].reset();
  dropComparison();
  m_shown.clear();
  m_traces.clear();
  m_ownAxis.clear();
  m_windows.clear();
  m_extents.clear();
  m_summaries.clear();
  m_readouts.clear();
  m_readoutData.clear();

  Q_EMIT outlineChanged();
  Q_EMIT datasetsChanged();
  Q_EMIT tracesChanged();
  Q_EMIT readoutsChanged();
  Q_EMIT offsetChanged();
}

/**
 * @brief Takes the outline of the first (@p slot 0) or second session.
 */
void Widgets::SessionExplorer::onOutline(int slot, const OutlinePtr& outline)
{
  SS_ASSERT(slot == 0 || slot == 1, return);
  SS_ASSERT(outline != nullptr, return);

  if (slot == 1 && (!ready() || outline->sessionId != m_comparisonRequest))
    return;

  m_outline[slot] = outline;
  if (slot == 0)
    restoreShown();

  rebuildTraces();
  Q_EMIT outlineChanged();
  Q_EMIT datasetsChanged();
}

//--------------------------------------------------------------------------------------------------
// Dataset choice
//--------------------------------------------------------------------------------------------------

/**
 * @brief Where the shown datasets of the open file are remembered.
 */
QString Widgets::SessionExplorer::settingsKey() const
{
  const auto digest = QCryptographicHash::hash(m_filePath.toUtf8(), QCryptographicHash::Sha1);
  return QStringLiteral("SessionExplorer/shown_%1")
    .arg(QString::fromLatin1(digest.toHex().left(16)));
}

/**
 * @brief Restores the datasets last shown for this file, or shows the first few.
 */
void Widgets::SessionExplorer::restoreShown()
{
  m_shown.clear();
  if (!ready())
    return;

  const auto stored = m_settings.value(settingsKey()).toStringList();
  for (const auto& text : stored) {
    const int id = text.toInt();
    if (dataset(0, id) && !m_shown.contains(id) && m_shown.size() < kMaxShownDatasets)
      m_shown.append(id);
  }

  const auto& all  = m_outline[0]->datasets;
  const auto count = m_shown.isEmpty() ? std::min<std::size_t>(all.size(), kDefaultShown) : 0;
  for (std::size_t i = 0; i < count; ++i)
    m_shown.append(all[i].uniqueId);
}

/**
 * @brief Remembers the shown datasets for this file.
 */
void Widgets::SessionExplorer::storeShown()
{
  QStringList ids;
  for (const int id : std::as_const(m_shown))
    ids.append(QString::number(id));

  m_settings.setValue(settingsKey(), ids);
}

/**
 * @brief Shows or hides a dataset. At most sixteen are shown at once.
 */
void Widgets::SessionExplorer::setShown(int uniqueId, bool shown)
{
  if (!ready() || shown == m_shown.contains(uniqueId))
    return;

  if (shown && (m_shown.size() >= kMaxShownDatasets || !dataset(0, uniqueId)))
    return;

  if (shown)
    m_shown.append(uniqueId);
  else
    m_shown.removeAll(uniqueId);

  storeShown();
  rebuildTraces();
  Q_EMIT datasetsChanged();
}

/**
 * @brief Gives a dataset its own value axis, or returns it to the axis of its unit.
 */
void Widgets::SessionExplorer::setOwnAxis(int uniqueId, bool own)
{
  if (own == m_ownAxis.contains(uniqueId))
    return;

  if (own)
    m_ownAxis.insert(uniqueId);
  else
    m_ownAxis.remove(uniqueId);

  assignRanges();
  Q_EMIT tracesChanged();
}

/**
 * @brief Draws each pair as the first minus the second, or as two curves.
 */
void Widgets::SessionExplorer::setDifferenceMode(bool enabled)
{
  if (enabled == m_difference || (enabled && !comparing()))
    return;

  m_difference = enabled;
  rebuildTraces();
}

//--------------------------------------------------------------------------------------------------
// Alignment
//--------------------------------------------------------------------------------------------------

/**
 * @brief Shifts the second session by @p seconds against the first.
 */
void Widgets::SessionExplorer::setOffset(double seconds)
{
  if (!comparing() || !std::isfinite(seconds) || seconds == m_offset)
    return;

  m_offset = seconds;
  Q_EMIT offsetChanged();
  Q_EMIT durationChanged();
  reduceAll();
  m_cursorTimer.start();
}

/**
 * @brief Aligns both sessions on their first sample.
 */
void Widgets::SessionExplorer::alignByStart()
{
  setOffset(0.0);
}

/**
 * @brief Aligns the sessions so a mark of the second falls on a mark of the first.
 */
void Widgets::SessionExplorer::alignByMarks(int markId, int comparisonMarkId)
{
  if (!comparing())
    return;

  const auto find = [](const Sessions::SessionOutline& outline, int id) {
    const auto& marks = outline.marks;
    return std::find_if(
      marks.begin(), marks.end(), [id](const auto& mark) { return mark.markId == id; });
  };

  const auto first  = find(*m_outline[0], markId);
  const auto second = find(*m_outline[1], comparisonMarkId);
  if (first == m_outline[0]->marks.end() || second == m_outline[1]->marks.end())
    return;

  const qint64 offsetNs = Sessions::markAlignmentOffsetNs(
    first->timestampNs, m_outline[0]->firstNs, second->timestampNs, m_outline[1]->firstNs);
  setOffset(static_cast<double>(offsetNs) / kExplorerNsPerSecond);
}

//--------------------------------------------------------------------------------------------------
// Traces
//--------------------------------------------------------------------------------------------------

/**
 * @brief Packs a session slot and a dataset id into one cache key.
 */
quint64 Widgets::SessionExplorer::keyOf(int slot, int uniqueId) noexcept
{
  return (static_cast<quint64>(slot) << 32) | static_cast<quint32>(uniqueId);
}

/**
 * @brief True when @p slot still holds @p session, which a late reply must check.
 */
bool Widgets::SessionExplorer::slotHolds(int slot, int session) const noexcept
{
  return slot >= 0 && slot < 2 && m_outline[slot] && m_outline[slot]->sessionId == session;
}

/**
 * @brief The time, on a session's own time base, that the view draws at zero seconds.
 */
qint64 Widgets::SessionExplorer::originNs(int slot) const noexcept
{
  if (slot < 0 || slot > 1 || !m_outline[slot])
    return 0;

  const qint64 shift = slot == 1 ? std::llround(m_offset * kExplorerNsPerSecond) : 0;
  return m_outline[slot]->firstNs - shift;
}

/**
 * @brief A view time in seconds on a session's own time base.
 */
qint64 Widgets::SessionExplorer::viewNs(int slot, double seconds) const noexcept
{
  return originNs(slot) + std::llround(seconds * kExplorerNsPerSecond);
}

/**
 * @brief The outline entry of a dataset, or null.
 */
const Sessions::OutlineDataset* Widgets::SessionExplorer::dataset(int slot,
                                                                  int uniqueId) const noexcept
{
  if (slot < 0 || slot > 1 || !m_outline[slot])
    return nullptr;

  for (const auto& info : m_outline[slot]->datasets)
    if (info.uniqueId == uniqueId)
      return &info;

  return nullptr;
}

/**
 * @brief Rebuilds the curve list from the shown datasets: one curve each, plus its partner in
 *        the second session in the same colour, or the difference of the two.
 */
void Widgets::SessionExplorer::rebuildTraces()
{
  m_traces.clear();
  const qsizetype shown = ready() ? m_shown.size() : 0;
  for (qsizetype i = 0; i < shown; ++i) {
    const int id     = m_shown.at(i);
    const auto* info = dataset(0, id);
    if (!info)
      continue;

    const int position = static_cast<int>(info - m_outline[0]->datasets.data());
    const QColor color = UI::SerialStudioHelpers::getDatasetColor(position + 1);
    const int partner  = comparing() ? Sessions::pairedDataset(*info, m_outline[1]->datasets) : -1;
    const bool minus   = m_difference && partner >= 0;
    const auto title   = minus ? tr("%1 (difference)").arg(info->title) : info->title;
    m_traces.push_back({0, id, partner, minus, 0.0, 1.0, color, title, info->units, {}});
    requestSummary(0, id);
    if (partner < 0)
      continue;

    requestSummary(1, partner);
    QColor faded = color;
    faded.setAlphaF(kComparisonAlpha);
    if (!minus)
      m_traces.push_back({1,
                          partner,
                          id,
                          false,
                          0.0,
                          1.0,
                          faded,
                          tr("%1 (second)").arg(info->title),
                          info->units,
                          {}});
  }

  assignRanges();
  reduceAll();
  Q_EMIT tracesChanged();
  if (m_cursorA || m_cursorB)
    m_cursorTimer.start();
}

/**
 * @brief Gives every curve its value range: the union over the curves that share its axis.
 */
void Widgets::SessionExplorer::assignRanges()
{
  QHash<QString, QPointF> groups;
  const auto groupOf = [this](const Trace& trace) {
    const int primary = trace.slot == 0 ? trace.uniqueId : trace.partnerId;
    return axisGroup(trace.units, primary, m_ownAxis.contains(primary));
  };

  for (const auto& trace : m_traces) {
    const auto extent = m_extents.constFind(keyOf(trace.slot, trace.uniqueId));
    if (trace.difference || extent == m_extents.constEnd())
      continue;

    const QString group = groupOf(trace);
    const QPointF held  = groups.value(group, *extent);
    groups.insert(group, QPointF(std::min(held.x(), extent->x()), std::max(held.y(), extent->y())));
  }

  for (auto& trace : m_traces) {
    const auto group = groups.constFind(groupOf(trace));
    if (trace.difference || group == groups.constEnd())
      continue;

    const QPointF range = paddedRange(group->x(), group->y());
    trace.yMin          = range.x();
    trace.yMax          = range.y();
  }
}

/**
 * @brief Loads the block summaries of a dataset once.
 */
void Widgets::SessionExplorer::requestSummary(int slot, int uniqueId)
{
  const quint64 key = keyOf(slot, uniqueId);
  if (m_summaries.contains(key) || !m_outline[slot])
    return;

  m_summaries.insert(key, nullptr);
  const int session = m_outline[slot]->sessionId;
  post([session,
        uniqueId](Sessions::OverviewWorker& worker) { return worker.summary(session, uniqueId); },
       [this, slot, session, uniqueId](const Sessions::DatasetSummaryPtr& summary) {
         onSummary(slot, session, uniqueId, summary);
       });
}

/**
 * @brief Takes a dataset's summaries, records its value extent and redraws.
 */
void Widgets::SessionExplorer::onSummary(int slot,
                                         int session,
                                         int uniqueId,
                                         const Sessions::DatasetSummaryPtr& summary)
{
  SS_ASSERT(summary != nullptr, return);

  if (!slotHolds(slot, session))
    return;

  const quint64 key = keyOf(slot, uniqueId);
  m_summaries.insert(key, summary);
  if (summary->status == Sessions::OverviewStatus::Ok) {
    double lo = std::numeric_limits<double>::infinity();
    double hi = -lo;
    for (const auto& block : summary->blocks) {
      lo = std::min(lo, block.minValue);
      hi = std::max(hi, block.maxValue);
    }

    m_extents.insert(key, QPointF(lo, hi));
  }

  assignRanges();
  reduceAll();
  Q_EMIT tracesChanged();
}

/**
 * @brief Decodes the samples of a time range of one dataset on the reader thread. The range is
 *        widened by half its length on each side when that stays cheap, so a small pan redraws
 *        from memory.
 */
void Widgets::SessionExplorer::requestWindow(int slot, int uniqueId, qint64 fromNs, qint64 toNs)
{
  const quint64 key  = keyOf(slot, uniqueId);
  const auto summary = m_summaries.value(key);
  auto& window       = m_windows[key];
  if (window.pending || window.failed || !summary || !m_outline[slot])
    return;

  const qint64 pad = (toNs - fromNs) / 2;
  const bool roomy =
    Sessions::overviewWantsSamples(*summary, fromNs - pad, toNs + pad, m_columns * 2);
  const qint64 lo   = roomy ? fromNs - pad : fromNs;
  const qint64 hi   = roomy ? toNs + pad : toNs;
  const qint64 span = summary->maxSpanNs;
  const int session = m_outline[slot]->sessionId;
  window.pending    = true;
  post(
    [session, uniqueId, lo, hi, span](Sessions::OverviewWorker& worker) {
      const auto samples = worker.window(session, uniqueId, lo, hi, span);
      return Window{false, samples == nullptr, lo, hi, samples};
    },
    [this, slot, session, uniqueId](const Window& loaded) {
      onWindow(slot, session, uniqueId, loaded);
    });
}

/**
 * @brief Takes a decoded window and redraws from it.
 */
void Widgets::SessionExplorer::onWindow(int slot, int session, int uniqueId, const Window& window)
{
  if (!slotHolds(slot, session))
    return;

  m_windows.insert(keyOf(slot, uniqueId), window);
  reduceAll();
}

/**
 * @brief The decoded samples of a dataset in a view past block resolution, or nothing when the
 *        view is above it or the samples are still being read (which this asks for). One sample
 *        on each side of the range is included, also when the view holds none, so the line runs
 *        to the edges of the plot.
 */
Sessions::SampleSpan Widgets::SessionExplorer::windowSamples(int slot,
                                                             int uniqueId,
                                                             qint64 fromNs,
                                                             qint64 toNs)
{
  const quint64 key  = keyOf(slot, uniqueId);
  const auto summary = m_summaries.value(key);
  const bool ok      = summary && summary->status == Sessions::OverviewStatus::Ok;
  if (!ok)
    return {};

  const auto [lo, hi] = Sessions::overviewReachNs(*summary, fromNs, toNs);
  if (!Sessions::overviewWantsSamples(*summary, lo, hi, m_columns))
    return {};

  const auto held = m_windows.constFind(key);
  const bool covered =
    held != m_windows.constEnd() && held->samples && held->fromNs <= lo && held->toNs >= hi;
  if (!covered) {
    requestWindow(slot, uniqueId, lo, hi);
    return {};
  }

  const auto& all   = *held->samples;
  const auto inside = Sessions::samplesBetween(all, fromNs, toNs);
  const auto* first = inside.data() > all.data() ? inside.data() - 1 : inside.data();
  const auto* end   = inside.data() + inside.size();
  const auto* last  = end < all.data() + all.size() ? end + 1 : end;
  return Sessions::SampleSpan(first, static_cast<std::size_t>(last - first));
}

/**
 * @brief The columns of a dataset over the view: exact from samples past block resolution, from
 *        the summaries above it.
 */
std::vector<Sessions::OverviewColumn> Widgets::SessionExplorer::columnsOf(int slot, int uniqueId)
{
  const auto summary = m_summaries.value(keyOf(slot, uniqueId));
  if (!summary || summary->status != Sessions::OverviewStatus::Ok)
    return {};

  const qint64 fromNs = viewNs(slot, m_viewFrom);
  const qint64 toNs   = viewNs(slot, m_viewTo);
  const auto samples  = windowSamples(slot, uniqueId, fromNs, toNs);
  if (samples.empty())
    return Sessions::reduceSummaryToColumns(*summary, fromNs, toNs, m_columns);

  return Sessions::reduceSamplesToColumns(samples, fromNs, toNs, m_columns);
}

/**
 * @brief Computes the points of one curve for the view. Few samples are joined by a line through
 *        each of them; more than that are drawn as one stroke per column.
 */
void Widgets::SessionExplorer::reduceTrace(Trace& trace)
{
  trace.points.clear();
  if (m_columns < 1 || m_viewTo <= m_viewFrom)
    return;

  const qint64 fromNs = viewNs(trace.slot, m_viewFrom);
  const qint64 toNs   = viewNs(trace.slot, m_viewTo);
  const qint64 origin = originNs(trace.slot);
  if (trace.difference) {
    trace.points = Sessions::differencePoints(
      columnsOf(0, trace.uniqueId), columnsOf(1, trace.partnerId), toNs, origin);
    const QPointF range = pointsRange(trace.points);
    trace.yMin          = range.x();
    trace.yMax          = range.y();
    return;
  }

  const auto summary = m_summaries.value(keyOf(trace.slot, trace.uniqueId));
  if (!summary || summary->status != Sessions::OverviewStatus::Ok)
    return;

  const qint64 gapNs = Sessions::overviewGapNs(*summary);
  const auto samples = windowSamples(trace.slot, trace.uniqueId, fromNs, toNs);
  const auto count   = static_cast<qint64>(samples.size());
  if (count > 0 && count <= kLineSamplesPerColumn * m_columns) {
    trace.points = Sessions::samplePoints(samples, origin, gapNs, (toNs - fromNs) / m_columns);
    return;
  }

  const auto columns = samples.empty()
                       ? Sessions::reduceSummaryToColumns(*summary, fromNs, toNs, m_columns)
                       : Sessions::reduceSamplesToColumns(samples, fromNs, toNs, m_columns);
  trace.points       = Sessions::envelopePoints(columns, toNs, origin, gapNs);
}

/**
 * @brief Recomputes every curve and tells the view to redraw. Above block resolution this reads
 *        nothing from the file.
 */
void Widgets::SessionExplorer::reduceAll()
{
  bool ranges = false;
  for (auto& trace : m_traces) {
    const double lo = trace.yMin;
    const double hi = trace.yMax;
    reduceTrace(trace);
    ranges = ranges || lo != trace.yMin || hi != trace.yMax;
  }

  ++m_revision;
  Q_EMIT redrawn();
  if (ranges)
    Q_EMIT tracesChanged();
}

/**
 * @brief Sets the time range on screen and the number of columns it is drawn in.
 */
void Widgets::SessionExplorer::setView(double fromSeconds, double toSeconds, int columns)
{
  const int bounded  = std::clamp(columns, 1, Sessions::kMaxOverviewColumns);
  const bool finite  = std::isfinite(fromSeconds) && std::isfinite(toSeconds);
  const bool changed = fromSeconds != m_viewFrom || toSeconds != m_viewTo || bounded != m_columns;
  if (!finite || !changed || toSeconds <= fromSeconds)
    return;

  m_viewFrom = fromSeconds;
  m_viewTo   = toSeconds;
  m_columns  = bounded;
  reduceAll();
}

/**
 * @brief Hands the points of curve @p index to the series the view draws it from.
 */
void Widgets::SessionExplorer::draw(QXYSeries* series, int index)
{
  if (!series || index < 0 || index >= traceCount())
    return;

  series->replace(m_traces[static_cast<std::size_t>(index)].points);
  Q_EMIT series->update();
}

//--------------------------------------------------------------------------------------------------
// Cursors
//--------------------------------------------------------------------------------------------------

/**
 * @brief Places the cursors. The readouts follow once the cursors settle, since each one reads
 *        the file.
 */
void Widgets::SessionExplorer::setCursors(double aSeconds,
                                          double bSeconds,
                                          bool aShown,
                                          bool bShown)
{
  m_cursorA        = aShown && std::isfinite(aSeconds);
  m_cursorB        = bShown && std::isfinite(bSeconds);
  m_cursorASeconds = aSeconds;
  m_cursorBSeconds = bSeconds;
  m_cursorTimer.start();
}

/**
 * @brief Asks the reader for what the cursors read from each dataset on screen. With one cursor
 *        placed, both ends of the range are that cursor.
 */
void Widgets::SessionExplorer::requestReadouts()
{
  const quint64 serial = ++m_cursorSerial;
  m_readoutData.clear();
  rebuildReadouts();
  if (!ready() || !(m_cursorA || m_cursorB))
    return;

  QSet<quint64> asked;
  const double a = m_cursorA ? m_cursorASeconds : m_cursorBSeconds;
  const double b = m_cursorB ? m_cursorBSeconds : m_cursorASeconds;
  for (const auto& trace : m_traces) {
    for (const int slot : {trace.slot, trace.difference ? 1 : trace.slot}) {
      const int id       = slot == trace.slot ? trace.uniqueId : trace.partnerId;
      const quint64 key  = keyOf(slot, id);
      const auto summary = m_summaries.value(key);
      if (asked.contains(key) || !summary || !m_outline[slot])
        continue;

      asked.insert(key);
      const int session = m_outline[slot]->sessionId;
      const qint64 aNs  = viewNs(slot, a);
      const qint64 bNs  = viewNs(slot, b);
      post(
        [session, id, summary, aNs, bNs](Sessions::OverviewWorker& worker) {
          return worker.readout(session, id, summary, aNs, bNs);
        },
        [this, serial, key](const Sessions::CursorReadout& readout) {
          onReadout(serial, key, readout);
        });
    }
  }
}

/**
 * @brief Takes one dataset's readout, unless the cursors moved since it was asked for.
 */
void Widgets::SessionExplorer::onReadout(quint64 serial,
                                         quint64 key,
                                         const Sessions::CursorReadout& readout)
{
  if (serial != m_cursorSerial)
    return;

  m_readoutData.insert(key, readout);
  rebuildReadouts();
}

/**
 * @brief What the cursors read from curve @p index. A difference curve reads the first minus the
 *        second; a curve with a partner also states the difference of the two means.
 */
QVariantMap Widgets::SessionExplorer::readoutRow(int index) const
{
  SS_ASSERT(index >= 0 && static_cast<std::size_t>(index) < m_traces.size(), return {});
  const auto& trace = m_traces[static_cast<std::size_t>(index)];
  const Sessions::CursorReadout none{kNotANumber, kNotANumber, kNoStatistics};
  const int otherSlot = trace.slot == 0 ? 1 : 0;
  auto own            = m_readoutData.value(keyOf(trace.slot, trace.uniqueId), none);
  const auto other    = m_readoutData.value(keyOf(otherSlot, trace.partnerId), none);
  const bool both     = own.between.count > 0 && other.between.count > 0;
  const double gap    = both ? own.between.mean - other.between.mean : kNotANumber;
  if (trace.difference) {
    own.valueA       = own.valueA - other.valueA;
    own.valueB       = own.valueB - other.valueB;
    own.between.mean = gap;
    own.between.min  = kNotANumber;
    own.between.max  = kNotANumber;
  }

  const bool counted = own.between.count > 0;
  QVariantMap row;
  row[QStringLiteral("title")]  = trace.title;
  row[QStringLiteral("units")]  = trace.units;
  row[QStringLiteral("color")]  = trace.color;
  row[QStringLiteral("valueA")] = m_cursorA ? own.valueA : kNotANumber;
  row[QStringLiteral("valueB")] = m_cursorB ? own.valueB : kNotANumber;
  row[QStringLiteral("delta")]  = (m_cursorA && m_cursorB) ? own.valueB - own.valueA : kNotANumber;
  row[QStringLiteral("count")]  = static_cast<double>(std::max<qint64>(own.between.count, 0));
  row[QStringLiteral("min")]    = counted ? own.between.min : kNotANumber;
  row[QStringLiteral("max")]    = counted ? own.between.max : kNotANumber;
  row[QStringLiteral("mean")]   = counted ? own.between.mean : kNotANumber;
  row[QStringLiteral("meanDifference")] =
    (trace.slot == 0 && !trace.difference) ? gap : kNotANumber;
  return row;
}

/**
 * @brief Rebuilds the readout rows from what has arrived so far.
 */
void Widgets::SessionExplorer::rebuildReadouts()
{
  m_readouts.clear();
  const bool placed = ready() && (m_cursorA || m_cursorB);
  for (int i = 0; placed && i < traceCount(); ++i)
    m_readouts.append(readoutRow(i));

  Q_EMIT readoutsChanged();
}

#endif  // BUILD_COMMERCIAL
