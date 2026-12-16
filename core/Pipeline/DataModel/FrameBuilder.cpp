/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020-2025 Alex Spataru
 *
 * This file is dual-licensed:
 *
 * - Under the GNU GPLv3 (or later) for builds that exclude Pro modules.
 * - Under the Serial Studio Commercial License for builds that include
 *   any Pro functionality.
 *
 * You must comply with the terms of one of these licenses, depending
 * on your use case.
 *
 * For GPL terms, see <https://www.gnu.org/licenses/gpl-3.0.html>
 * For commercial terms, see LICENSES/LicenseRef-SerialStudio-Commercial.txt.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later OR LicenseRef-SerialStudio-Commercial
 */

#include "DataModel/FrameBuilder.h"

// clang-format off
extern "C" {
#include <lauxlib.h>
#include <lua.h>
}
// clang-format on

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

#if defined(__APPLE__) && defined(__ENVIRONMENT_MAC_OS_X_VERSION_MIN_REQUIRED__) \
  && __ENVIRONMENT_MAC_OS_X_VERSION_MIN_REQUIRED__ < 130300
#  define SS_APPLE_NO_FLOAT_TO_CHARS 1
#  include <xlocale.h>
#endif
#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <stdexcept>

#include "Core/DataModel/ValueDecoder.h"
#include "Core/IO/IDeviceWriter.h"
#include "Core/ModuleConstruction.h"
#include "Core/Services.h"
#include "Core/SSAssert.h"
#include "Core/TimerEvents.h"
#include "DataModel/ActionBytes.h"
#include "DataModel/FrameBuilder/BuilderFlagAudit.h"
#include "DataModel/FrameBuilder/BuilderSupport.h"
#include "DataModel/NotificationCenter.h"
#include "DataModel/ProjectModel.h"
#include "DataModel/Scripting/ControlScript.h"
#include "DataModel/Scripting/DeviceWriteApi.h"
#include "DataModel/Scripting/FrameParser.h"
#include "DataModel/Scripting/FrameParserPipeline.h"

DataModel::FrameBuilder* DataModel::FrameBuilder::s_instance = nullptr;

//--------------------------------------------------------------------------------------------------
// Constructor & singleton access
//--------------------------------------------------------------------------------------------------

/**
 * @brief Constructs the FrameBuilder singleton and wires its watchdog/license hooks.
 */
DataModel::FrameBuilder::FrameBuilder(Core::Bus::MessageBus& bus)
  : m_bus(bus)
  , m_flagChecker(this)
  , m_parseBudgetEnabled(true)
  , m_lastConnectedState(false)
  , m_lastPausedState(false)
  , m_playerOpen(m_flagChecker, BuilderFlagAudit::kPlayerOpen, false)
  , m_playerOpenMask{}
  , m_captureDatasetValues(m_flagChecker, BuilderFlagAudit::kCaptureDatasetValues, false)
  , m_captureFlagsDirty(true)
  , m_externalTableUsers(0)
  , m_captureLatestFrame(m_flagChecker, BuilderFlagAudit::kCaptureLatestFrame, false)
  , m_changeDriven(m_flagChecker, BuilderFlagAudit::kChangeDriven, false)
  , m_shuttingDown(false)
  , m_seenEngineEpoch(-1)
  , m_operationMode(m_flagChecker, BuilderFlagAudit::kOperationMode, SerialStudio::ProjectFile)
  , m_projectDecoderMethod(SerialStudio::PlainText)
  , m_parsedFrameCount(0)
  , m_skippedFrameCount(0)
  , m_projectSyncInFlight(false)
  , m_projectSyncPending(false)
  , m_tableChannel(*this, m_tableStore)
  , m_quickPlot(m_operationMode)
  , m_tableApi(*this, m_tableStore, m_tableChannel.guiSnapshot())
  , m_transforms(m_frame, m_tableStore, [this](lua_State* L) { installTableApiNamesLua(L); })
  , m_dispatch(m_transforms)
  , m_replay(m_captureDatasetValues, m_tableStore, m_dispatch.exprEngineRef())
  , m_streamValuesDirty(false)
  , m_latestFrameSourceId(-1)
  , m_latestFrameSeq(0)
  , m_latestTap(*this, m_latestFrames, m_latestFrameSourceId, m_latestFrameSeq, m_parseBudget)
  , m_compileGuard(0)
  , m_compilePending(false)
  , m_poolPolicy(kFramePoolSize)
  , m_framePoolGeneration(1)
  , m_maskSinks(false)
  , m_stager(*this, m_framePoolGeneration, m_maskSinks)
  , m_publisher(m_maskSinks, m_flagChecker)
  , m_announcer(*this, m_frame, m_streamSourceIds)
  , m_deferredProjectSnapshot(std::nullopt)
  , m_wiring(*this, m_playerOpenMask)
{
  m_framePool.reserve(kFramePoolSize);
  for (int i = 0; i < kFramePoolSize; ++i)
    m_framePool.emplace_back(std::make_shared<PooledFrameSlot>());

  if (auto* app = qApp)
    connect(app, &QCoreApplication::aboutToQuit, this, &DataModel::FrameBuilder::prepareShutdown);
}

/**
 * @brief Latches shutdown and tears the script engines down on the frame builder's own thread.
 *        Runs queued ahead of the pipeline thread's quit() (PipelineHost::shutdown) so the Lua
 *        states and QJSEngines die on the thread that owns them; idempotent for the aboutToQuit
 *        fallback on paths that never start the pipeline.
 */
void DataModel::FrameBuilder::prepareShutdown()
{
  m_shuttingDown = true;
  destroyTransformEngines();
}

/**
 * @brief Returns this session's frame builder; a reach before adoption is a named fatal.
 */
DataModel::FrameBuilder& DataModel::FrameBuilder::instance()
{
  SS_ASSERT(s_instance != nullptr, Core::ModuleConstruction::reportUnavailable(staticMetaObject));
  return *s_instance;
}

//--------------------------------------------------------------------------------------------------
// Frame pool
//--------------------------------------------------------------------------------------------------

/**
 * @brief Default-constructs a pool slot with no template generation or bound source frame.
 */
DataModel::FrameBuilder::PooledFrameSlot::PooledFrameSlot() : generation(0), matchedSrc(nullptr) {}

/**
 * @brief Bumps the pool generation after a template rebuild so stale slots full-assign on reuse,
 *        and clears slot ownership so the next claims re-partition the pool. Structure is not
 *        republished here: the snapshot goes out lazily just before the first block of the new
 *        generation, so a block never arrives ahead of its layout.
 */
void DataModel::FrameBuilder::invalidateFramePool() noexcept
{
  ++m_framePoolGeneration;
  m_publishedStructureGeneration.clear();
  m_poolPolicy.releaseOwnership();
  m_stager.refreshBudget(m_frame.groups.empty() && !m_sourceFrames.isEmpty()
                           ? m_sourceFrames.constBegin().value()
                           : m_frame);
}

/**
 * @brief Builds the structure consumers reconfigure from: the frame's layout stamped with the
 *        generation its blocks will carry. Runs on structural change only, never per frame, so
 *        the deep copy it makes is the copy the per-frame publish no longer has to.
 */
DataModel::StructureSnapshotPtr DataModel::FrameBuilder::buildStructureSnapshot(
  const DataModel::Frame& src)
{
  auto snapshot        = std::make_shared<DataModel::StructureSnapshot>();
  snapshot->generation = m_framePoolGeneration;
  snapshot->data       = src;
  return snapshot;
}

/**
 * @brief Returns whether @p sourceId already saw a snapshot for the current pool generation.
 */
bool DataModel::FrameBuilder::structureIsCurrent(int sourceId) const noexcept
{
  const auto it = m_publishedStructureGeneration.find(sourceId);
  return it != m_publishedStructureGeneration.end() && it->second == m_framePoolGeneration;
}

/**
 * @brief Records that @p sourceId's structure for the current generation has been published.
 */
void DataModel::FrameBuilder::noteStructurePublished(int sourceId) noexcept
{
  m_publishedStructureGeneration[sourceId] = m_framePoolGeneration;
}

//--------------------------------------------------------------------------------------------------
// Block staging (spec 0055)
//--------------------------------------------------------------------------------------------------

/**
 * @brief Publishes @p sourceId's structure once per pool generation, before that source's first
 *        block, so the dashboard reconfigures before values for the new layout arrive. The
 *        generation is announced first (spec 0074) on its own signal -- the inner Frame does not
 *        carry it -- and the Sparkplug publisher pairs it with the structurePublished that follows.
 */
void DataModel::FrameBuilder::ensureStructurePublished(int sourceId, const DataModel::Frame& src)
{
  if (structureIsCurrent(sourceId)) [[likely]]
    return;

  static auto& pipeline = IO::PipelineHost::instance();
  pipeline.publishStructureToDashboard(buildStructureSnapshot(src));
  noteStructurePublished(sourceId);

  Q_EMIT structureGenerationChanged(m_framePoolGeneration);
  Q_EMIT structurePublished(sourceId, src);
}

/**
 * @brief Flushes every open block regardless of fill (queued from the GUI display tick, spec 0055
 *        D1). A source that has gone quiet would otherwise hold its partial block indefinitely,
 *        because the cap and the epoch check are only reached while frames keep arriving.
 */
void DataModel::FrameBuilder::flushOpenBlocks()
{
  m_stager.flushAll();
}

/**
 * @brief Probes for a free pool slot (use_count()==1 is exact: all aliases live on this thread)
 *        or returns kInvalidSlotIdx when every slot is pinned. Per-source affinity: a source
 *        reclaims its last slot so interleaved multi-source publishes keep the pointer-identity
 *        fast path and the span lane's retained values; foreign slots are stolen only last.
 */
size_t DataModel::FrameBuilder::claimPoolSlot(int sourceId, bool hintedOnly) noexcept
{
  SS_ASSERT_HOTPATH(sourceId >= 0);

  const auto [idx, pick] = m_poolPolicy.claim(
    sourceId, hintedOnly, [this](std::size_t slot) { return m_framePool[slot].use_count() == 1; });

  Q_UNUSED(pick)
  return idx;
}

/**
 * @brief Logs the one-shot block-pool exhaustion warning. There is no heap fallback on this path:
 *        a failed claim drops the batch from every sink, so the message must say so.
 */
SS_COLD void DataModel::FrameBuilder::notePoolExhausted()
{
  static bool warned = false;
  if (!warned) [[unlikely]] {
    warned = true;
    qWarning() << "[FrameBuilder] Block pool exhausted (" << DataModel::BlockStager::kBlockPoolSlots
               << " slots), consumers are not draining; dropping blocks.";
    static auto& nc = NotificationCenter::instance();
    QMetaObject::invokeMethod(
      &nc,
      "postWarning",
      Qt::QueuedConnection,
      Q_ARG(QString, QStringLiteral("FrameBuilder")),
      Q_ARG(QString, tr("Block pool exhausted")),
      Q_ARG(QString,
            tr("Serial Studio can't keep up with the data: the dashboard, a recording, or an API "
               "client is too slow, so some data is missing from the display and from recordings. "
               "Close a heavy widget, stop a recording, or lower the data rate.")));
  }
}

/**
 * @brief BlockStagerHost hook: forwards the stager's pool-exhaustion note to the shared warning.
 */
void DataModel::FrameBuilder::noteStagingPoolExhausted()
{
  notePoolExhausted();
}

/**
 * @brief BlockStagerHost hook: publishes a flushed block through the one sink fan-out.
 */
void DataModel::FrameBuilder::publishStagedBlock(const DataModel::DataBlockPtr& block)
{
  m_publisher.publish(block);
}

/**
 * @brief BlockStagerHost hook: announces @p sourceId's structure ahead of its first block.
 */
void DataModel::FrameBuilder::announceStructure(int sourceId, const DataModel::Frame& src)
{
  ensureStructurePublished(sourceId, src);
}

/**
 * @brief BlockStagerHost hook: the display tick's flush epoch, read per staged frame so a
 *        producing source closes its block on its next frame instead of waiting for the queued
 *        flushOpenBlocks() nudge.
 */
quint64 DataModel::FrameBuilder::stagingFlushEpoch() const
{
  static auto& pipeline = IO::PipelineHost::instance();
  return pipeline.flushEpoch();
}

/**
 * @brief Binds a structure-synced slot to its source template: remembers the match and rebuilds
 *        the flattened dataset table the span lane walks.
 */
void DataModel::FrameBuilder::bindSlotTemplate(PooledFrameSlot* slot, const DataModel::Frame& src)
{
  SS_ASSERT(slot != nullptr, return);
  // code-verify off
  // Debug-only structural parity check: compare_frames walks every group and dataset, so a
  // release evaluation would add an O(datasets) pass to every slot rebind.
  Q_ASSERT(compare_frames(slot->frame.data, src));
  // code-verify on

  slot->matchedSrc = &src;

  slot->flat.clear();
  for (auto& group : slot->frame.data.groups)
    for (auto& dataset : group.datasets)
      slot->flat.push_back(&dataset);
}

/**
 * @brief Syncs a claimed slot's structure to @p src. Returns true when only values need
 *        refreshing (the steady state); false when the slot was full-assigned from the template.
 */
