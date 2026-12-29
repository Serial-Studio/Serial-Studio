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

#  include <QSqlError>

#  include "Core/SSAssert.h"
#  include "DataModel/Scripting/ControlScript.h"
#  include "IO/PipelineHost.h"
#  include "Sessions/Export.h"

//--------------------------------------------------------------------------------------------------
// Session health and the loss lane (spec 0144): the 1 Hz sample on the main thread
//--------------------------------------------------------------------------------------------------

/**
 * @brief Variable snapshots the capture queue could not accept this session (pulled diagnostic).
 */
quint64 Sessions::Export::snapshotOverruns() const
{
  return m_snapshotOverruns.load(std::memory_order_relaxed);
}

/**
 * @brief Every loss counter as it reads now: per-source link drops and lost stream blocks from
 *        the pipeline host, then this recorder's own three queues. Main thread, 1 Hz: the host's
 *        counters are pulled exactly as linkStats() pulls them.
 */
std::vector<Sessions::LossReading> Sessions::Export::lossReadings() const
{
  std::vector<LossReading> readings;
  SS_ASSERT(m_pipelineHost != nullptr, return readings);

  for (const auto& row : m_pipelineHost->sourceActivity()) {
    readings.push_back({LossSite::LinkQueue, row.sourceId, row.droppedFrames});
    readings.push_back({LossSite::StreamBlock, row.sourceId, row.lostBlocks});
  }

  readings.push_back({LossSite::RecorderQueue, kNoLossSource, queueOverruns()});
  readings.push_back(
    {LossSite::RawQueue, kNoLossSource, m_rawOverruns.load(std::memory_order_relaxed)});
  readings.push_back(
    {LossSite::SnapshotQueue, kNoLossSource, m_snapshotOverruns.load(std::memory_order_relaxed)});
  return readings;
}

/**
 * @brief Re-baselines the link-loss delta accumulators, the loss ledger and the control-script
 *        sticky flag at session open, so pre-session drops never count against the new session.
 */
void Sessions::Export::resetSessionHealthBaseline()
{
  SS_ASSERT(m_controlScript != nullptr, return);
  SS_ASSERT(m_pipelineHost != nullptr, return);

  m_rawOverruns.store(0, std::memory_order_relaxed);
  m_snapshotOverruns.store(0, std::memory_order_relaxed);

  const auto stats         = m_pipelineHost->linkStats();
  m_lastLinkDroppedSample  = stats.droppedFrames;
  m_lastLinkOverflowSample = stats.overflowBytes;
  m_linkDroppedFrames.store(0, std::memory_order_relaxed);
  m_linkOverflowBytes.store(0, std::memory_order_relaxed);
  m_controlScriptSeen.store(m_controlScript->running(), std::memory_order_relaxed);
  m_lossLedger.rebase(lossReadings());
}

/**
 * @brief Main-thread 1 Hz sample of the session-health classification inputs: sticky
 *        control-script flag and link-loss counter deltas (a decrease means a reader reset). The
 *        same tick feeds the loss ledger and offers what it holds to the worker.
 */
void Sessions::Export::sampleSessionHealth()
{
  SS_ASSERT(m_controlScript != nullptr, return);
  SS_ASSERT(m_pipelineHost != nullptr, return);

  if (m_controlScript->running())
    m_controlScriptSeen.store(true, std::memory_order_relaxed);

  const auto stats = m_pipelineHost->linkStats();

  const quint64 droppedDelta  = stats.droppedFrames >= m_lastLinkDroppedSample
                                ? stats.droppedFrames - m_lastLinkDroppedSample
                                : stats.droppedFrames;
  const quint64 overflowDelta = stats.overflowBytes >= m_lastLinkOverflowSample
                                ? stats.overflowBytes - m_lastLinkOverflowSample
                                : stats.overflowBytes;

  m_lastLinkDroppedSample  = stats.droppedFrames;
  m_lastLinkOverflowSample = stats.overflowBytes;
  m_linkDroppedFrames.fetch_add(droppedDelta, std::memory_order_relaxed);
  m_linkOverflowBytes.fetch_add(overflowDelta, std::memory_order_relaxed);

  m_lossLedger.sample(lossReadings());
  offerLosses();
}

/**
 * @brief Stamps what the ledger holds with the steady clock and offers it to the worker. A loss
 *        record's time is when the sample noticed it, not a sample's time: no data is re-stamped.
 *        An entry the queue refuses stays in the ledger for the next tick.
 */
void Sessions::Export::offerLosses()
{
  if (m_lossLedger.pending() == 0)
    return;

  const auto noticed = DataModel::TimestampedFrame::SteadyClock::now();
  (void)m_lossLedger.drain(
    noticed, [this](const LossEntry& entry) { return m_lossQueue.try_enqueue(entry); });
}

/**
 * @brief Samples once more before the file closes, so loss in the last partial second reaches the
 *        worker ahead of its finalize. Nothing to do before the wiring pass or with no file open.
 */
void Sessions::Export::flushLossLedger()
{
  if (!m_pipelineHost || !m_isOpen.load(std::memory_order_relaxed))
    return;

  m_lossLedger.sample(lossReadings());
  offerLosses();
}

//--------------------------------------------------------------------------------------------------
// The worker's side of the loss lane
//--------------------------------------------------------------------------------------------------

/**
 * @brief Adopts the queue the controller offers loss entries on; bound once, before any drain.
 */
void Sessions::ExportWorker::bindLossQueue(moodycamel::ReaderWriterQueue<LossEntry>* queue)
{
  SS_ASSERT(queue != nullptr, return);
  m_lossQueue = queue;
}

/**
 * @brief Drains the loss queue into session_losses, one row per entry, timed against the session
 *        baseline. Loss rows describe the capture and stay out of both fingerprints.
 */
void Sessions::ExportWorker::writeLosses()
{
  if (!m_lossQueue || !m_db || m_sessionId < 0 || !m_lossQueue->peek())
    return;

  QSqlQuery insert(*m_db);
  if (!insert.prepare(QString::fromLatin1(kLossInsertSql))) [[unlikely]] {
    qWarning() << "[SQLite] Prepare session_losses failed:" << insert.lastError().text();
    return;
  }

  if (!m_db->transaction()) [[unlikely]] {
    noteWriteFailure(0, QStringLiteral("loss transaction"));
    return;
  }

  constexpr int kMaxLossBatch = 1024;
  LossEntry entry;
  int count = 0;
  while (count < kMaxLossBatch && m_lossQueue->try_dequeue(entry)) {
    const auto elapsed = entry.noticed - m_steadyBaseline;
    qint64 ns          = std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count();
    if (ns < 0) [[unlikely]]
      ns = 0;

    ++count;
    if (!insertLossRow(insert, m_sessionId, ns, entry)) [[unlikely]]
      qWarning() << "[SQLite] Insert session_losses failed:" << insert.lastError().text();
  }

  if (!m_db->commit()) [[unlikely]] {
    m_db->rollback();
    noteWriteFailure(0, QStringLiteral("loss commit"));
  }
}

#endif  // BUILD_COMMERCIAL