bool DataModel::FrameBuilder::preparePooledSlot(PooledFrameSlot* slot, const DataModel::Frame& src)
{
  SS_ASSERT_HOTPATH(slot != nullptr);

  if (slot->generation == m_framePoolGeneration && slot->matchedSrc == &src) [[likely]] {
    // code-verify off
    // Debug-only parity check on the steady-state fast path; compare_frames is an O(datasets)
    // walk that must never run per frame in release.
    Q_ASSERT(compare_frames(slot->frame.data, src));
    // code-verify on
    return true;
  }

  if (slot->generation == m_framePoolGeneration && slot->frame.data.sourceId == src.sourceId
      && compare_frames(slot->frame.data, src)) {
    bindSlotTemplate(slot, src);
    return true;
  }

  slot->frame.data = src;
  slot->generation = m_framePoolGeneration;
  bindSlotTemplate(slot, src);
  return false;
}

//--------------------------------------------------------------------------------------------------
// Public accessors
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns the current project-mode frame.
 */
const DataModel::Frame& DataModel::FrameBuilder::frame() const noexcept
{
  return m_frame;
}

/**
 * @brief Returns the number of project frames published since the last counter reset.
 */
quint64 DataModel::FrameBuilder::parsedFrameCount() const noexcept
{
  return m_parsedFrameCount;
}

/**
 * @brief Returns the number of frames dropped by the parse-load budget since the last reset.
 */
quint64 DataModel::FrameBuilder::skippedFrameCount() const noexcept
{
  return m_skippedFrameCount;
}

/**
 * @brief Returns how many per-dataset transform calls have failed since the last engine rebuild.
 */
quint64 DataModel::FrameBuilder::transformErrorCount() const noexcept
{
  return m_transforms.errorCount();
}

/**
 * @brief Returns the uniqueId of the dataset whose transform error message is retained, or -1.
 */
int DataModel::FrameBuilder::lastTransformDataset() const noexcept
{
  return m_transforms.lastErrorDataset();
}

/**
 * @brief Returns the retained message of the first failure of the current failing dataset.
 */
const QString& DataModel::FrameBuilder::lastTransformError() const noexcept
{
  return m_transforms.lastError();
}

/**
 * @brief Zeroes the parsed/skipped frame counters (used by the throughput benchmark).
 */
void DataModel::FrameBuilder::resetFrameCounters()
{
  if (QThread::currentThread() != thread()) {
    invokeOnBuilderThreadBlocking([this] { resetFrameCounters(); });
    return;
  }

  m_parsedFrameCount  = 0;
  m_skippedFrameCount = 0;
}

/**
 * @brief Enables/disables the parse-load budget guard (disabled by the throughput benchmark).
 */
void DataModel::FrameBuilder::setParseBudgetEnabled(bool enabled)
{
  if (QThread::currentThread() != thread()) {
    invokeOnBuilderThreadBlocking([this, enabled] { setParseBudgetEnabled(enabled); });
    return;
  }

  m_parseBudgetEnabled = enabled;
}

/**
 * @brief Returns the current Quick Plot frame.
 */
const DataModel::Frame& DataModel::FrameBuilder::quickPlotFrame() const noexcept
{
  return m_quickPlot.frame();
}

/**
 * @brief The Quick Plot lane's detected format; Save as Project reads it in the same blocking
 *        hop as the frame (spec 0106 R12).
 */
const DataModel::LineFormat& DataModel::FrameBuilder::quickPlotFormat() const noexcept
{
  return m_quickPlot.format();
}

/**
 * @brief Returns the shared DataTableStore for read-only callers (e.g. clearLookupCache).
 */
const DataModel::DataTableStore& DataModel::FrameBuilder::tableStore() const noexcept
{
  return m_tableStore;
}

/**
 * @brief Mutable DataTableStore access for main-thread writers (the API value commands).
 */
DataModel::DataTableStore& DataModel::FrameBuilder::tableStore() noexcept
{
  return m_tableStore;
}

/**
 * @brief Returns the latest captured frame for @p sourceId, the newest across all sources when
 *        @p sourceId is negative, or nullptr when capture is off or nothing arrived yet.
 */
const DataModel::FrameBuilder::LatestFrameInfo* DataModel::FrameBuilder::latestFrame(
  int sourceId) const noexcept
{
  const int key = (sourceId >= 0) ? sourceId : m_latestFrameSourceId;
  if (key < 0)
    return nullptr;

  const auto it = m_latestFrames.constFind(key);
  return (it != m_latestFrames.constEnd()) ? &it.value() : nullptr;
}

//--------------------------------------------------------------------------------------------------
// External connection setup
//--------------------------------------------------------------------------------------------------

/**
 * @brief Wires ConnectionManager and ProjectModel signals to the FrameBuilder.
 */
void DataModel::FrameBuilder::setupExternalConnections()
{
  connect(&IO::PipelineHost::instance(),
          &IO::PipelineHost::parkedOnGuiChanged,
          this,
          &DataModel::FrameBuilder::onPipelineParkedChanged,
          Qt::DirectConnection);

  connect(&DataModel::ProjectModel::instance(),
          &DataModel::ProjectModel::sourceDeleted,
          this,
          &DataModel::FrameBuilder::onSourceRemoved);

  connect(&DataModel::ProjectModel::instance(),
          &DataModel::ProjectModel::sourceChanged,
          this,
          &DataModel::FrameBuilder::refreshProjectSourceSnapshot);

  connect(&DataModel::ProjectModel::instance(),
          &DataModel::ProjectModel::changeDrivenTransformsChanged,
          this,
          [this] { m_captureFlagsDirty = true; });

  connect(&Core::services().timerEvents,
          &Misc::TimerEvents::timeout1Hz,
          this,
          &DataModel::FrameBuilder::collectTransformEngineGarbage);

  connect(&Core::services().timerEvents, &Misc::TimerEvents::timeout1Hz, this, [this] {
    m_parseBudget.maintain(BudgetClock::now());
    m_latestTap.publishParseLoads();
    m_flagChecker.check();
  });

  wireDisplayTickHooks(Core::services().timerEvents, IO::PipelineHost::instance());

  m_wiring.watchPlayers();
  m_wiring.watchOperationMode();
  m_wiring.watchLinkState();
  m_wiring.watchLicense();
  m_wiring.watchProjectScripting();

  wireAsyncSinkHooks();

  m_operationMode = IO::PipelineHost::instance().operationMode();
  m_playerOpen    = anyPlayerOpen();
  refreshLatestFrameCapture();
}

/**
 * @brief Adopts the sinks the composition root resolved (spec 0077): the publisher's table plus
 *        the two read-only observers the masked lane reaches by slot, with the pipeline the
 *        dashboard hop goes through. Every root binds here BEFORE any wiring, or the first flushed
 *        block publishes through a null host. Binds on the builder's thread when called elsewhere.
 */
void DataModel::FrameBuilder::bindBlockSinks(std::span<DataModel::IBlockSink* const> sinks,
                                             DataModel::IBlockSink* server,
                                             DataModel::IBlockSink* grpc)
{
  SS_ASSERT(sinks.size() <= BlockPublisher::Sinks::kMaxSinks, return);

  static auto& pipeline = IO::PipelineHost::instance();

  BlockPublisher::Sinks table;
  table.pipeline = &pipeline;
  table.server   = server;
  table.grpc     = grpc;
  for (auto* sink : sinks) {
    SS_ASSERT(sink != nullptr, return);
    table.sinks[table.sinkCount++] = sink;
  }

  if (QThread::currentThread() != thread()) {
    invokeOnBuilderThreadBlocking([this, table] { m_publisher.bind(table); });
    return;
  }

  m_publisher.bind(table);
}

/**
 * @brief Wires every input of the cached any-async-sink and latest-frame-capture flags: each bound
 *        sink's activity edge, the API observer's edge for the capture flag and the control
 *        script's running edge. A sink left out of the bound table never reaches the flag and its
 *        recording is a valid-looking empty file, so that table is the flags' contract.
 */
void DataModel::FrameBuilder::wireAsyncSinkHooks()
{
  const auto& sinks = m_publisher.sinks();
  SS_ASSERT(sinks.pipeline != nullptr, return);
  SS_ASSERT_LOG(sinks.sinkCount > 0);

  const auto refresh = [this] {
    m_publisher.refreshSinkFlag();
  };
  for (std::size_t i = 0; i < sinks.sinkCount; ++i)
    connect(sinks.sinks[i], &DataModel::IBlockSink::sinkActivityChanged, this, refresh);

  if (sinks.server)
    connect(sinks.server, &DataModel::IBlockSink::sinkActivityChanged, this, [this] {
      refreshLatestFrameCapture();
    });

  static auto& controlScript = DataModel::ControlScript::instance();
  connect(&controlScript, &DataModel::ControlScript::runningChanged, this, [this] {
    refreshLatestFrameCapture();
  });
}

/**
 * @brief Wires the two display-tick hooks. Both connections are queued by construction (the
 *        builder is pipeline-affine): the tick advances the flush epoch so a producing source
 *        closes its block on its next frame, and the queued call closes the block of a source that
 *        has gone quiet and would otherwise never reach the epoch check.
 */
void DataModel::FrameBuilder::wireDisplayTickHooks(Misc::TimerEvents& timers,
                                                   IO::PipelineHost& pipeline)
{
  connect(&timers,
          &Misc::TimerEvents::uiTimeout,
          this,
          &DataModel::FrameBuilder::refreshStreamDrivenFrames);

  connect(
    &timers,
    &Misc::TimerEvents::uiTimeout,
    &pipeline,
    [&pipeline] { pipeline.bumpFlushEpoch(); },
    Qt::DirectConnection);

  connect(&timers, &Misc::TimerEvents::uiTimeout, this, [this] { flushOpenBlocks(); });
}

/**
 * @brief Public entry point for the cached any-async-sink refresh, so a sink whose enable state
 *        moved can re-derive it from its own thread. Every sink must reach this: a missed input
 *        leaves the flag stale and the recording produces a valid-looking, empty file.
 */
void DataModel::FrameBuilder::refreshAsyncSinks()
{
  if (QThread::currentThread() != thread()) {
    invokeOnBuilderThread([this] { refreshAsyncSinks(); });
    return;
  }

  m_publisher.refreshSinkFlag();
}

/**
 * @brief Drops the per-source "structure already published" marks so the next staged block
 *        republishes the layout. A consumer that hard-reset itself (Dashboard::resetData(true) on
 *        a player opening or a disconnect) would otherwise wait for a pool-generation bump that a
 *        replay never causes, and sit empty while blocks arrive for a layout it no longer holds.
 */
void DataModel::FrameBuilder::forgetPublishedStructures()
{
  if (QThread::currentThread() != thread()) {
    invokeOnBuilderThread([this] { forgetPublishedStructures(); });
    return;
  }

  m_publishedStructureGeneration.clear();
}

/**
 * @brief Refreshes the cached player flag and playback transforms on any player open/close, and
 *        hands the replay pools' storage back once the last player is gone.
 */
void DataModel::FrameBuilder::onPlayerOpenChanged()
{
  const bool wasOpen  = m_playerOpen;
  m_playerOpen        = anyPlayerOpen();
  m_captureFlagsDirty = true;
  rebuildTransformsForPlayback();

  if (wasOpen && !m_playerOpen)
    releaseReplayPoolStorage();
}

/**
 * @brief Returns every idle pool slot's storage to the allocator after the last player closes: a
 *        replay binds slots to the project's full column layout and cycles hundreds of frame
 *        slots, and pool storage otherwise persists for the whole session. Busy slots (a consumer
 *        still draining) are skipped; the next claim rebinds them.
 */
void DataModel::FrameBuilder::releaseReplayPoolStorage()
{
  SS_ASSERT_LOG(QThread::currentThread() == thread());

  m_stager.releaseIdleStorage();

  for (auto& slot : m_framePool) {
    if (slot.use_count() != 1)
      continue;

    slot->frame      = DataModel::TimestampedFrame();
    slot->generation = 0;
    slot->matchedSrc = nullptr;
    slot->flat       = {};
  }

  m_poolPolicy.releaseOwnership();
}

/**
 * @brief Recomputes the cached latest-frame capture flag (control script running, or the API
 *        observer consuming: enabled with a client attached); drops the retained chunks when every
 *        consumer is gone so FrameReader slots unpin.
 */
void DataModel::FrameBuilder::refreshLatestFrameCapture()
{
  const bool wasEnabled = m_captureLatestFrame;
  m_captureLatestFrame  = BuilderFlagAudit::deriveCaptureLatest(*this);

  if (wasEnabled && !m_captureLatestFrame)
    clearLatestFrames();
}

/**
 * @brief Drops every retained capture and moves the sequence on, so the GUI mirror republishes
 *        the empty map: the latest-frame mirror compares sequences, and a clear that left
 *        the sequence alone kept io.getLatestFrame serving the previous connection's frame.
 */
void DataModel::FrameBuilder::clearLatestFrames()
{
  m_latestFrames.clear();
  m_latestFrameSourceId = -1;
  ++m_latestFrameSeq;
}

//--------------------------------------------------------------------------------------------------
// Project model sync
//--------------------------------------------------------------------------------------------------

/**
 * @brief Rebuilds m_frame from ProjectModel's in-memory state (no file I/O); the GUI-thread caller
 *        carries the data across. A sync arriving while one is in flight is coalesced, not dropped
 *        (spec 0099 f7): the running loop applies one more snapshot before clearing in-flight, so
 *        the pipeline never keeps a stale project; a parked sync waits on the deferred snapshot.
 */
void DataModel::FrameBuilder::syncFromProjectModel()
{
  if (QThread::currentThread() != thread()) {
    if (m_projectSyncInFlight.exchange(true, std::memory_order_acq_rel)) {
      m_projectSyncPending.store(true, std::memory_order_release);
      return;
    }

    for (;;) {
      m_projectSyncPending.store(false, std::memory_order_release);
      auto snapshot = collectProjectSnapshot();
      if (IO::PipelineHost::pipelineParkedOnGui()) [[unlikely]] {
        m_deferredProjectSnapshot = std::move(snapshot);
        break;
      }

      invokeOnBuilderThreadBlocking([this, snapshot = std::move(snapshot)]() mutable {
        applyProjectSnapshot(std::move(snapshot));
      });

      if (!m_projectSyncPending.load(std::memory_order_acquire))
        break;
    }

    m_projectSyncInFlight.store(false, std::memory_order_release);
    return;
  }

  ProjectSnapshot snapshot;
  IO::PipelineHost::runOnGuiThreadBlocking([&] { snapshot = collectProjectSnapshot(); });
  applyProjectSnapshot(std::move(snapshot));
}

/**
 * @brief Reads ProjectModel's live state. Must run on the GUI thread, which owns that model.
 */
DataModel::FrameBuilder::ProjectSnapshot DataModel::FrameBuilder::collectProjectSnapshot()
{
  static auto& pm = DataModel::ProjectModel::instance();
  SS_ASSERT_LOG(!pm.title().isEmpty());

  ProjectSnapshot snapshot;
  snapshot.title              = pm.title();
  snapshot.transformLibrary   = pm.transformLibraryCode();
  snapshot.transformLibraryJs = pm.transformLibraryJsCode();
  snapshot.groups             = BuilderSupport::buildEnabledGroups(pm.groups());
  snapshot.actions            = pm.actions();
  snapshot.sources            = pm.sources();
  snapshot.decoder            = pm.decoderMethod();
  return snapshot;
}

/**
 * @brief Hands a snapshot deferred by the parked path back to the builder thread. The apply is
 *        POSTED, never run here: the bracket closes inside the script call that parked the
 *        pipeline, i.e. mid-frame, and applyProjectSnapshot clears m_frame -- which the running
 *        dataset pass still holds references into. The event-loop turn is what makes it safe.
 */
void DataModel::FrameBuilder::onPipelineParkedChanged(bool parked)
{
  if (parked || m_shuttingDown)
    return;

  if (!m_deferredProjectSnapshot.has_value()) [[likely]]
    return;

  QMetaObject::invokeMethod(this, [this] { applyDeferredProjectSnapshot(); }, Qt::QueuedConnection);
}

/**
 * @brief Applies the snapshot the parked path held, on the builder thread and outside any parse
 *        pass. Idempotent: a wake with nothing held is a no-op.
 */
void DataModel::FrameBuilder::applyDeferredProjectSnapshot()
{
  SS_ASSERT(QThread::currentThread() == thread(), return);

  if (!m_deferredProjectSnapshot.has_value())
    return;

  auto snapshot = std::move(*m_deferredProjectSnapshot);
  m_deferredProjectSnapshot.reset();
  applyProjectSnapshot(std::move(snapshot));
}

/**
 * @brief Rebuilds m_frame from an already-collected project snapshot. Builder thread only, and it
 *        deliberately never reaches back to the GUI: the caller brought the data with it. The
 *        filter bank is built before the pool is invalidated, so every later copy of the template
 *        carries the slot its dataset was given (spec 0133).
 */
void DataModel::FrameBuilder::applyProjectSnapshot(ProjectSnapshot snapshot)
{
  SS_ASSERT(QThread::currentThread() == thread(), return);

  QString title                          = std::move(snapshot.title);
  std::vector<DataModel::Group> groups   = std::move(snapshot.groups);
  std::vector<DataModel::Action> actions = std::move(snapshot.actions);
  std::vector<DataModel::Source> sources = std::move(snapshot.sources);
  const auto decoder                     = snapshot.decoder;

  clear_frame(m_frame);
  m_sourceFrames.clear();
  m_sourceFrameCounters.clear();
  m_republishGate.clear();
  m_streamDatasetIds.clear();
  m_streamValuesDirty = false;
  m_captureFlagsDirty = true;

  m_frame.title              = std::move(title);
  m_frame.transformLibrary   = std::move(snapshot.transformLibrary);
  m_frame.transformLibraryJs = std::move(snapshot.transformLibraryJs);
  m_frame.groups             = std::move(groups);
  m_frame.actions            = std::move(actions);
  m_frame.sources            = std::move(sources);
  m_projectDecoderMethod     = decoder;

  finalize_frame(m_frame);
  m_filters.build(m_frame);
  invalidateFramePool();
  initializeTableStore(false);
  compileTransforms();
  parseBudgetReset();
  m_shortFrameWatch.rebuild(m_frame);

  SS_ASSERT_LOG(!m_frame.title.isEmpty());

  Q_EMIT jsonFileMapChanged();
}

//--------------------------------------------------------------------------------------------------
// Quick Plot header registration
//--------------------------------------------------------------------------------------------------

/**
 * @brief Registers Quick Plot channel headers, or clears them when @p headers is empty.
 */
void DataModel::FrameBuilder::registerQuickPlotHeaders(const QStringList& headers)
{
  if (QThread::currentThread() != thread()) {
    invokeOnBuilderThreadBlocking([this, headers] { registerQuickPlotHeaders(headers); });
    return;
  }

  m_quickPlot.setHeaders(headers);
}

//--------------------------------------------------------------------------------------------------
// Hotpath data processing functions
//--------------------------------------------------------------------------------------------------

/**
 * @brief Records the latest received chunk for @p sourceId: a retained pool reference (the
 *        FrameReader claim probe skips pinned slots), zero copy, gated on m_captureLatestFrame.
 */
void DataModel::FrameBuilder::captureLatestChunk(int sourceId, const IO::CapturedDataPtr& data)
{
  SS_ASSERT(data, return);
  SS_ASSERT(m_captureLatestFrame, return);

  auto& entry    = m_latestFrames[sourceId];
  entry.chunk    = data;
  entry.sourceId = sourceId;
  entry.sequence = ++m_latestFrameSeq;
  entry.timestampMs =
    std::chrono::duration_cast<std::chrono::milliseconds>(data->timestamp.time_since_epoch())
      .count();

  m_latestFrameSourceId = sourceId;
}

/**
 * @brief Records the parser's channel tokens for the latest chunk via implicit sharing.
 */
void DataModel::FrameBuilder::captureLatestChannels(int sourceId, const QStringList& channels)
{
  SS_ASSERT(m_captureLatestFrame, return);
  SS_ASSERT(!channels.isEmpty(), return);

  const auto it = m_latestFrames.find(sourceId);
  if (it == m_latestFrames.end()) [[unlikely]]
    return;

  it->channels         = channels;
  it->channelsSequence = it->sequence;
}

/**
 * @brief Span-lane twin of captureLatestChannels: in-place UTF-8 writes into the reused token
 *        list keep the capture allocation-free in steady state. @p count is span-lane bounded.
 */
void DataModel::FrameBuilder::captureLatestChannelSpans(int sourceId,
                                                        const QByteArrayView* spans,
                                                        qsizetype count)
{
  SS_ASSERT(spans != nullptr, return);
  SS_ASSERT(m_captureLatestFrame, return);
  SS_ASSERT(count > 0 && count <= kMaxSpanFields,
            count = std::clamp<qsizetype>(count, 0, kMaxSpanFields));

  const auto it = m_latestFrames.find(sourceId);
  if (it == m_latestFrames.end()) [[unlikely]]
    return;

  it->channels.resize(count);
  for (qsizetype i = 0; i < count; ++i)
    DataModel::assign_utf8_in_place(it->channels[i], spans[i]);

  it->channelsSequence = it->sequence;
}

/**
 * @brief Dispatches a captured chunk to the parser for the current operation mode.
 */
void DataModel::FrameBuilder::hotpathRxFrame(const IO::CapturedDataPtr& data)
{
  SS_ASSERT_HOTPATH(data);
  SS_ASSERT_HOTPATH(!data->data.isEmpty());

  if (m_captureLatestFrame) [[unlikely]]
    captureLatestChunk(0, data);

  switch (m_operationMode) {
    case SerialStudio::QuickPlot:
      parseQuickPlotFrame(data);
      break;
    case SerialStudio::ProjectFile:
      parseProjectFrame(data);
      break;
    case SerialStudio::ConsoleOnly:
      break;
    default:
      break;
  }
}

/**
 * @brief Per-source variant of hotpathRxFrame -- routes data through the matching source parser.
 */
void DataModel::FrameBuilder::hotpathRxSourceFrame(int sourceId, const IO::CapturedDataPtr& data)
{
  SS_ASSERT_HOTPATH(sourceId >= 0);
  SS_ASSERT_HOTPATH(data);
  SS_ASSERT_HOTPATH(!data->data.isEmpty());

  if (m_operationMode != SerialStudio::ProjectFile) {
    hotpathRxFrame(data);
    return;
  }

  if (m_captureLatestFrame) [[unlikely]]
    captureLatestChunk(sourceId, data);

  parseProjectFrame(sourceId, data);
}

//--------------------------------------------------------------------------------------------------
// Private slots
//--------------------------------------------------------------------------------------------------

/**
 * @brief Wipes transform engines on source deletion -- ProjectModel renumbers IDs and engines
 * recompile lazily.
 */
void DataModel::FrameBuilder::onSourceRemoved()
{
  destroyTransformEngines();
}

/**
 * @brief Drops mode-scoped frame state on operation-mode changes so the next published frame is
 *        rebuilt from the active mode's template instead of a recycled pool slot.
 */
void DataModel::FrameBuilder::onOperationModeChanged()
{
  static auto& pipeline = IO::PipelineHost::instance();
  const auto mode       = pipeline.operationMode();
  SS_ASSERT(mode >= SerialStudio::ProjectFile && mode <= SerialStudio::QuickPlot, return);

  m_operationMode = mode;
  m_quickPlot.reset();
  m_sourceFrames.clear();
  m_sourceFrameCounters.clear();
  m_republishGate.clear();
  m_streamDatasetIds.clear();
  m_streamValuesDirty = false;
  clearLatestFrames();
  invalidateFramePool();
  parseBudgetReset();
  m_shortFrameWatch.resetWatermarks();
}

/**
 * @brief SessionAnnouncerHost hook: builds and publishes a per-source template frame for dashboard
 *        configuration.
 */
void DataModel::FrameBuilder::announceSourceTemplate(const DataModel::Source& src)
{
  DataModel::Frame srcFrame;
  srcFrame.sourceId                   = src.sourceId;
  srcFrame.title                      = m_frame.title;
  srcFrame.actions                    = m_frame.actions;
  srcFrame.containsCommercialFeatures = m_frame.containsCommercialFeatures;
  for (const auto& g : m_frame.groups)
    if (g.sourceId == src.sourceId)
      srcFrame.groups.push_back(g);

  if (srcFrame.groups.empty())
    return;

  m_sourceFrames.insert(src.sourceId, srcFrame);
  m_republishGate.notePublishedTemplate(src.sourceId);
  ensureStructurePublished(src.sourceId, m_sourceFrames[src.sourceId]);
}

/**
 * @brief Publishes the dashboard template frame for one stream source (spec 0051 T25): widget
 *        models build from this structure; live values then arrive only through the stream
 *        display path. Runs on the builder thread (marshaled by ConnectionManager).
 */
void DataModel::FrameBuilder::publishSourceTemplate(int sourceId)
{
  SS_ASSERT(sourceId >= 0, return);

  if (m_operationMode != SerialStudio::ProjectFile || m_frame.groups.empty())
    return;

  m_announcer.announceSource(sourceId);
}

/**
 * @brief SessionAnnouncerHost hook: publishes the whole project frame as its source's layout.
 */
void DataModel::FrameBuilder::announceProjectFrame()
{
  ensureStructurePublished(m_frame.sourceId, m_frame);
}

/**
 * @brief Announces every layout again after a live project re-sync, once the dashboard dropped its
 *        caches, so no source's widgets vanish until its next frame. Marshals itself onto the
 *        builder thread; what gets announced is the announcer's decision.
 */
void DataModel::FrameBuilder::republishSessionTemplates()
{
  if (QThread::currentThread() != thread()) {
    invokeOnBuilderThread([this] { republishSessionTemplates(); });
    return;
  }

  m_announcer.announceResync(m_lastConnectedState, m_operationMode);
}

/**
 * @brief Builds and publishes the QuickPlot audio structure for a stream-lane session (spec
 *        0051 T25): the text path no longer runs, so the frame is synthesized here once at
 *        connect from the channel count.
 */
void DataModel::FrameBuilder::publishQuickPlotAudioTemplate(int channels)
{
  SS_ASSERT(channels > 0, return);

  if (m_operationMode != SerialStudio::QuickPlot)
    return;

  QStringList channelValues;
  channelValues.reserve(channels);
  for (int i = 0; i < channels; ++i)
    channelValues.append(QStringLiteral("0"));

  invalidateFramePool();
  m_quickPlot.pinPositional(channels);
  m_quickPlot.buildAudio(channelValues);

  const auto& quickPlotFrame = m_quickPlot.frame();
  if (!quickPlotFrame.groups.empty())
    ensureStructurePublished(quickPlotFrame.sourceId, quickPlotFrame);
}

/**
 * @brief Writes a stream source's per-block latest values into the data-table store at block
 *        rate (spec 0051 R13). Queued from the stream workers, executes on the builder thread,
 *        so the store's single-writer invariant holds and change-driven versioning works
 *        unchanged; per-sample store writes never happen.
 */
void DataModel::FrameBuilder::ingestStreamValues(int sourceId,
                                                 const QList<QPair<int, double>>& values)
{
  SS_ASSERT(sourceId >= 0, return);
  SS_ASSERT_LOG(QThread::currentThread() == thread());

  if (!m_tableStore.isInitialized() || values.isEmpty())
    return;

  for (const auto& [uniqueId, value] : values) {
    m_tableStore.setDatasetRaw(uniqueId, value, QString(), true);
    m_tableStore.setDatasetFinal(uniqueId, value, QString(), true);
    m_streamDatasetIds.insert(uniqueId);
  }

  m_streamValuesDirty = true;
}

/**
 * @brief Publishes one dense-lane block through the same tail the frame lane uses (spec 0055 D8).
 *        Queued from the stream workers so the PIPELINE thread stays the single producer for
 *        every sink: routing dense blocks straight to the sinks from the GUI would give each
 *        sink's SPSC queue a second producer, which is what the two-sink split existed to avoid.
 */
void DataModel::FrameBuilder::ingestStreamBlock(const DataModel::DataBlockPtr& block)
{
  SS_ASSERT(block != nullptr, return);
  SS_ASSERT_LOG(QThread::currentThread() == thread());

  if (block->samples <= 0) [[unlikely]]
    return;

  m_publisher.publish(block);
}

/**
 * @brief Records which sources feed the stream lane, so the frame-lane republish paths skip
 *        their template frames (their live values are the Dashboard's stream-ingest copies).
 */
void DataModel::FrameBuilder::setStreamSourceIds(const QSet<int>& sourceIds)
{
  if (QThread::currentThread() != thread()) {
    invokeOnBuilderThread([this, sourceIds] { setStreamSourceIds(sourceIds); });
    return;
  }

  m_streamSourceIds = sourceIds;
  m_streamDatasetIds.clear();
}

/**
 * @brief Re-runs the frame-lane transforms after stream values land in the table store (spec
 *        0051 R13/AC11): without it a virtual dataset reading a stream slot only recomputes
 *        when a frame-lane source publishes, i.e. at the slowest source's rate. Runs on the UI
 *        refresh tick, gated on the dirty flag, so an all-frame-lane session pays nothing.
 */
void DataModel::FrameBuilder::refreshStreamDrivenFrames()
{
  if (!m_streamValuesDirty)
    return;

  m_streamValuesDirty = false;
  if (m_operationMode != SerialStudio::ProjectFile)
    return;

  (void)republishFrames(m_republishGate.dashboardLane());
}

/**
 * @brief Stages and flushes one republished frame as a single-sample block, so a synthetic
 *        refresh reaches the display within the tick that asked for it. An open block is flushed
 *        FIRST and unmasked: it holds real captured samples. Only a fully table-fed source
 *        reaches the sinks; one with parsed channels renders masked, already recorded (A11).
 */
bool DataModel::FrameBuilder::emitRepublishedFrame(const DataModel::Frame& frame,
                                                   int key,
                                                   Lane lane)
{
  const int sourceId = frame.sourceId;
  m_stager.flush(sourceId);

  const quint64 before    = m_stager.blockNumber(sourceId);
  const bool previousMask = m_maskSinks;
  m_maskSinks = m_maskSinks || !lane.feedsExports() || !BuilderSupport::frameIsTableFed(frame);

  m_stager.stage(sourceId, frame, DataModel::TimestampedFrame::SteadyClock::now());
  m_stager.flush(sourceId);

  m_maskSinks = previousMask;

  if (m_stager.blockNumber(sourceId) == before)
    return false;

  lane.notePublished(key);
  return true;
}

/**
 * @brief Re-runs every transform and republishes the live frames (dashboard lane: display only,
 *        export lane: every sink), each only on a change or first publish, so a synthetic tick
 *        never moves an unchanged source's plot clock. The combined frame stands in only for a
 *        single-source project: in a multi-source one it claims every layout as source 0's.
 */
bool DataModel::FrameBuilder::republishFrames(Lane lane)
{
  if (m_operationMode != SerialStudio::ProjectFile)
    return false;

  constexpr int combined_frame_key = -1;

  bool published  = false;
  bool any_source = false;
  for (auto& frame : m_sourceFrames) {
    if (frame.groups.empty() || frame.title.isEmpty())
      continue;

    // code-verify off
    // A stream source's channel values are drawn from the Dashboard's stream ingest, so its
    // frame is recomputed (virtual datasets read the store) but never published: publishing
    // would overwrite those widget copies and double-push its plot rings.
    // code-verify on
    if (!m_announcer.publishesOwnFrame(frame.sourceId)) {
      (void)reprocessDatasetValues(frame);
      continue;
    }

    any_source = true;
    published  = republishOneFrame(frame, frame.sourceId, lane) || published;
  }

  if (m_announcer.combinedFrameStandsIn(any_source))
    published = republishOneFrame(m_frame, combined_frame_key, lane) || published;

  return published;
}

/**
 * @brief Runs @p frame's transform pass and publishes it when this lane still owes @p key a
 *        publish. An export publish is what clears the sink-dirty mark: until one lands, the
 *        recording sinks are behind the values the dashboard already shows (spec 0064).
 */
bool DataModel::FrameBuilder::republishOneFrame(DataModel::Frame& frame, int key, Lane lane)
{
  const bool changed = reprocessDatasetValues(frame);
  if (changed)
    m_republishGate.noteChanged(key);

  if (!lane.needed(key, changed))
    return false;

  return emitRepublishedFrame(frame, key, lane);
}

/**
 * @brief Re-runs transforms from the last received values and republishes to the dashboard only,
 *        with no export fan-out, so a synthetic refresh never re-records frames that were already
 *        exported on arrival. Returns false when no frame structure is available to publish, and
 *        when a GUI caller queued the pass instead of waiting for it.
 */
bool DataModel::FrameBuilder::reprocessFrames()
{
  if (QThread::currentThread() != thread()) {
    if (qApp && QThread::currentThread() == qApp->thread()) {
      invokeOnBuilderThread([this] { (void)reprocessFrames(); });
      return false;
    }

    bool published = false;
    invokeOnBuilderThreadBlocking([this, &published] { published = reprocessFrames(); });
    return published;
  }

  return republishFrames(m_republishGate.dashboardLane());
}

/**
 * @brief Forces a render from the current table/dataset state even when the device is silent:
 *        seeds each source frame from the template, runs the transform-only pass and publishes
 *        as one block, so table-driven datasets render and feed the exports. A GUI
 *        caller queues the pass and reports false; waiting would park it behind the pipeline.
 */
bool DataModel::FrameBuilder::dashboardTick()
{
  if (QThread::currentThread() != thread()) {
    if (qApp && QThread::currentThread() == qApp->thread()) {
      invokeOnBuilderThread([this] { (void)dashboardTick(); });
      return false;
    }

    bool published = false;
    invokeOnBuilderThreadBlocking([this, &published] { published = dashboardTick(); });
    return published;
  }

  if (m_operationMode != SerialStudio::ProjectFile)
    return false;

  if (m_frame.groups.empty() || m_frame.title.isEmpty())
    return false;

  if (m_sourceFrames.isEmpty())
    for (const auto& g : m_frame.groups)
      (void)ensureSourceFrame(g.sourceId);

  return republishFrames(m_republishGate.exportLane());
}

/**
 * @brief GUI-side entry point of the data-table mirror (spec 0051 M5): the channel adopts the
 *        newest snapshot the builder thread published and reports whether the next publish still
 *        has to be requested. The request hop stays here because the marshal into the pipeline
 *        thread is the facade's to own.
 */
void DataModel::FrameBuilder::drainTableSnapshot()
{
  SS_ASSERT(qApp != nullptr, return);
  SS_ASSERT(QThread::currentThread() == qApp->thread(), return);

  if (m_tableChannel.drainForGui())
    invokeOnBuilderThread([this] { m_tableChannel.publish(); });
}

/**
 * @brief Table-API context for callers that reach the store through readTableView/writeTableStore,
 *        arming the GUI mirror on the way so an API handler serving a script gets a snapshot to
 *        read instead of a marshal that would park the GUI behind the pipeline.
 */
const DataModel::TableApiContext& DataModel::FrameBuilder::guiTableApiContext()
{
  m_tableChannel.noteGuiUser();
  return m_tableApi.context();
}

/**
 * @brief Publishes every open block and then announces the session edge to the recording sinks.
 *        Order is the contract (A2): the flush's SPSC enqueues happen-before the queued signal, so
 *        each sink's close() drains the samples staged while its file was open instead of finding
 *        the file gone and opening a second one for the tail. Edge rate only, never per frame.
 */
void DataModel::FrameBuilder::emitSessionBoundary()
{
  SS_ASSERT_LOG(QThread::currentThread() == thread());
  SS_ASSERT(!m_shuttingDown, return);

  m_stager.flushAll();

  Q_EMIT sessionBoundary(m_lastConnectedState, m_lastPausedState);
}

/**
 * @brief Announces a pause/resume edge as a session boundary, so a paused recording closes over the
 *        samples already parsed instead of losing the tick that straddled the pause. Reads the
 *        pipeline's paused mirror rather than ConnectionManager, which the GUI thread owns.
 */
void DataModel::FrameBuilder::onPausedChanged()
{
  if (m_shuttingDown) [[unlikely]]
    return;

  static auto& pipeline = IO::PipelineHost::instance();
  const bool nowPaused  = pipeline.paused();
  if (nowPaused == m_lastPausedState)
    return;

  m_lastPausedState = nowPaused;
  emitSessionBoundary();
}

/**
 * @brief Handles connection transitions: recompiles transforms, reloads parser, fires
 *        auto-actions. The latest-frame store clears on both edges so io.getLatestFrame can
 *        never serve a previous connection's frame. No-op after aboutToQuit: a connection
 *        signal fired during static destruction must not reload the parser or rebuild engines.
 */
void DataModel::FrameBuilder::onConnectedChanged()
{
  if (m_shuttingDown) [[unlikely]]
    return;

  static auto& pipeline = IO::PipelineHost::instance();
  SS_ASSERT(m_operationMode >= SerialStudio::ProjectFile
              && m_operationMode <= SerialStudio::QuickPlot,
            return);

  const bool nowConnected = pipeline.pipelineConnected();
  if (nowConnected == m_lastConnectedState)
    return;

  m_lastConnectedState = nowConnected;
  m_quickPlot.reset();
  m_filters.reset();

  emitSessionBoundary();

  invalidateFramePool();

  parseBudgetReset();
  m_shortFrameWatch.resetWatermarks();

  if (!nowConnected) {
    m_sourceFrames.clear();
    m_sourceFrameCounters.clear();
    m_republishGate.clear();
    m_streamDatasetIds.clear();
    m_streamValuesDirty = false;
    clearLatestFrames();
    destroyTransformEngines();
    m_tableStore.clear();
    return;
  }

  clearLatestFrames();

  Q_EMIT sessionStructureReady(m_operationMode == SerialStudio::ProjectFile ? m_frame
                                                                            : m_quickPlot.frame());

  if (m_operationMode != SerialStudio::ProjectFile)
    return;

  SS_ASSERT_LOG(!m_frame.title.isEmpty());
  initializeTableStore(true);
  compileTransforms();

  auto* writer        = &DataModel::requireDeviceWriter();
  const auto& actions = m_frame.actions;
  for (const auto& action : actions)
    if (action.autoExecuteOnConnect) {
      const int actionSource  = action.sourceId;
      const QByteArray txData = get_tx_bytes(action);
      QMetaObject::invokeMethod(
        qApp,
        [writer, actionSource, txData, title = action.title] {
          const qint64 written = writer->writeDataToDevice(actionSource, txData);
          if (written < 0) [[unlikely]]
            qWarning() << "[FrameBuilder] Auto-execute write failed for action:" << title;
        },
        Qt::QueuedConnection);
    }

  m_announcer.announceConnect();
}

//--------------------------------------------------------------------------------------------------
// Frame parsing
//--------------------------------------------------------------------------------------------------

/**
 * @brief Parses one project frame: the span fast lane first, then the decode-and-apply path for
 *        every logical frame the chunk carried. @p perSource selects the per-source frame and the
 *        per-source decoder override; source 0 without it is the single-source lane.
 */
void DataModel::FrameBuilder::parseProjectFrameFor(int sourceId,
                                                   bool perSource,
                                                   const IO::CapturedDataPtr& data)
{
  SS_ASSERT_HOTPATH(sourceId >= 0);
  SS_ASSERT_HOTPATH(data);
  SS_ASSERT_HOTPATH(!data->data.isEmpty());

  if (m_frame.groups.empty()) [[unlikely]]
    return;

  if (parseBudgetSkipFrame(sourceId)) [[unlikely]]
    return;

  const auto t0 = m_parseBudgetEnabled ? BudgetClock::now() : BudgetClock::time_point{};

  DataModel::Frame& laneFrame = perSource ? ensureSourceFrame(sourceId) : m_frame;
  int published               = trySpanLane(sourceId, perSource, laneFrame, data);
  if (published < 0)
    published = tryCellLane(sourceId, perSource, laneFrame, data);

  if (published >= 0) {
    m_parsedFrameCount += static_cast<quint64>(published);
    parseBudgetAccount(sourceId, t0);
    return;
  }

  QList<QStringList> multiChannels;
  if (!m_cellFallback.isEmpty())
    multiChannels = std::move(m_cellFallback);
  else
    decodeProjectChannels(sourceId, perSource, data, multiChannels);

  const auto step = BuilderSupport::capturedFrameStep(data);
  for (int i = 0; i < multiChannels.size(); ++i) {
    const auto& channels = multiChannels.at(i);
    if (channels.isEmpty()) [[unlikely]]
      continue;

    m_shortFrameWatch.note(sourceId, channels.size());
    DataModel::Frame& srcFrame = perSource ? ensureSourceFrame(sourceId) : m_frame;
    const auto frameTs         = data->timestamp + step * i;
    TransformFrameInfo info;
    info.sourceId = sourceId;

    if (!m_transforms.empty() || !m_filters.empty()) {
      info.frameNumber = ++m_sourceFrameCounters[sourceId];
      info.timestampMs =
        std::chrono::duration_cast<std::chrono::milliseconds>(frameTs.time_since_epoch()).count();
    }

    if (m_captureLatestFrame) [[unlikely]]
      captureLatestChannels(sourceId, channels);

    applyDatasetValues(srcFrame, channels, info);
    m_stager.stage(sourceId, srcFrame, frameTs);
    ++m_parsedFrameCount;
  }

  parseBudgetAccount(sourceId, t0);
}

/**
 * @brief Single-source lane: parses into the project frame itself.
 */
void DataModel::FrameBuilder::parseProjectFrame(const IO::CapturedDataPtr& data)
{
  parseProjectFrameFor(0, false, data);
}

/**
 * @brief Source-aware variant of parseProjectFrame.
 */
void DataModel::FrameBuilder::parseProjectFrame(int sourceId, const IO::CapturedDataPtr& data)
{
  parseProjectFrameFor(sourceId, true, data);
}

/**
 * @brief Replay ingestion fast lane (spec 0020): applies an already-split channel row from a
 *        file player -- no byte round-trip -- and publishes it stamped with the recorded
 *        timestamp. Dashboard and read-only API observers only; recording sinks never see
 *        replayed frames, so a replay can never re-record itself.
 */
void DataModel::FrameBuilder::replayChannels(
  int sourceId,
  const QStringList& channels,
  const DataModel::TimestampedFrame::SteadyTimePoint& timestamp)
{
  if (QThread::currentThread() != thread()) {
    QMetaObject::invokeMethod(
      this,
      [this, sourceId, &channels, &timestamp] { replayChannels(sourceId, channels, timestamp); },
      Qt::BlockingQueuedConnection);
    return;
  }

  SS_ASSERT_HOTPATH(sourceId >= 0);
  SS_ASSERT_HOTPATH(m_playerOpen);
  SS_ASSERT_HOTPATH(m_operationMode == SerialStudio::ProjectFile);

  if (channels.isEmpty() || m_frame.groups.empty()) [[unlikely]]
    return;

  DataModel::Frame& srcFrame = ensureSourceFrame(sourceId);
  if (srcFrame.groups.empty() || srcFrame.title.isEmpty()) [[unlikely]]
    return;

  TransformFrameInfo info;
  info.sourceId = sourceId;

  applyDatasetValues(srcFrame, channels, info);
  publishReplayValues(sourceId, srcFrame, timestamp);
  ++m_parsedFrameCount;
}

/**
 * @brief Span-cell replay lane (spec 0022): UTF-8 view cells from the CSV player's mapped rows
 *        go straight into the per-source frame with zero intermediate QString lists, then
 *        publish through the same pooled-slot replay fan-out as replayChannels.
 */
void DataModel::FrameBuilder::replayChannelSpans(
  int sourceId,
  const QByteArrayView* cells,
  qsizetype count,
  const DataModel::TimestampedFrame::SteadyTimePoint& timestamp)
{
  if (QThread::currentThread() != thread()) {
    // code-verify off
    // Plain BlockingQueued IS the documented design for the replay lanes (dataflow.md): engines
    // are torn down during replay so no apiCall cycle can exist, the borrowed span pointers must
    // stay alive, and the event-loop marshal wakes on the NEXT UI TICK -- measured 8.1 ms per
    // row against 4 us of publish work, i.e. the entire replay speed ceiling (spec 0064).
    // code-verify on
    QMetaObject::invokeMethod(
      this,
      [this, sourceId, cells, count, &timestamp] {
        replayChannelSpans(sourceId, cells, count, timestamp);
      },
      Qt::BlockingQueuedConnection);
    return;
  }

  SS_ASSERT_HOTPATH(sourceId >= 0);
  SS_ASSERT_HOTPATH(cells != nullptr || count == 0);
  SS_ASSERT_HOTPATH(m_playerOpen);
  SS_ASSERT_HOTPATH(m_operationMode == SerialStudio::ProjectFile);

  if (count <= 0 || m_frame.groups.empty()) [[unlikely]]
    return;

  DataModel::Frame& srcFrame = ensureSourceFrame(sourceId);
  if (srcFrame.groups.empty() || srcFrame.title.isEmpty()) [[unlikely]]
    return;

  const auto* columns = m_replay.columnsFor(sourceId);

  TransformFrameInfo info;
  info.sourceId = sourceId;

  const bool armedWatchdog = beginDatasetPass(info);
  for (auto& group : srcFrame.groups) {
    SS_NO_UNROLL
    for (auto& dataset : group.datasets)
      m_replay.applySpanValue(dataset, cells, count, columns);
  }

  endDatasetPass(armedWatchdog);

  publishReplayValues(sourceId, srcFrame, timestamp);
  ++m_parsedFrameCount;
}

/**
 * @brief Typed-cell replay lane (spec 0022): native doubles and borrowed text pointers from the
 *        MDF4 player's columnar caches, published through the same pooled-slot replay fan-out
 *        as replayChannels.
 */
void DataModel::FrameBuilder::replayChannelsTyped(
  int sourceId,
  const ReplayCell* cells,
  qsizetype count,
  const DataModel::TimestampedFrame::SteadyTimePoint& timestamp)
{
  if (QThread::currentThread() != thread()) {
    QMetaObject::invokeMethod(
      this,
      [this, sourceId, cells, count, &timestamp] {
        replayChannelsTyped(sourceId, cells, count, timestamp);
      },
      Qt::BlockingQueuedConnection);
    return;
  }

  SS_ASSERT_HOTPATH(sourceId >= 0);
  SS_ASSERT_HOTPATH(cells != nullptr || count == 0);
  SS_ASSERT_HOTPATH(m_playerOpen);
  SS_ASSERT_HOTPATH(m_operationMode == SerialStudio::ProjectFile);

  if (count <= 0 || m_frame.groups.empty()) [[unlikely]]
    return;

  DataModel::Frame& srcFrame = ensureSourceFrame(sourceId);
  if (srcFrame.groups.empty() || srcFrame.title.isEmpty()) [[unlikely]]
    return;

  const auto* columns = m_replay.columnsFor(sourceId);

  TransformFrameInfo info;
  info.sourceId = sourceId;

  const bool armedWatchdog = beginDatasetPass(info);
  for (auto& group : srcFrame.groups) {
    SS_NO_UNROLL
    for (auto& dataset : group.datasets)
      m_replay.applyTypedValue(dataset, cells, count, columns);
  }

  endDatasetPass(armedWatchdog);

  publishReplayValues(sourceId, srcFrame, timestamp);
  ++m_parsedFrameCount;
}

/**
 * @brief Native span fast lane: parses byte views directly into the claimed pool slot; @p frame
 *        stays a structural template. Returns frames published, or -1 to use the QList path.
 */
int DataModel::FrameBuilder::trySpanLane(int sourceId,
                                         bool applyPerSourceOverride,
                                         DataModel::Frame& frame,
                                         const IO::CapturedDataPtr& data)
{
  SS_ASSERT_HOTPATH(sourceId >= 0);
  SS_ASSERT_HOTPATH(data);

  if (m_playerOpen) [[unlikely]]
    return -1;

  if (frame.groups.empty()) [[unlikely]]
    return -1;

  if (resolveDecoderMethod(sourceId, applyPerSourceOverride) != SerialStudio::PlainText)
    return -1;

  static auto& parser = DataModel::FrameParser::instance();
  const qsizetype tokens =
    parser.parseSpansUtf8(data->data, sourceId, m_spanScratch.data(), kMaxSpanFields);
  if (tokens < 0)
    return -1;

  if (tokens == 0)
    return 0;

  m_shortFrameWatch.note(sourceId, tokens);
  if (m_captureLatestFrame) [[unlikely]]
    captureLatestChannelSpans(sourceId, m_spanScratch.data(), tokens);

  TransformFrameInfo info;
  info.sourceId = sourceId;

  if (!m_transforms.empty() || !m_filters.empty()) [[unlikely]] {
    info.frameNumber = ++m_sourceFrameCounters[sourceId];
    info.timestampMs =
      std::chrono::duration_cast<std::chrono::milliseconds>(data->timestamp.time_since_epoch())
        .count();
  }

  const size_t idx = claimPoolSlot(sourceId);
  if (idx == kInvalidSlotIdx) [[unlikely]] {
    notePoolExhausted();
    auto heap                 = std::make_shared<TimestampedFrame>(frame, data->timestamp);
    heap->structureGeneration = m_framePoolGeneration;
    applyDatasetValuesSpans(heap->data, m_spanScratch.data(), tokens, info);
    m_stager.stage(sourceId, heap->data, data->timestamp);
    return 1;
  }

  const auto& slotOwner = m_framePool[idx];
  auto* slotRaw         = slotOwner.get();

  (void)preparePooledSlot(slotRaw, frame);
  applyDatasetValuesSpans(slotRaw->flat.data(),
                          static_cast<qsizetype>(slotRaw->flat.size()),
                          m_spanScratch.data(),
                          tokens,
                          info);

  slotRaw->frame.timestamp           = data->timestamp;
  slotRaw->frame.structureGeneration = m_framePoolGeneration;
  m_stager.stage(sourceId, slotRaw->frame.data, data->timestamp);
  return 1;
}

/**
 * @brief Cell lane (spec 0086): the script engine's typed rows, staged one frame per row through
 * the span writer with a numeric hint, so a number the script produced is never formatted and
 *        re-parsed. -1 hands off to the list path; a mixed-shape result leaves that path's rows in
 *        m_cellFallback so the script does not run again.
 */
int DataModel::FrameBuilder::tryCellLane(int sourceId,
                                         bool applyPerSourceOverride,
                                         DataModel::Frame& frame,
                                         const IO::CapturedDataPtr& data)
{
  SS_ASSERT_HOTPATH(sourceId >= 0);
  SS_ASSERT_HOTPATH(data);

  m_cellFallback.clear();
  if (m_playerOpen) [[unlikely]]
    return -1;

  if (frame.groups.empty()) [[unlikely]]
    return -1;

  if (resolveDecoderMethod(sourceId, applyPerSourceOverride) != SerialStudio::PlainText)
    return -1;

  static auto& parser = DataModel::FrameParser::instance();
  if (!parser.parseCellsUtf8(data->data, sourceId, m_cellRows, m_cellFallback))
    return -1;

  const auto step      = BuilderSupport::capturedFrameStep(data);
  const qsizetype rows = m_cellRows.rowCount();
  int published        = 0;
  for (qsizetype row = 0; row < rows; ++row) {
    qsizetype count                    = 0;
    const DataModel::ScriptCell* cells = m_cellRows.rowCells(row, count);
    if (count <= 0) [[unlikely]]
      continue;

    m_shortFrameWatch.note(sourceId, count);
    const auto frameTs = data->timestamp + step * row;
    TransformFrameInfo info;
    info.sourceId = sourceId;
    if (!m_transforms.empty() || !m_filters.empty()) [[unlikely]] {
      info.frameNumber = ++m_sourceFrameCounters[sourceId];
      info.timestampMs =
        std::chrono::duration_cast<std::chrono::milliseconds>(frameTs.time_since_epoch()).count();
    }

    if (m_captureLatestFrame) [[unlikely]]
      captureLatestCells(sourceId, cells, count);

    applyDatasetValuesCells(frame, cells, count, info);
    m_stager.stage(sourceId, frame, frameTs);
    ++published;
  }

  return published;
}

/**
 * @brief Feeds the latest-frame capture from a cell row through the span-lane path, so
 *        io.getLatestFrame sees the same channel tokens either lane produces.
 */
void DataModel::FrameBuilder::captureLatestCells(int sourceId,
                                                 const DataModel::ScriptCell* cells,
                                                 qsizetype count)
{
  SS_ASSERT(cells != nullptr, return);
  SS_ASSERT(m_captureLatestFrame, return);

  const qsizetype n = std::min(count, kMaxSpanFields);
  for (qsizetype i = 0; i < n; ++i)
    m_spanScratch[static_cast<std::size_t>(i)] = m_cellRows.view(cells[i]);

  captureLatestChannelSpans(sourceId, m_spanScratch.data(), n);
}

//--------------------------------------------------------------------------------------------------
// Parser-load budget guard
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns true when the fair-share governor thins this frame; counts the skip. Sources at
 *        N=1 (the steady state) pass with a lookup and a compare.
 */
bool DataModel::FrameBuilder::parseBudgetSkipFrame(int sourceId)
{
  if (!m_parseBudgetEnabled) [[unlikely]]
    return false;

  if (!m_parseBudget.skipFrame(sourceId)) [[likely]]
    return false;

  ++m_skippedFrameCount;
  return true;
}

/**
 * @brief Charges the governor with this frame's parse time; logs once when thinning engages
 *        (the live numbers are pulled by the 1 Hz diagnostics, never pushed from here).
 */
void DataModel::FrameBuilder::parseBudgetAccount(int sourceId, BudgetClock::time_point startedAt)
{
  if (!m_parseBudgetEnabled) [[unlikely]]
    return;

  if (m_parseBudget.account(sourceId, startedAt, BudgetClock::now())) [[unlikely]]
    noteParseBudgetThinning(sourceId);
}

/**
 * @brief One-shot console note when thinning first engages, with the offender's snapshot row.
 */
SS_COLD void DataModel::FrameBuilder::noteParseBudgetThinning(int sourceId)
{
  const auto loads = m_parseBudget.snapshot();
  for (const auto& load : loads)
    if (load.sourceId == sourceId)
      qWarning() << "[FrameBuilder] Parse load over fair share for source" << sourceId << "(duty"
                 << load.duty << ") -- keeping every" << load.decimateN
                 << "th frame until load recovers.";
}

/**
 * @brief Clears the parser-budget state -- called when the active project changes.
 */
void DataModel::FrameBuilder::parseBudgetReset() noexcept
{
  m_parseBudget.reset();
}

/**
 * @brief Returns whether any source is currently decimated (polled by the dashboard indicator).
 */
bool DataModel::FrameBuilder::parseBudgetThinning() const noexcept
{
  return m_parseBudget.thinning();
}

/**
 * @brief Snapshots every tracked source's parse load for the 1 Hz diagnostics pull (cold path).
 *        The budget's hash rehashes on first sight of a source, so the GUI reads the mirror the
 *        builder publishes on its own 1 Hz tick and other threads marshal: a GUI marshal spins a
 *        nested loop, which macOS runs re-entrantly and which swallows window resize steps.
 */
std::vector<DataModel::FrameBuilder::ParseLoad> DataModel::FrameBuilder::parseLoadSnapshot()
{
  if (QThread::currentThread() != thread()) {
    if (qApp && QThread::currentThread() == qApp->thread())
      return m_latestTap.guiParseLoads();

    std::vector<ParseLoad> loads;
    invokeOnBuilderThreadBlocking([this, &loads] { loads = m_parseBudget.snapshot(); });
    return loads;
  }

  return m_parseBudget.snapshot();
}

/**
 * @brief Value copy of the latest captured frame for cross-thread consumers (API handlers): the
 *        internal hash rehashes per frame on the builder thread, so pointers must not escape.
 *        A negative @p sourceId selects the newest source; an empty snapshot has sequence 0.
 */
DataModel::FrameBuilder::LatestFrameInfo DataModel::FrameBuilder::latestFrameSnapshot(int sourceId)
{
  if (QThread::currentThread() == thread()) {
    const auto* info = latestFrame(sourceId);
    return info ? *info : LatestFrameInfo();
  }

  if (qApp && QThread::currentThread() == qApp->thread())
    return m_latestTap.guiLatestFrame(sourceId);

  LatestFrameInfo copy;
  invokeOnBuilderThreadBlocking([this, sourceId, &copy] {
    const auto* info = latestFrame(sourceId);
    if (info)
      copy = *info;
  });

  return copy;
}

/**
 * @brief GUI-side entry point of the latest-frame mirror: the tap adopts the newest published
 *        copy and reports whether the next publish still has to be requested. The request hop
 *        stays here because the marshal into the pipeline thread is the facade's to own.
 */
void DataModel::FrameBuilder::drainLatestFrameSnapshot()
{
  SS_ASSERT(qApp != nullptr, return);
  SS_ASSERT(QThread::currentThread() == qApp->thread(), return);

  if (m_latestTap.drainForGui())
    invokeOnBuilderThread([this] { m_latestTap.publish(); });
}

/**
 * @brief Resolves the decoder method from the builder-local project snapshot (m_frame.sources +
 *        the cached project default), never the live ProjectModel: this runs per frame on the
 *        pipeline thread while the GUI may be editing the project (spec 0051 M3).
 */
SerialStudio::DecoderMethod DataModel::FrameBuilder::resolveDecoderMethod(
  int sourceId, bool applyPerSourceOverride) const
{
  if (!applyPerSourceOverride)
    return m_projectDecoderMethod;

  for (const auto& src : m_frame.sources)
    if (src.sourceId == sourceId)
      return static_cast<SerialStudio::DecoderMethod>(src.decoderMethod);

  return m_projectDecoderMethod;
}

/**
 * @brief Refreshes the builder-local source snapshot after a live per-source edit (decoder,
 *        framing): snapshots on the GUI thread, applies on the builder thread.
 */
void DataModel::FrameBuilder::refreshProjectSourceSnapshot()
{
  if (QThread::currentThread() != thread()) {
    invokeOnBuilderThreadBlocking([this] { refreshProjectSourceSnapshot(); });
    return;
  }

  std::vector<DataModel::Source> sources;
  auto decoder = SerialStudio::PlainText;
  IO::PipelineHost::runOnGuiThreadBlocking([&] {
    static auto& pm = DataModel::ProjectModel::instance();
    sources         = pm.sources();
    decoder         = pm.decoderMethod();
  });

  m_frame.sources        = std::move(sources);
  m_projectDecoderMethod = decoder;
}

/**
 * @brief Decodes raw captured bytes into one or more channel-string frames.
 */
void DataModel::FrameBuilder::decodeProjectChannels(int sourceId,
                                                    bool applyPerSourceOverride,
                                                    const IO::CapturedDataPtr& data,
                                                    QList<QStringList>& outChannels)
{
  if (m_playerOpen) [[unlikely]] {
    DataModel::splitReplayChannels(data->data, outChannels);
    return;
  }

  static auto& parser = DataModel::FrameParser::instance();
  decodeAndParseFrame(data->data,
                      resolveDecoderMethod(sourceId, applyPerSourceOverride),
                      parser,
                      sourceId,
                      outChannels);
}

/**
 * @brief Returns (and lazily creates) the per-source frame seeded from the project template.
 */
DataModel::Frame& DataModel::FrameBuilder::ensureSourceFrame(int sourceId)
{
  auto it = m_sourceFrames.find(sourceId);
  if (it != m_sourceFrames.end()) [[likely]]
    return it.value();

  DataModel::Frame newFrame;
  newFrame.sourceId                   = sourceId;
  newFrame.title                      = m_frame.title;
  newFrame.actions                    = m_frame.actions;
  newFrame.containsCommercialFeatures = m_frame.containsCommercialFeatures;
  for (const auto& g : m_frame.groups)
    if (g.sourceId == sourceId)
      newFrame.groups.push_back(g);

  it = m_sourceFrames.insert(sourceId, std::move(newFrame));
  return it.value();
}

/**
 * @brief Steps the filter of a dataset whose change-driven transform was skipped and publishes
 *        the value it moved to, or a filter stops partway to a value that stands still and the
 *        transforms that read this dataset keep the old one. Returns true when it moved. A
 *        reprocess pass skips a channel-fed dataset, whose frame copy can hold an old value.
 */
bool DataModel::FrameBuilder::repeatSkippedFilter(Dataset& dataset,
                                                  qint64 timestampMs,
                                                  bool reprocess)
{
  SS_ASSERT_HOTPATH(timestampMs >= 0);
  SS_ASSERT_HOTPATH(dataset.uniqueId >= 0);

  if (dataset.filterSlot < 0 || !dataset.isNumeric || (reprocess && !dataset.virtual_))
    return false;

  const double previous = dataset.numericValue;
  if (reprocess)
    m_filters.repeatReprocessed(dataset, timestampMs);
  else
    m_filters.repeat(dataset, timestampMs);

  if (auto* expr = m_dispatch.exprEngine()) [[unlikely]]
    expr->exprSlots->publish(dataset.uniqueId, dataset.numericValue);

  if (m_captureDatasetValues)
    m_tableStore.setDatasetFinal(dataset.uniqueId, dataset.numericValue, dataset.value, true);

  return dataset.numericValue != previous;
}

/**
 * @brief Updates a single dataset from its channel and any registered transform.
 */
void DataModel::FrameBuilder::applyDatasetValue(Dataset& dataset,
                                                const QString* channelData,
                                                int channelCount,
                                                const TransformFrameInfo& info,
                                                const std::unordered_map<int, int>* replayColumns,
                                                bool finalValueReplay)
{
  DatasetDeps* dep = nullptr;
  if (m_changeDriven && dataset.virtual_ && !dataset.transformCode.isEmpty() && !finalValueReplay) {
    dep = &m_datasetDeps[dataset.uniqueId];
    if (!dep->readSlots.empty() && !m_tableStore.changedSince(dep->readSlots, dep->lastRunClock)) {
      if (dataset.filterSlot >= 0) [[unlikely]]
        (void)repeatSkippedFilter(dataset, info.timestampMs, false);

      return;
    }
  }

  if (replayColumns) [[unlikely]] {
    const auto it = replayColumns->find(dataset.uniqueId);
    const int col = (it != replayColumns->end()) ? it->second : -1;
    if (col >= 0 && col < channelCount) {
      dataset.value        = channelData[col];
      dataset.numericValue = SerialStudio::toDouble(dataset.value, &dataset.isNumeric);
    } else {
      dataset.numericValue = 0.0;
      dataset.value.clear();
      dataset.isNumeric = true;
    }
  } else if (dataset.virtual_) {
    dataset.numericValue = 0.0;
    dataset.value.clear();
    dataset.isNumeric = true;
  } else {
    const int idx = dataset.index;
    if (idx <= 0 || idx > channelCount) [[unlikely]]
      return;

    dataset.value        = channelData[idx - 1];
    dataset.numericValue = SerialStudio::toDouble(dataset.value, &dataset.isNumeric);
  }

  DataModel::mirror_raw_value(dataset);

  if (m_captureDatasetValues)
    m_tableStore.setDatasetRaw(
      dataset.uniqueId, dataset.numericValue, dataset.value, dataset.isNumeric);

  decode_dataset_in_place(dataset, finalValueReplay ? DecodeStage::Skip : DecodeStage::Parsed);

  if (!dataset.transformCode.isEmpty() && !finalValueReplay) [[unlikely]] {
    const auto input = dataset.isNumeric ? QVariant(dataset.numericValue) : QVariant(dataset.value);
    if (dep)
      m_tableStore.setReadCaptureTarget(&dep->readSlots);

    const auto result = m_dispatch.apply(dataset.transformLanguage, dataset.uniqueId, input, info);

    if (dep) {
      m_tableStore.setReadCaptureTarget(nullptr);
      dep->lastRunClock = m_tableStore.writeClock();
      dep->hasRun       = true;
    }

    if (result.typeId() == QMetaType::Double) {
      dataset.numericValue = SerialStudio::toDouble(result);
      dataset.value        = QString::number(dataset.numericValue, 'g', 15);
      dataset.isNumeric    = true;
    } else {
      dataset.value     = result.toString();
      dataset.isNumeric = false;
    }

    decode_dataset_in_place(dataset, DecodeStage::Computed);
  }

  if (dataset.filterSlot >= 0 && !finalValueReplay) [[unlikely]]
    m_filters.filter(dataset, info.timestampMs);

  if (!dataset.isNumeric)
    dataset.numericValue = (dataset.wgtMax > dataset.wgtMin) ? dataset.wgtMin : 0.0;

  if (auto* expr = m_dispatch.exprEngine()) [[unlikely]]
    expr->exprSlots->publish(dataset.uniqueId, dataset.numericValue);

  if (m_captureDatasetValues)
    m_tableStore.setDatasetFinal(
      dataset.uniqueId, dataset.numericValue, dataset.value, dataset.isNumeric);
}

/**
 * @brief Span-lane dataset writer: resolves the dataset's token and hands it to the shared
 *        token writer with no numeric hint (the token is parsed).
 */
SS_HOT void DataModel::FrameBuilder::applyDatasetValueSpan(Dataset& dataset,
                                                           const QByteArrayView* spans,
                                                           qsizetype count,
                                                           const TransformFrameInfo& info)
{
  SS_ASSERT_HOTPATH(spans != nullptr);
  SS_ASSUME(count > 0);

  if (dataset.virtual_) {
    applyDatasetToken(dataset, nullptr, nullptr, info);
    return;
  }

  const int idx = dataset.index;
  if (idx <= 0 || idx > count) [[unlikely]]
    return;

  // code-verify off
  // Restates the guard above; never assume idx range before the bounds check on a parsed frame.
  SS_ASSUME(idx >= 1 && idx <= count);
  // code-verify on

  const QByteArrayView token = spans[idx - 1];
  applyDatasetToken(dataset, &token, nullptr, info);
}

/**
 * @brief Cell-lane dataset writer (spec 0086): same resolution as the span writer, plus the
 *        script's own number as the hint when the cell carried one.
 */
SS_HOT void DataModel::FrameBuilder::applyDatasetValueCell(Dataset& dataset,
                                                           const DataModel::ScriptCell* cells,
                                                           qsizetype count,
                                                           const TransformFrameInfo& info)
{
  SS_ASSERT_HOTPATH(cells != nullptr);
  SS_ASSUME(count > 0);

  if (dataset.virtual_) {
    applyDatasetToken(dataset, nullptr, nullptr, info);
    return;
  }

  const int idx = dataset.index;
  if (idx <= 0 || idx > count) [[unlikely]]
    return;

  const DataModel::ScriptCell& cell = cells[idx - 1];
  const QByteArrayView token        = m_cellRows.view(cell);
  const double* number = cell.kind == DataModel::CellKind::Number ? &cell.number : nullptr;
  applyDatasetToken(dataset, &token, number, info);
}

/**
 * @brief The ONE per-dataset value tail both fast lanes share: value in place, numeric value from
 *        the hint or the token, raw mirror, capture, transform, filter, clamp, expression publish.
 *        A null token is a computed dataset (no parsed input).
 */
SS_HOT void DataModel::FrameBuilder::applyDatasetToken(Dataset& dataset,
                                                       const QByteArrayView* token,
                                                       const double* number,
                                                       const TransformFrameInfo& info)
{
  DatasetDeps* dep = nullptr;
  if (m_changeDriven && dataset.virtual_ && !dataset.transformCode.isEmpty()) {
    dep = &m_datasetDeps[dataset.uniqueId];
    if (!dep->readSlots.empty() && !m_tableStore.changedSince(dep->readSlots, dep->lastRunClock)) {
      if (dataset.filterSlot >= 0) [[unlikely]]
        (void)repeatSkippedFilter(dataset, info.timestampMs, false);

      return;
    }
  }

  if (!token) {
    dataset.numericValue = 0.0;
    dataset.value.clear();
    dataset.isNumeric = true;
  } else {
    DataModel::assign_utf8_in_place(dataset.value, *token);
    if (number) {
      dataset.numericValue = *number;
      dataset.isNumeric    = true;
    } else
      dataset.numericValue = SerialStudio::toDouble(*token, &dataset.isNumeric);
  }

  DataModel::mirror_raw_value(dataset);

  std::pair<int, int> table_slots{-1, -1};
  if (m_captureDatasetValues) {
    table_slots = m_tableStore.datasetSlots(dataset.uniqueId);
    m_tableStore.setDatasetRawAt(
      table_slots.first, dataset.numericValue, dataset.value, dataset.isNumeric);
  }

  decode_dataset_in_place(dataset, DecodeStage::Parsed);

  if (!dataset.transformCode.isEmpty()) [[unlikely]] {
    const auto input = dataset.isNumeric ? QVariant(dataset.numericValue) : QVariant(dataset.value);
    if (dep)
      m_tableStore.setReadCaptureTarget(&dep->readSlots);

    const auto result = m_dispatch.apply(dataset.transformLanguage, dataset.uniqueId, input, info);

    if (dep) {
      m_tableStore.setReadCaptureTarget(nullptr);
      dep->lastRunClock = m_tableStore.writeClock();
      dep->hasRun       = true;
    }

    if (result.typeId() == QMetaType::Double) {
      dataset.numericValue = SerialStudio::toDouble(result);
      dataset.value        = QString::number(dataset.numericValue, 'g', 15);
      dataset.isNumeric    = true;
    } else {
      dataset.value     = result.toString();
      dataset.isNumeric = false;
    }

    decode_dataset_in_place(dataset, DecodeStage::Computed);
  }

  if (dataset.filterSlot >= 0) [[unlikely]]
    m_filters.filter(dataset, info.timestampMs);

  if (!dataset.isNumeric)
    dataset.numericValue = (dataset.wgtMax > dataset.wgtMin) ? dataset.wgtMin : 0.0;

  if (auto* expr = m_dispatch.exprEngine()) [[unlikely]]
    expr->exprSlots->publish(dataset.uniqueId, dataset.numericValue);

  if (m_captureDatasetValues)
    m_tableStore.setDatasetFinalAt(
      table_slots.second, dataset.numericValue, dataset.value, dataset.isNumeric);
}

/**
 * @brief Shared per-frame scaffolding (capture flag, engine cache, watchdog arm, storage pin);
 *        returns true when the JS watchdog was armed (forwarded to endDatasetPass).
 */
bool DataModel::FrameBuilder::beginDatasetPass(const TransformFrameInfo& info)
{
  static auto& parser = DataModel::FrameParser::instance();
  const int epoch     = parser.engineEpoch();
  if (m_captureFlagsDirty || epoch != m_seenEngineEpoch) [[unlikely]] {
    m_seenEngineEpoch = epoch;
    refreshDatasetCaptureFlag();
  }

  if (info.sourceId != m_dispatch.cachedSourceId()) [[unlikely]]
    m_dispatch.select(info.sourceId);

  auto* jsEngine           = m_dispatch.jsEngine();
  const bool armJsWatchdog = (jsEngine != nullptr) && (jsEngine->jsWatchdog != nullptr);
  SS_ASSERT_HOTPATH(jsEngine == nullptr || jsEngine->jsWatchdog);

  if (armJsWatchdog) [[unlikely]] {
    m_dispatch.clearJsTimedOut();
    jsEngine->jsWatchdog->arm();
  }

  ++m_compileGuard;
  return armJsWatchdog;
}

/**
 * @brief Releases the dataset-pass scaffolding: unpins engine storage, disarms the watchdog and
 *        drains any project mutation a transform queued while hot pointers were live.
 */
void DataModel::FrameBuilder::endDatasetPass(bool armedJsWatchdog)
{
  SS_ASSERT_HOTPATH(m_compileGuard > 0);

  --m_compileGuard;

  if (armedJsWatchdog) [[unlikely]] {
    m_dispatch.jsEngine()->jsWatchdog->disarm();
    if (m_dispatch.jsTimedOut()) {
      static auto& nc = NotificationCenter::instance();
      nc.postWarning(
        QStringLiteral("FrameBuilder"),
        tr("JavaScript transform exceeded budget"),
        tr("A dataset transform took longer than %1 ms, so the rest of this frame shows raw "
           "values. Simplify the transform so it keeps up.")
          .arg(kTransformWatchdogMs));
    }
  }

  if (m_compileGuard == 0 && m_compilePending) [[unlikely]] {
    m_compilePending = false;
    QMetaObject::invokeMethod(this, [this] { compileTransforms(); }, Qt::QueuedConnection);
  }
}

/**
 * @brief Recomputes whether per-dataset values must be mirrored into the table store: only
 *        scripts (transforms, Lua parsers, externally-injected engines) can read them back,
 *        and none of them run while a final-value player replays -- capture stays off then.
 *        Expression transforms (spec 0060) read their own SlotTable, never the store.
 */
void DataModel::FrameBuilder::refreshDatasetCaptureFlag()
{
  m_captureDatasetValues = BuilderFlagAudit::deriveCaptureDatasetValues(*this);
  m_changeDriven         = BuilderFlagAudit::deriveChangeDriven();
  m_datasetDeps.clear();
  m_captureFlagsDirty = false;
}

/**
 * @brief Transform-only dataset pass for reprocessFrames(): re-applies transforms from the
 *        retained raw value so virtual datasets pick up the store without a device frame. It
 *        honors the live lanes' change-driven skips, so a stateful transform never runs twice on
 *        one input, but a skipped dataset's filter still steps: a table-fed project has no other
 *        lane. Returns true on any change.
 */
bool DataModel::FrameBuilder::reprocessDatasetValues(DataModel::Frame& frame)
{
  SS_ASSERT(m_operationMode == SerialStudio::ProjectFile, return false);
  SS_ASSERT(!frame.groups.empty(), return false);

  TransformFrameInfo info;
  info.sourceId    = frame.sourceId;
  info.timestampMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                       std::chrono::steady_clock::now().time_since_epoch())
                       .count();
  if (!m_transforms.empty())
    info.frameNumber = ++m_sourceFrameCounters[frame.sourceId];

  const bool armedWatchdog = beginDatasetPass(info);

  bool changed = false;
  for (auto& group : frame.groups) {
    for (auto& dataset : group.datasets) {
      if (dataset.transformCode.isEmpty())
        continue;

      // code-verify off
      // A channel-bound stream dataset already ran its transform on the stream worker; running
      // it again here would double-apply it to a value that is already post-transform.
      // code-verify on
      if (m_streamDatasetIds.contains(dataset.uniqueId))
        continue;

      DatasetDeps* dep = m_changeDriven ? &m_datasetDeps[dataset.uniqueId] : nullptr;
      if (dep && !dep->readSlots.empty()
          && !m_tableStore.changedSince(dep->readSlots, dep->lastRunClock)) {
        changed = repeatSkippedFilter(dataset, info.timestampMs, true) || changed;
        continue;
      }

      if (dep && !dataset.virtual_ && dep->hasRun && dep->readSlots.empty())
        continue;

      QVariant input(0.0);
      if (!dataset.virtual_) {
        bool numeric     = false;
        const double raw = SerialStudio::toDouble(dataset.rawValue, &numeric);
        input =
          numeric ? QVariant(DataModel::decode_value(dataset, raw)) : QVariant(dataset.rawValue);
      }

      const double prev_numeric  = dataset.numericValue;
      const bool prev_is_numeric = dataset.isNumeric;
      const QString prev_value   = dataset.value;

      if (dep)
        m_tableStore.setReadCaptureTarget(&dep->readSlots);

      const auto result =
        m_dispatch.apply(dataset.transformLanguage, dataset.uniqueId, input, info);

      if (dep) {
        m_tableStore.setReadCaptureTarget(nullptr);
        dep->lastRunClock = m_tableStore.writeClock();
        dep->hasRun       = true;
      }

      if (result.typeId() == QMetaType::Double) {
        dataset.numericValue = SerialStudio::toDouble(result);
        dataset.value        = QString::number(dataset.numericValue, 'g', 15);
        dataset.isNumeric    = true;
      } else {
        dataset.value     = result.toString();
        dataset.isNumeric = false;
      }

      decode_dataset_in_place(dataset, DecodeStage::Computed);
      if (dataset.filterSlot >= 0) [[unlikely]]
        m_filters.refilter(dataset, info.timestampMs);

      if (!dataset.isNumeric)
        dataset.numericValue = (dataset.wgtMax > dataset.wgtMin) ? dataset.wgtMin : 0.0;

      if (auto* expr = m_dispatch.exprEngine()) [[unlikely]]
        expr->exprSlots->publish(dataset.uniqueId, dataset.numericValue);

      changed = changed || dataset.isNumeric != prev_is_numeric
             || dataset.numericValue != prev_numeric || dataset.value != prev_value;

      if (m_captureDatasetValues)
        m_tableStore.setDatasetFinal(
          dataset.uniqueId, dataset.numericValue, dataset.value, dataset.isNumeric);
    }
  }

  endDatasetPass(armedWatchdog);
  return changed;
}

/**
 * @brief Writes channel values + transforms into every dataset of @p frame.
 */
void DataModel::FrameBuilder::applyDatasetValues(DataModel::Frame& frame,
                                                 const QStringList& channels,
                                                 const TransformFrameInfo& info)
{
  const auto* channelData = channels.data();
  const int channelCount  = channels.size();

  const bool finalValueReplay                       = m_playerOpen;
  const std::unordered_map<int, int>* replayColumns = nullptr;
  if (finalValueReplay) [[unlikely]]
    replayColumns = m_replay.columnsFor(info.sourceId);

  const bool armedWatchdog = beginDatasetPass(info);

  for (auto& group : frame.groups) {
    SS_NO_UNROLL
    for (auto& dataset : group.datasets)
      applyDatasetValue(dataset, channelData, channelCount, info, replayColumns, finalValueReplay);
  }

  endDatasetPass(armedWatchdog);
}

/**
 * @brief Span twin of applyDatasetValues: writes tokenized byte views into every dataset.
 */
void DataModel::FrameBuilder::applyDatasetValuesSpans(DataModel::Frame& frame,
                                                      const QByteArrayView* spans,
                                                      qsizetype count,
                                                      const TransformFrameInfo& info)
{
  SS_ASSERT_HOTPATH(spans != nullptr);
  SS_ASSERT_HOTPATH(count > 0);

  const bool armedWatchdog = beginDatasetPass(info);

  for (auto& group : frame.groups) {
    SS_NO_UNROLL
    for (auto& dataset : group.datasets)
      applyDatasetValueSpan(dataset, spans, count, info);
  }

  endDatasetPass(armedWatchdog);
}

/**
 * @brief Flat-table span apply: the slot's pre-resolved dataset pointers make the walk
 *        pointer-only, with no per-frame group/dataset container traversal.
 */
SS_HOT void DataModel::FrameBuilder::applyDatasetValuesSpans(
  DataModel::Dataset* const* SS_RESTRICT datasets,
  qsizetype datasetCount,
  const QByteArrayView* SS_RESTRICT spans,
  qsizetype count,
  const TransformFrameInfo& info)
{
  SS_ASSERT_HOTPATH(datasets != nullptr);
  SS_ASSERT_HOTPATH(spans != nullptr);

  const bool armedWatchdog = beginDatasetPass(info);

  SS_NO_UNROLL
  for (qsizetype i = 0; i < datasetCount; ++i)
    applyDatasetValueSpan(*datasets[i], spans, count, info);

  endDatasetPass(armedWatchdog);
}

/**
 * @brief Cell-lane dataset pass (spec 0086): the span pass with typed cells as the value source.
 */
SS_HOT void DataModel::FrameBuilder::applyDatasetValuesCells(DataModel::Frame& frame,
                                                             const DataModel::ScriptCell* cells,
                                                             qsizetype count,
                                                             const TransformFrameInfo& info)
{
  SS_ASSERT_HOTPATH(cells != nullptr);
  SS_ASSERT_HOTPATH(count > 0);

  const bool armedWatchdog = beginDatasetPass(info);
  for (auto& group : frame.groups) {
    SS_NO_UNROLL
    for (auto& dataset : group.datasets)
      applyDatasetValueCell(dataset, cells, count, info);
  }

  endDatasetPass(armedWatchdog);
}

/**
 * @brief Parses one Quick Plot line (spec 0106): the builder detects the format once per connect
 *        and classifies every line; text lines and header candidates stage nothing, a changed
 *        channel set rebuilds the structure first, and an accepted line's values are staged with
 *        the driver's timestamp. Replay rows take the pinned positional adapter.
 */
void DataModel::FrameBuilder::parseQuickPlotFrame(const IO::CapturedDataPtr& data)
{
  SS_ASSERT_HOTPATH(data);
  SS_ASSERT_HOTPATH(!data->data.isEmpty());
  SS_ASSERT_HOTPATH(m_operationMode == SerialStudio::QuickPlot);

  if (m_quickPlot.binary()) [[unlikely]] {
    if (m_quickPlot.applyPacked(data->data))
      m_stager.stage(m_quickPlot.frame().sourceId, m_quickPlot.frame(), data->timestamp);

    return;
  }

  const QByteArrayView line(data->data);
  if (!m_playerOpen && DataModel::isDeclarationLine(line)) [[unlikely]] {
    declareQuickPlot(line, data->timestamp);
    return;
  }

  const auto outcome =
    m_playerOpen ? m_quickPlot.observeReplayRow(line) : m_quickPlot.observe(line);

  if (m_captureLatestFrame) [[unlikely]] {
    const QByteArrayView* spans = nullptr;
    const qsizetype count       = std::min(m_quickPlot.tokenSpans(spans), kMaxSpanFields);
    if (count > 0)
      captureLatestChannelSpans(0, spans, count);
  }

  if (outcome == QuickPlotLineOutcome::Text || outcome == QuickPlotLineOutcome::Header)
    return;

  if (outcome == QuickPlotLineOutcome::Rebuild) [[unlikely]] {
    invalidateFramePool();
    m_quickPlot.build();
  }

  auto& quickPlotFrame = m_quickPlot.frame();
  if (quickPlotFrame.groups.empty()) [[unlikely]]
    return;

  m_quickPlot.applyFields();
  m_stager.stage(quickPlotFrame.sourceId, quickPlotFrame, data->timestamp);
}

/**
 * @brief Offers one declaration line (spec 0111 R2/R4) from the line lane or, in a binary session,
 *        from the GUI watch; a Rebuild re-derives the structure through the one pool invalidation.
 */
void DataModel::FrameBuilder::declareQuickPlot(QByteArrayView line,
                                               const DataModel::DeclarationState::TimePoint& ts)
{
  SS_ASSERT_HOTPATH(m_operationMode == SerialStudio::QuickPlot);
  SS_ASSERT_HOTPATH(!m_playerOpen);
  if (m_quickPlot.declare(line, ts) != DataModel::DeclarationOutcome::Rebuild)
    return;

  invalidateFramePool();
  m_quickPlot.build();
  ensureStructurePublished(m_quickPlot.frame().sourceId, m_quickPlot.frame());
}

/**
 * @brief Re-declaration inside a binary session (spec 0111 R14): the reader frames on the binary
 *        delimiters, so the GUI watch reads the line from the raw bytes and posts it here, at
 *        declaration rate and fire-and-forget, never as a blocking hop into the pipeline.
 */
void DataModel::FrameBuilder::submitDeclarationLine(
  const QByteArray& line, const DataModel::DeclarationState::TimePoint& timestamp)
{
  if (QThread::currentThread() != thread()) {
    invokeOnBuilderThread([this, line, timestamp] { submitDeclarationLine(line, timestamp); });
    return;
  }

  if (m_operationMode == SerialStudio::QuickPlot && !m_playerOpen
      && DataModel::isDeclarationLine(line))
    declareQuickPlot(line, timestamp);
}

//--------------------------------------------------------------------------------------------------
// Hotpath data publishing functions
//--------------------------------------------------------------------------------------------------

/**
 * @brief Publishes an already-decoded replay block with the recording sinks masked, announcing
 *        the source's structure first exactly like a live source's first block: a dense-only
 *        replay has no frame-lane traffic to publish the layout, and without a snapshot the
 *        dashboard never builds a widget (R11).
 */
void DataModel::FrameBuilder::replayBlock(const DataModel::DataBlockPtr& block)
{
  if (QThread::currentThread() != thread()) {
    invokeOnBuilderThread([this, block] { replayBlock(block); });
    return;
  }

  SS_ASSERT(block != nullptr, return);

  if (block->samples <= 0)
    return;

  if (!structureIsCurrent(block->sourceId) && m_operationMode == SerialStudio::ProjectFile
      && !m_frame.groups.empty()) {
    const DataModel::Frame& srcFrame = ensureSourceFrame(block->sourceId);
    if (!srcFrame.groups.empty())
      ensureStructurePublished(block->sourceId, srcFrame);
  }

  const bool previousMask = m_maskSinks;
  m_maskSinks             = true;

  m_publisher.publish(block);

  m_maskSinks = previousMask;
}

/**
 * @brief Replay publish: stages one recorded row and flushes it immediately with the recording
 *        sinks masked, so a replayed session reaches the dashboard and the read-only observers but
 *        can never re-record itself into a new file or session.
 */
void DataModel::FrameBuilder::publishReplayValues(
  int sourceId, const DataModel::Frame& src, const DataModel::TimestampedFrame::SteadyTimePoint& ts)
{
  SS_ASSERT_HOTPATH(m_playerOpen);

  const bool previousMask = m_maskSinks;
  m_maskSinks             = true;

  // code-verify off
  // No per-row flush: replay batches to the same cap/epoch rules as the live lane. Per-row
  // single-sample blocks overflowed the 32-slot dashboard ring ~35x at replay rate (measured
  // 67k blocks/s vs ~1.9k/s drained), and the random survivors were almost never the sparse
  // sources' -- CAN gauges froze while audio moved. The mask rides on the block, so the display
  // tick's flushOpenBlocks() publishing this batch later cannot leak it into a recording sink.
  // code-verify on
  m_stager.stage(sourceId, src, ts);

  m_maskSinks = previousMask;
}

//--------------------------------------------------------------------------------------------------
// Per-dataset value transforms
//--------------------------------------------------------------------------------------------------

/**
 * @brief Reconciles transform engines with playback state: compileTransforms() keeps engines
 *        down while a player is open (replay never runs a transform, and a live engine arms
 *        the watchdog + dataset mirroring per frame), and the pass guard defers teardown
 *        when a script opens a player synchronously via apiCall mid-pass.
 */
void DataModel::FrameBuilder::rebuildTransformsForPlayback()
{
  if (m_operationMode != SerialStudio::ProjectFile || m_frame.title.isEmpty())
    return;

  if (m_compileGuard > 0) [[unlikely]] {
    m_compilePending = true;
    return;
  }

  initializeTableStore(false);
  compileTransforms();
}

/**
 * @brief Installs the per-source uniqueId->column map a file player uses for final-value replay.
 */
void DataModel::FrameBuilder::setReplayColumnMap(
  std::unordered_map<int, std::unordered_map<int, int>> map)
{
  if (QThread::currentThread() != thread()) {
    invokeOnBuilderThreadBlocking([this, &map] { m_replay.setColumnMap(std::move(map)); });
    return;
  }

  m_replay.setColumnMap(std::move(map));
}

/**
 * @brief Rebuilds every per-dataset transform engine. Defers while a frame is in flight (the
 * engine map holds the cached hot pointers); keeps engines down while a player is open or the
 * table store is uninitialized (the compile resolves table handles against it, and whoever
 * re-initializes it recompiles); no-ops after aboutToQuit (a QJSEngine rebuild is then a qFatal).
 */
void DataModel::FrameBuilder::compileTransforms()
{
  if (m_shuttingDown) [[unlikely]]
    return;

  if (m_compileGuard > 0) [[unlikely]] {
    m_compilePending = true;
    return;
  }

  destroyTransformEngines();
  SS_ASSERT_LOG(m_transforms.empty());

  if (m_playerOpen || !m_tableStore.isInitialized())
    return;

  m_transforms.compile();
}

/**
 * @brief Runs one GC pass over every per-source transform engine, then drops the interned-key
 *        lookup cache: it is keyed by raw Lua string addresses with no reference held, so a GC
 *        that frees a run-time-built register name lets its address be reused and a stale entry
 *        would resolve to the wrong slot (spec 0099 f4). Pipeline thread; the clear is 1 Hz.
 */
void DataModel::FrameBuilder::collectTransformEngineGarbage()
{
  m_transforms.collectGarbage();
  m_tableStore.clearLookupCache();
}

/**
 * @brief Drops the per-frame engine pointers, then destroys the engines themselves. The cached
 *        pointers are cleared FIRST: they alias entries of the map the compiler is about to
 *        erase, and the capture flag is re-derived because the engine set is an input to it.
 */
void DataModel::FrameBuilder::destroyTransformEngines()
{
  m_dispatch.reset();
  m_captureFlagsDirty = true;

  m_tableStore.clearLookupCache();
  m_transforms.destroy();

  SS_ASSERT_LOG(m_transforms.empty());
}

/**
 * @brief Destroys every transform engine on the thread that built them. A lua_State and a
 *        QJSEngine belong to their creating thread: a QJSEngine's collector is driven both
 *        synchronously and by posted events, so one surviving a thread move is swept from two
 *        threads at once and double-frees the identifier table.
 */
void DataModel::FrameBuilder::releaseTransformEngines()
{
  destroyTransformEngines();
}

/**
 * @brief Rebuilds the transform engines on the current thread, restoring what
 *        releaseTransformEngines() dropped ahead of a thread move.
 */
void DataModel::FrameBuilder::rebuildTransformEngines()
{
  compileTransforms();
}

//--------------------------------------------------------------------------------------------------
// Data table store initialization and transform API injection
//--------------------------------------------------------------------------------------------------

/**
 * @brief Initializes the DataTableStore from the project model and current frame, then reloads
 *        the frame parsers when asked (the connect edge) or when the rebuild moved the handle
 *        generation under a live session: a parser keeps the handles it resolved, and a re-sync
 *        that stales them silently kills every board it was writing (BADAQ, 2026-10-13). An
 *        unchanged layout keeps the generation, so a routine re-sync touches no engine.
 */
void DataModel::FrameBuilder::initializeTableStore(bool reloadParsers)
{
  const int generation = m_tableStore.generation();
  m_tableApi.initializeStore(m_frame);
  m_captureFlagsDirty = true;
  if (!reloadParsers && !(m_lastConnectedState && m_tableStore.generation() != generation))
    return;

  static auto& parser = DataModel::FrameParser::instance();
  parser.readCode();
}

/**
 * @brief Re-initializes the DataTableStore from the project model's in-flight edits. Preview and
 *        editor paths call this; while a connection or player session is live it is a no-op, since
 *        a rebuild would stale script handles and reset live values just to serve a preview.
 *        Definition edits reach a live runtime through the epoch-apply and autosave rebuilds.
 */
void DataModel::FrameBuilder::refreshTableStoreFromProjectModel()
{
  if (QThread::currentThread() != thread()) {
    invokeOnBuilderThreadBlocking([this] { refreshTableStoreFromProjectModel(); });
    return;
  }

  static auto& pipeline = IO::PipelineHost::instance();

  const bool session_live = pipeline.pipelineConnected() || m_playerOpen;
  if (m_tableStore.isInitialized() && session_live)
    return;

  m_tableApi.refreshStoreFromProject();
  m_captureFlagsDirty = true;
}

/**
 * @brief Counts one more external capture user (spec 0086), posted rather than awaited: a blocking
 *        marshal is skipped when the caller's loop is unwound (a stream worker stopped mid-inject),
 *        losing the arm and putting its release on zero. Arms the GUI mirror too, for a user with
 *        no engine of its own (the control script reads through the API snapshot).
 */
void DataModel::FrameBuilder::acquireTableApiUser()
{
  invokeOnBuilderThread([this] {
    ++m_externalTableUsers;
    m_captureFlagsDirty = true;
  });

  m_tableChannel.noteGuiUser();
}

/**
 * @brief Injects the Lua table API into @p L and counts the engine as a capture user.
 */
void DataModel::FrameBuilder::injectTableApiLua(lua_State* L)
{
  SS_ASSERT(L, return);
  acquireTableApiUser();
  m_tableApi.installLua(L);
}

/**
 * @brief Names-only twin of injectTableApiJS for an engine that compiles a script but never runs
 *        one that reads a table (spec 0079): no marshal, nothing armed. Out of line so the lean
 *        unit tiers can stub it beside the injectors.
 */
void DataModel::FrameBuilder::installTableApiNames(QJSEngine* js)
{
  SS_ASSERT(js, return);
  m_tableApi.installJs(js);
}

/**
 * @brief Names-only twin of injectTableApiLua: the closures are installed, nothing is armed.
 */
void DataModel::FrameBuilder::installTableApiNamesLua(lua_State* L)
{
  SS_ASSERT(L, return);
  m_tableApi.installLua(L);
}

/**
 * @brief Installs the __ss table-API bridge (the SDK prelude exposes the friendly globals) and
 *        counts the engine as a capture user.
 */
void DataModel::FrameBuilder::injectTableApiJS(QJSEngine* js)
{
  SS_ASSERT(js, return);
  acquireTableApiUser();
  m_tableApi.installJs(js);
}

/**
 * @brief Counterpart of acquireTableApiUser (spec 0086): drops the external-user count so capture
 *        stops once nothing can read the table. Posted like the arm: the callers are destructors
 *        and a stream worker mid-quit, and builder FIFO keeps every release after its arm.
 */
void DataModel::FrameBuilder::releaseTableApiUser()
{
  invokeOnBuilderThread([this] {
    SS_ASSERT(m_externalTableUsers > 0, return);
    --m_externalTableUsers;
    m_captureFlagsDirty = true;
  });
}
