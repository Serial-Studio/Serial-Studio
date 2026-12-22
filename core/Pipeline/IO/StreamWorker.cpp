/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru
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

#include "IO/StreamWorker.h"

// clang-format off
extern "C" {
#include <lauxlib.h>
#include <lua.h>
#include <luajit.h>
#include <lualib.h>
}
// clang-format on

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <QDebug>
#include <QJsonObject>
#include <QList>
#include <QScopedValueRollback>
#include <QScopeGuard>

#include "Core/DSPSimd.h"
#include "Core/HotpathOptimization.h"
#include "Core/SerialStudio.h"
#include "Core/SSAssert.h"
#include "DataModel/Filters/FilterRegistry.h"
#include "DataModel/FrameBuilder.h"
#include "DataModel/FrameBuilder/TransformCompiler.h"
#include "DataModel/FrameBuilder/TransformSupport.h"
#include "DataModel/Scripting/ChecksumApi.h"
#include "DataModel/Scripting/LuaCompat.h"
#include "DataModel/Scripting/LuaCompatJIT.h"
#include "DataModel/Scripting/LuaMemoryBudget.h"
#include "DataModel/Scripting/TableApiScan.h"
#include "Platform/AppPlatform.h"

//--------------------------------------------------------------------------------------------------
// Lua sandbox helpers
//--------------------------------------------------------------------------------------------------

/**
 * @brief Opens the safe Lua libraries for stream transforms and strips the load/dump escape
 *        hatches; ffi and jit are never opened in either mode (sandbox escape, spec 0051).
 */
static void openSafeStreamLibs(lua_State* L)
{
  static const luaL_Reg kSafeLibs[] = {
    {    "_G",   luaopen_base},
    { "table",  luaopen_table},
    {"string", luaopen_string},
    {  "math",   luaopen_math},
    {   "bit",    luaopen_bit},
    { nullptr,        nullptr}
  };

  for (const luaL_Reg* lib = kSafeLibs; lib->func; ++lib) {
    luaL_requiref(L, lib->name, lib->func, 1);
    lua_pop(L, 1);
  }

  for (const char* name : {"dofile", "loadfile", "load"}) {
    lua_pushnil(L);
    lua_setglobal(L, name);
  }

  lua_getglobal(L, "string");
  if (lua_istable(L, -1)) {
    lua_pushnil(L);
    lua_setfield(L, -2, "dump");
  }
  lua_pop(L, 1);
}

//--------------------------------------------------------------------------------------------------
// StreamProcessor: construction & engine lifecycle
//--------------------------------------------------------------------------------------------------

/**
 * @brief Constructs the worker-affine processor: per-channel state, reused float64 scratch, FFT
 *        rings and built-in filters (spec 0133) sized from the configuration. Script engines
 *        compile later on the worker thread (compileEngines), never here.
 */
IO::StreamProcessor::StreamProcessor(const StreamConfig& config,
                                     std::atomic<bool>* paused,
                                     DataModel::FrameBuilder* frameBuilder)
  : m_config(config)
  , m_paused(paused)
  , m_frameBuilder(frameBuilder)
  , m_lua(nullptr)
  , m_js(nullptr)
  , m_jsWatchdog(nullptr)
  , m_luaDeadline(QDeadlineTimer::Forever)
  , m_luaBudget()
  , m_inBlock(false)
  , m_teardownPending(false)
  , m_jsTimedOut(false)
  , m_luaTableArmed(false)
  , m_jsTableArmed(false)
  , m_observedChannels(0)
  , m_samplesProcessed(0)
  , m_blocksProcessed(0)
  , m_transformErrors(0)
  , m_transformTimeouts(0)
  , m_filterFailures(0)
  , m_lostBlocks(0)
  , m_stopRequested(false)
  , m_exprSlots()
  , m_hasExpressions(false)
  , m_held()
  , m_heldHead(0)
  , m_heldCount(0)
{
  SS_ASSERT_LOG(!m_config.datasets.empty());

  m_channels.reserve(m_config.datasets.size());
  for (const auto& dataset : m_config.datasets) {
    ChannelState state;
    state.config = dataset;
    if (dataset.fft && dataset.fftSamples > 0)
      state.fftRing.resize(static_cast<std::size_t>(dataset.fftSamples), 0.0);

    const QString filter = dataset.filter.trimmed();
    QString filterError;
    if (!filter.isEmpty())
      state.filter = DataModel::makeFilterChannel(
        filter, QJsonObject::fromVariantMap(dataset.filterParams), filterError);

    if (!filter.isEmpty() && !state.filter)
      qWarning().noquote() << "[StreamWorker] Dataset" << dataset.uniqueId
                           << "runs unfiltered:" << filterError;

    m_channels.push_back(std::move(state));
  }

  const std::size_t pool_slots = blockPoolSlotsFor(m_config);
  m_updatePool.reserve(pool_slots);
  for (std::size_t i = 0; i < pool_slots; ++i)
    m_updatePool.push_back(std::make_shared<DataModel::DataBlock>());
}

/**
 * @brief Pool slots for @p config (spec 0139): as many as the per-source budget pays for at a
 *        slot's full column and FFT storage, never below the floor and never above the cap. Only
 *        the empty shells are built up front; a slot's storage is bound on its first claim.
 */
std::size_t IO::StreamProcessor::blockPoolSlotsFor(const StreamConfig& config) noexcept
{
  static_assert(kBlockPoolFloor <= kBlockPoolSlots);

  std::size_t slotBytes = 0;
  for (const auto& dataset : config.datasets) {
    slotBytes += static_cast<std::size_t>(kStreamBlockSampleCap) * sizeof(double);
    if (dataset.fft && dataset.fftSamples > 0)
      slotBytes += static_cast<std::size_t>(dataset.fftSamples) * sizeof(double);
  }

  if (slotBytes == 0)
    return kBlockPoolFloor;

  return std::clamp(kBlockPoolBudgetBytes / slotBytes, kBlockPoolFloor, kBlockPoolSlots);
}

/**
 * @brief Destroys the processor; engines are expected to be gone already (teardownEngines runs
 *        queued before the thread quits), but a defensive teardown keeps leak-free shutdown on
 *        paths that never compiled.
 */
IO::StreamProcessor::~StreamProcessor()
{
  teardownEngines();
}

/**
 * @brief Lua LUA_MASKCOUNT hook aborting a runaway Safe-mode transform when the deadline expires.
 */
void IO::StreamProcessor::luaWatchdogHook(lua_State* L, lua_Debug* ar)
{
  Q_UNUSED(ar)

  lua_getfield(L, LUA_REGISTRYINDEX, "__ss_stream__");
  auto* self = static_cast<StreamProcessor*>(lua_touserdata(L, -1));
  lua_pop(L, 1);

  if (!self) [[unlikely]]
    return;

  DataModel::LuaMemoryBudget::check(L);
  if (self->m_luaDeadline.hasExpired()) [[unlikely]]
    luaL_error(L, "stream transform timed out after %d ms", kWatchdogMs);
}

/**
 * @brief Creates the sandboxed Lua state on the worker thread with the project's Safe/Fast mode
 *        applied: Safe = interpreter + count hook + memory budget, Fast = JIT + no hook (one mode,
 *        spec 0051 R20).
 *        The shared data-table closures are injected for parity with frame-lane transforms; from
 *        this thread they route through the readTableView/writeTableStore marshal (spec 0051 M5).
 */
void IO::StreamProcessor::setupLuaState()
{
  lua_State* L = luaL_newstate();
  if (!L) [[unlikely]]
    return;

  lua_atpanic(L, [](lua_State* state) -> int {
    const char* msg = lua_tostring(state, -1);
    qWarning() << "[StreamWorker] Lua panic:" << (msg ? msg : "<unknown>");
    throw std::runtime_error(msg ? msg : "stream lua panic");
  });

  const auto bootstrap = [](lua_State* state) -> int {
    auto* self = static_cast<StreamProcessor*>(lua_touserdata(state, 1));
    openSafeStreamLibs(state);
    DataModel::installLuaCompat(state);
    DataModel::ChecksumApi::installLua(state);
    lua_pushlightuserdata(state, self);
    lua_setfield(state, LUA_REGISTRYINDEX, "__ss_stream__");
    return 0;
  };

  lua_pushcfunction(L, bootstrap);
  lua_pushlightuserdata(L, this);
  if (lua_pcall(L, 1, 0, 0) != LUA_OK) [[unlikely]] {
    qWarning() << "[StreamWorker] Lua bootstrap failed:" << lua_tostring(L, -1);
    lua_close(L);
    return;
  }

  if (m_frameBuilder && transformsReferenceTableApi(SerialStudio::Lua)) {
    m_frameBuilder->injectTableApiLua(L);
    m_luaTableArmed = true;
  } else if (m_frameBuilder)
    m_frameBuilder->installTableApiNamesLua(L);

  if (m_config.luaFastMode) {
    luaJIT_setmode(L, 0, LUAJIT_MODE_ENGINE | LUAJIT_MODE_ON);
  } else {
    luaJIT_setmode(L, 0, LUAJIT_MODE_ENGINE | LUAJIT_MODE_OFF);
    lua_sethook(L, &StreamProcessor::luaWatchdogHook, LUA_MASKCOUNT, kHookInstrCount);
    m_luaBudget.install(L);
  }

  QString libraryError;
  m_luaDeadline.setRemainingTime(kWatchdogMs);
  try {
    if (!DataModel::loadLuaLibraryChunk(L, m_config.transformLibrary, libraryError))
      qWarning() << "[StreamWorker] Shared Lua library failed:" << libraryError;
  } catch (const std::exception& e) {
    qWarning() << "[StreamWorker] Shared Lua library panic:" << e.what();
    lua_settop(L, 0);
  }

  m_luaDeadline = QDeadlineTimer(QDeadlineTimer::Forever);
  m_lua         = L;
}

/**
 * @brief Creates the worker-owned QJSEngine plus its watchdog: a QTimer on this thread could never
 *        fire while a script runs, so the interrupt is delivered off-thread exactly as on the frame
 *        lane (A1). The __ss table-API bridge and the friendly globals mirror the SDK prelude.
 */
void IO::StreamProcessor::setupJsEngine()
{
  m_js = new QJSEngine();
  m_jsWatchdog =
    std::make_unique<DataModel::JsWatchdog>(m_js, kWatchdogMs, QStringLiteral("stream transform"));

  DataModel::ChecksumApi::installJS(m_js);
  installJsChecksumPrelude();
  if (m_frameBuilder)
    installJsTablePrelude();

  if (m_config.transformLibraryJs.trimmed().isEmpty())
    return;

  m_jsWatchdog->arm();
  const auto result = m_js->evaluate(m_config.transformLibraryJs, QStringLiteral("library.js"));
  m_jsWatchdog->disarm();
  if (m_js->isInterrupted()) {
    m_js->setInterrupted(false);
    qWarning() << "[StreamWorker] Shared JavaScript library timed out";
  } else if (result.isError()) {
    qWarning() << "[StreamWorker] Shared JavaScript library failed:"
               << result.property(QStringLiteral("message")).toString();
  }
}

/**
 * @brief Defines the checksum globals over the __ss_ck bridge, mirroring the SDK prelude block.
 */
void IO::StreamProcessor::installJsChecksumPrelude()
{
  SS_ASSERT(m_js != nullptr, return);

  static const QString kChecksumPrelude =
    QStringLiteral("if (typeof __ss_ck !== 'undefined') {"
                   " checksum = function(a, d) { return __ss_ck.checksum(a, d); };"
                   " checksumHex = function(a, d) { return __ss_ck.checksumHex(a, d); };"
                   " checksumAlgorithms = function() { return __ss_ck.checksumAlgorithms(); };"
                   "}");
  (void)m_js->evaluate(kChecksumPrelude);
}

/**
 * @brief Binds the __ss table-API bridge and the friendly globals that mirror the SDK prelude.
 */
void IO::StreamProcessor::installJsTablePrelude()
{
  SS_ASSERT(m_frameBuilder != nullptr, return);
  if (transformsReferenceTableApi(SerialStudio::JavaScript)) {
    m_frameBuilder->injectTableApiJS(m_js);
    m_jsTableArmed = true;
  } else
    m_frameBuilder->installTableApiNames(m_js);

  static const QString kTablePrelude =
    QStringLiteral("if (typeof __ss !== 'undefined') {"
                   " tableGet = function(t, r) { return __ss.tableGet(t, r); };"
                   " tableSet = function(t, r, v) { __ss.tableSet(t, r, v); };"
                   " tableHandle = function(t, r) { return __ss.tableHandle(t, r); };"
                   " tableHandleMany = function(t, regs) { return __ss.tableHandleMany(t, regs); };"
                   " tableGetH = function(h) { return __ss.tableGetH(h); };"
                   " tableSetH = function(h, v) { __ss.tableSetH(h, v); };"
                   " datasetGetRaw = function(u) { return __ss.datasetGetRaw(u); };"
                   " datasetGetFinal = function(u) { return __ss.datasetGetFinal(u); };"
                   " if (__ss.mqttPublish)"
                   "  mqttPublish = function(t, p, q, r) { return __ss.mqttPublish(t, p, q, r); };"
                   "}");
  (void)m_js->evaluate(kTablePrelude);
}

/**
 * @brief Compiles every configured transform on the worker thread, resolving both forms per
 *        dataset: transform_block(samples, info) preferred, transform(value) fallback (R9).
 */
void IO::StreamProcessor::compileEngines()
{
  m_hasExpressions = false;
  for (auto& state : m_channels) {
    if (state.config.transformCode.isEmpty())
      continue;

    const int language = state.config.transformLanguage;
    if (language == SerialStudio::Lua)
      compileLuaEntry(state);

    if (language == SerialStudio::JavaScript)
      compileJsEntry(state);

    if (language == SerialStudio::Expression)
      compileExprEntry(state);
  }
}

/**
 * @brief Compiles one dataset's expression transform (spec 0060) against this source's channel
 *        names; a compile error counts once and leaves the channel raw.
 */
void IO::StreamProcessor::compileExprEntry(ChannelState& state)
{
  const DataModel::Expression::NameResolver resolver = [this](QStringView name) -> int {
    for (const auto& channel : m_config.datasets)
      if (!channel.alias.isEmpty() && QStringView(channel.alias) == name)
        return m_exprSlots.slotFor(channel.uniqueId);

    bool ok               = false;
    const int resolved_id = name.toInt(&ok);
    if (ok)
      for (const auto& channel : m_config.datasets)
        if (channel.uniqueId == resolved_id)
          return m_exprSlots.slotFor(channel.uniqueId);

    return -1;
  };

  QString error;
  state.expr.reset();
  state.exprValid =
    DataModel::Expression::compile(state.config.transformCode, resolver, state.expr.program, error);
  if (!state.exprValid) {
    ++m_transformErrors;
    qWarning() << "[StreamProcessor] expression transform rejected for dataset"
               << state.config.uniqueId << ":" << error;
    return;
  }

  m_hasExpressions = true;
}

/**
 * @brief Compiles one dataset's Lua transform chunk into an isolated environment and refs both
 *        forms (transform_block preferred, transform fallback).
 */
void IO::StreamProcessor::compileLuaEntry(ChannelState& state)
{
  if (!m_lua)
    setupLuaState();

  if (!m_lua) [[unlikely]]
    return;

  lua_State* L          = m_lua;
  const QByteArray utf8 = state.config.transformCode.toUtf8();
  const QByteArray name = QByteArray("=stream[") + QByteArray::number(state.config.uniqueId) + "]";
  lua_newtable(L);
  lua_createtable(L, 0, 1);
  lua_pushglobaltable(L);
  lua_setfield(L, -2, "__index");
  lua_setmetatable(L, -2);
  DataModel::pushTransformParams(L, state.config.transformParams);
  lua_setfield(L, -2, "params");

  if (luaL_loadbufferx(L, utf8.constData(), utf8.size(), name.constData(), "t") != LUA_OK) {
    qWarning() << "[StreamWorker] transform compile error for dataset" << state.config.uniqueId
               << ":" << lua_tostring(L, -1);
    lua_pop(L, 2);
    return;
  }

  lua_pushvalue(L, -2);
  luacompatSetChunkEnv(L);
  if (lua_pcall(L, 0, 0, 0) != LUA_OK) {
    qWarning() << "[StreamWorker] transform runtime error for dataset" << state.config.uniqueId
               << ":" << lua_tostring(L, -1);
    lua_pop(L, 2);
    return;
  }

  lua_getfield(L, -1, "transform_block");
  if (lua_isfunction(L, -1))
    state.luaBlockRef = luaL_ref(L, LUA_REGISTRYINDEX);
  else
    lua_pop(L, 1);

  lua_getfield(L, -1, "transform");
  if (lua_isfunction(L, -1))
    state.luaRef = luaL_ref(L, LUA_REGISTRYINDEX);
  else
    lua_pop(L, 1);

  lua_pop(L, 1);
}

/**
 * @brief Compiles one dataset's JS transform via an IIFE wrapper resolving both forms.
 */
void IO::StreamProcessor::compileJsEntry(ChannelState& state)
{
  if (!m_js)
    setupJsEngine();

  const QString wrapped =
    QStringLiteral("(function(params) {%1\n"
                   ";return { block: (typeof transform_block === 'function') ? "
                   "transform_block : null, sample: (typeof transform === 'function') ? "
                   "transform : null };\n"
                   "})(%2);")
      .arg(state.config.transformCode,
           DataModel::transformParamsJson(state.config.transformParams));

  auto evalResult = m_js->evaluate(wrapped);
  if (evalResult.isError()) {
    qWarning() << "[StreamWorker] JS transform compile error for dataset" << state.config.uniqueId
               << ":" << evalResult.property(QStringLiteral("message")).toString();
    return;
  }

  state.jsBlockFn    = evalResult.property(QStringLiteral("block"));
  state.jsFn         = evalResult.property(QStringLiteral("sample"));
  state.jsBlockValid = state.jsBlockFn.isCallable();
  state.jsValid      = state.jsFn.isCallable();
}

/**
 * @brief Destroys the script engines on their owning worker thread. Defers while a block is in
 *        flight: a transform's table-API read spins a nested loop here, so tearing the engine
 *        down mid-call would crash (spec 0099 f3); the onSampleBlock guard reruns it on unwind.
 *        Held blocks go first, so none is processed after its engines (spec 0139).
 */
void IO::StreamProcessor::teardownEngines()
{
  if (m_inBlock) [[unlikely]] {
    m_teardownPending = true;
    return;
  }

  clearHeldBlocks();

  for (auto& state : m_channels) {
    if (m_lua) {
      if (state.luaRef >= 0)
        luaL_unref(m_lua, LUA_REGISTRYINDEX, state.luaRef);

      if (state.luaBlockRef >= 0)
        luaL_unref(m_lua, LUA_REGISTRYINDEX, state.luaBlockRef);
    }

    state.luaRef       = -1;
    state.luaBlockRef  = -1;
    state.jsValid      = false;
    state.jsBlockValid = false;
    state.jsFn         = QJSValue();
    state.jsBlockFn    = QJSValue();
  }

  if (m_lua) {
    DataModel::LuaMemoryBudget::closeState(m_lua);
    m_lua = nullptr;
  }

  m_jsWatchdog.reset();

  delete m_js;
  m_js = nullptr;

  if (m_luaTableArmed && m_frameBuilder)
    m_frameBuilder->releaseTableApiUser();

  if (m_jsTableArmed && m_frameBuilder)
    m_frameBuilder->releaseTableApiUser();

  m_luaTableArmed = false;
  m_jsTableArmed  = false;
}

/**
 * @brief Whether any transform of @p language, or that language's shared library, names a
 *        table-API helper (spec 0086): only then does this worker arm per-dataset capture.
 */
bool IO::StreamProcessor::transformsReferenceTableApi(int language) const
{
  const QString& library =
    language == SerialStudio::Lua ? m_config.transformLibrary : m_config.transformLibraryJs;
  if (DataModel::TableApiScan::referencesTableApi(library))
    return true;

  for (const auto& dataset : m_config.datasets)
    if (dataset.transformLanguage == language
        && DataModel::TableApiScan::referencesTableApi(dataset.transformCode))
      return true;

  return false;
}

//--------------------------------------------------------------------------------------------------
// StreamProcessor: block processing
//--------------------------------------------------------------------------------------------------

/**
 * @brief Decodes every sample of @p samples in place through @p spec (spec 0108), before any
 *        transform sees them; bounded by the block's sample count, allocation-free.
 */
static void decodeSamples(const DataModel::ValueDecoderSpec& spec, std::vector<double>& samples)
{
  SS_ASSERT_HOTPATH(spec.format != DataModel::ValueFormatNone);
  SS_ASSERT_HOTPATH(!samples.empty());

  SS_NO_UNROLL
  for (auto& sample : samples)
    sample = DataModel::decode_value(spec, sample);
}

/**
 * @brief Gate for one typed sample block. A paused session takes nothing. A block that arrives
 *        while another is in flight (a transform's table call spins the event loop here) is held
 *        and processed after it, in arrival order, never inside it (spec 0139); only a full hold
 *        or a closing link discards it. The guard stays set for the whole drain.
 */
void IO::StreamProcessor::onSampleBlock(const IO::SampleBlockPtr& block)
{
  SS_ASSERT(block != nullptr, return);
  SS_ASSERT(block->channels > 0, return);

  if (block->frames <= 0 || block->samples.empty()) [[unlikely]]
    return;

  if (m_paused && m_paused->load(std::memory_order_relaxed)) [[unlikely]]
    return;

  if (m_inBlock) [[unlikely]] {
    holdBlock(block);
    return;
  }

  const auto flushPendingTeardown = qScopeGuard([this] { finishDeferredTeardown(); });
  const QScopedValueRollback<bool> reentry_guard(m_inBlock, true);
  if (m_heldCount > 0) [[unlikely]]
    holdBlock(block);
  else
    processBlock(*block);

  if (m_heldCount > 0) [[unlikely]]
    drainHeldBlocks();
}

/**
 * @brief Processes one block: extract each channel into the reused scratch, transform, then
 *        publish samples + FFT + latest as one update. Samples is clamped to the shortest column
 *        so a channel the source does not carry cannot be read past its end, and a block that
 *        finds every pool slot pinned is counted lost.
 */
void IO::StreamProcessor::processBlock(const IO::SampleBlock& block)
{
  SS_ASSERT(m_inBlock, return);
  SS_ASSERT(block.frames > 0, return);

  const quint64 blockNumber = ++m_blocksProcessed;
  m_observedChannels        = block.channels;

  const auto slot = claimBlockSlot();
  if (!slot) [[unlikely]] {
    m_lostBlocks.fetch_add(1, std::memory_order_relaxed);
    return;
  }

  auto& out               = *slot;
  out.sourceId            = m_config.sourceId;
  out.blockNumber         = blockNumber;
  out.structureGeneration = 0;
  out.t0                  = block.t0;
  out.dt                  = block.dt;
  out.samples             = block.frames;
  out.times.clear();

  if (out.columns.size() != m_channels.size()) [[unlikely]]
    bindBlockColumns(out);

  for (std::size_t i = 0; i < m_channels.size(); ++i)
    if (!m_channels[i].exprValid)
      processChannel(m_channels[i], block, blockNumber, &out.columns[i]);

  if (m_hasExpressions) [[unlikely]]
    processExpressionChannels(block, out);

  for (const auto& column : out.columns)
    out.samples = std::min(out.samples, static_cast<qsizetype>(column.values.size()));

  m_samplesProcessed += static_cast<quint64>(out.samples);

  Q_EMIT blockReady(DataModel::DataBlockPtr(slot, slot.get()));

  QList<QPair<int, double>> latest;
  latest.reserve(static_cast<qsizetype>(m_channels.size()));
  for (const auto& state : m_channels)
    latest.append({state.config.uniqueId, state.latest});

  Q_EMIT latestValuesReady(m_config.sourceId, latest);
}

/**
 * @brief Holds @p block behind the one in flight. A full ring discards the newest arrival and
 *        counts it; a closing link (teardown pending or stop requested) discards it uncounted.
 */
void IO::StreamProcessor::holdBlock(const IO::SampleBlockPtr& block)
{
  SS_ASSERT(m_inBlock, return);
  SS_ASSERT(m_heldCount <= kDeferredBlockSlots, return);

  if (closing()) [[unlikely]]
    return;

  if (m_heldCount == kDeferredBlockSlots) [[unlikely]] {
    m_lostBlocks.fetch_add(1, std::memory_order_relaxed);
    return;
  }

  m_held[(m_heldHead + m_heldCount) % kDeferredBlockSlots] = block;
  ++m_heldCount;
}

/**
 * @brief Processes the held blocks in arrival order, at most one ring's worth per pass. What a
 *        sustained overload leaves is continued from the event loop, where a later arrival still
 *        queues behind it. A closing link ends the drain and discards the rest: stop() must
 *        not wait on a backlog, and a table call made after the thread quit is never served.
 */
void IO::StreamProcessor::drainHeldBlocks()
{
  SS_ASSERT(m_inBlock, return);
  SS_ASSERT(m_heldCount <= kDeferredBlockSlots, return);

  for (std::size_t pass = 0; pass < kDeferredBlockSlots; ++pass) {
    if (m_heldCount == 0 || closing())
      break;

    const IO::SampleBlockPtr next = std::move(m_held[m_heldHead]);
    m_heldHead                    = (m_heldHead + 1) % kDeferredBlockSlots;
    --m_heldCount;
    if (next)
      processBlock(*next);
  }

  if (closing()) [[unlikely]] {
    clearHeldBlocks();
    return;
  }

  if (m_heldCount > 0)
    QMetaObject::invokeMethod(this, &IO::StreamProcessor::resumeHeldBlocks, Qt::QueuedConnection);
}

/**
 * @brief Continues a drain that hit its per-pass bound, under the same guard as a block.
 */
void IO::StreamProcessor::resumeHeldBlocks()
{
  if (m_inBlock || m_heldCount == 0)
    return;

  const auto flushPendingTeardown = qScopeGuard([this] { finishDeferredTeardown(); });
  const QScopedValueRollback<bool> reentry_guard(m_inBlock, true);
  drainHeldBlocks();
}

/**
 * @brief Empties the hold ring without processing or counting what it held.
 */
void IO::StreamProcessor::clearHeldBlocks()
{
  for (auto& held : m_held)
    held.reset();

  m_heldHead  = 0;
  m_heldCount = 0;
}

/**
 * @brief Runs the teardown a block in flight deferred, once the re-entry guard is released.
 */
void IO::StreamProcessor::finishDeferredTeardown()
{
  if (!m_teardownPending)
    return;

  m_teardownPending = false;
  teardownEngines();
}

/**
 * @brief Lays out one pooled block's columns from the configured datasets. Dense columns are
 *        numeric-only (spec 0055 D2), so they allocate no text or per-sample numeric storage.
 */
void IO::StreamProcessor::bindBlockColumns(DataModel::DataBlock& block) const
{
  block.columns.clear();
  block.columns.reserve(m_channels.size());
  for (const auto& state : m_channels) {
    DataModel::BlockColumn column;
    column.uniqueId = state.config.uniqueId;
    column.hasText  = false;
    column.values.resize(static_cast<std::size_t>(kStreamBlockSampleCap));
    block.columns.push_back(std::move(column));
  }
}

/**
 * @brief Runs one dataset's transform and then its filter for the block, then fills its display
 *        payload and export column. A channel the source does not carry clears the column instead
 *        of republishing the previous block's samples (A12), and a watchdog timeout falls the
 *        block back to raw before the filter sees it.
 */
void IO::StreamProcessor::processChannel(ChannelState& state,
                                         const IO::SampleBlock& block,
                                         quint64 blockNumber,
                                         DataModel::BlockColumn* column)
{
  SS_ASSERT(column != nullptr, return);

  column->uniqueId = state.config.uniqueId;
  column->fftWindow.clear();

  const int index        = state.config.channel;
  const int channels     = std::max(1, block.channels);
  const qsizetype frames = block.frames;
  if (index < 0 || index >= channels) [[unlikely]] {
    const auto count = static_cast<std::size_t>(frames);
    if (column->values.size() < count)
      column->values.resize(count);

    std::fill_n(column->values.data(), count, 0.0);
    state.latest = 0.0;
    return;
  }

  m_scratch.resize(static_cast<std::size_t>(frames));

  DSP::simdDeinterleaveToF64(
    block.samples.data(), static_cast<std::size_t>(frames), channels, index, m_scratch.data());

  const bool decoded = state.config.decoder.format != DataModel::ValueFormatNone;
  if (decoded) [[unlikely]]
    decodeSamples(state.config.decoder, m_scratch);

  const double t0Ms = std::chrono::duration_cast<std::chrono::duration<double, std::milli>>(
                        block.t0.time_since_epoch())
                        .count();

  m_jsTimedOut            = false;
  const bool hasBlockForm = (state.luaBlockRef >= 0) || state.jsBlockValid;
  if (hasBlockForm) {
    if (!runBlockTransform(state, blockNumber, t0Ms))
      ++m_transformErrors;
  } else if (state.luaRef >= 0 || state.jsValid) {
    runSampleTransform(state);
  }

  if (m_jsTimedOut) [[unlikely]] {
    restoreRawSamples(block, index);
    if (decoded)
      decodeSamples(state.config.decoder, m_scratch);

    noteTransformTimeout(state);
  }

  if (state.filter) [[unlikely]] {
    tuneFilter(state, block);
    SS_NO_UNROLL
    for (auto& sample : m_scratch)
      sample = state.filter->step(sample);
  }

  state.firstSampleIndex += static_cast<quint64>(frames);

  if (!m_scratch.empty()) [[likely]] {
    state.latest = m_scratch.back();
    if (!state.fftRing.empty())
      appendFftRing(state, m_scratch.data(), m_scratch.size());
  }

  publishChannel(state, *column);
}

/**
 * @brief Tunes a channel's filter on its first block: to the rate the source declared, or to
 *        the block's own step when it declared none. A rate the parameters cannot work at
 *        leaves the channel unfiltered, said once in the log.
 */
void IO::StreamProcessor::tuneFilter(ChannelState& state, const IO::SampleBlock& block)
{
  SS_ASSERT(state.filter.has_value(), return);

  if (state.filterTuned) [[likely]]
    return;

  const double step = std::chrono::duration<double>(block.dt).count();
  const double rate = m_config.sampleRate > 0.0 ? m_config.sampleRate
                    : step > 0.0                ? 1.0 / step
                                                : 0.0;
  state.filter->setRate(rate);
  state.filterTuned = true;
  if (!state.filter->failed())
    return;

  ++m_filterFailures;
  qWarning() << "[StreamWorker] Dataset" << state.config.uniqueId
             << "runs unfiltered: its filter cannot work at" << rate << "Hz";
}

/**
 * @brief Calls transform_block(samples, info) once with the scratch samples; the returned array
 *        replaces the samples, a failed or hung call falls the block back to raw (R10). The
 *        info payload carries the frozen R9 field set.
 */
bool IO::StreamProcessor::runBlockTransform(ChannelState& state, quint64 blockNumber, double t0Ms)
{
  if (state.luaBlockRef >= 0 && m_lua)
    return runLuaBlockTransform(state, blockNumber, t0Ms);

  if (state.jsBlockValid && m_js)
    return runJsBlockTransform(state, blockNumber, t0Ms);

  return false;
}

/**
 * @brief Copies the numeric entries of the Lua array at stack top back into the scratch.
 */
static void readBackLuaSamples(lua_State* L, qsizetype count, std::vector<double>& scratch)
{
  for (qsizetype i = 0; i < count; ++i) {
    lua_rawgeti(L, -1, static_cast<int>(i + 1));
    if (lua_isnumber(L, -1))
      scratch[static_cast<std::size_t>(i)] = lua_tonumber(L, -1);

    lua_pop(L, 1);
  }
}

/**
 * @brief Lua half of the block dispatch: samples table + frozen info payload, one pcall under
 *        the Safe-mode deadline; the returned array overwrites the scratch in place.
 */
bool IO::StreamProcessor::runLuaBlockTransform(ChannelState& state,
                                               quint64 blockNumber,
                                               double t0Ms)
{
  const qsizetype count = static_cast<qsizetype>(m_scratch.size());
  lua_State* L          = m_lua;
  m_luaDeadline.setRemainingTime(kWatchdogMs);

  try {
    lua_rawgeti(L, LUA_REGISTRYINDEX, state.luaBlockRef);
    lua_createtable(L, static_cast<int>(count), 0);
    for (qsizetype i = 0; i < count; ++i) {
      lua_pushnumber(L, m_scratch[static_cast<std::size_t>(i)]);
      lua_rawseti(L, -2, static_cast<int>(i + 1));
    }

    lua_createtable(L, 0, 7);
    lua_pushinteger(L, m_config.sourceId);
    lua_setfield(L, -2, "sourceId");
    lua_pushinteger(L, state.config.uniqueId);
    lua_setfield(L, -2, "uniqueId");
    lua_pushinteger(L, static_cast<lua_Integer>(blockNumber));
    lua_setfield(L, -2, "blockNumber");
    lua_pushnumber(L, t0Ms);
    lua_setfield(L, -2, "timestampMs");
    lua_pushnumber(L, m_config.sampleRate);
    lua_setfield(L, -2, "sampleRate");
    lua_pushinteger(L, static_cast<lua_Integer>(count));
    lua_setfield(L, -2, "count");
    lua_pushinteger(L, static_cast<lua_Integer>(state.firstSampleIndex));
    lua_setfield(L, -2, "firstSampleIndex");

    if (lua_pcall(L, 2, 1, 0) != LUA_OK) [[unlikely]] {
      qWarning() << "[StreamWorker] transform_block failed for dataset" << state.config.uniqueId
                 << ":" << DataModel::LuaMemoryBudget::errorText(L);
      lua_pop(L, 1);
      m_luaDeadline = QDeadlineTimer(QDeadlineTimer::Forever);
      return false;
    }

    if (lua_istable(L, -1))
      readBackLuaSamples(L, count, m_scratch);

    lua_pop(L, 1);
    m_luaDeadline = QDeadlineTimer(QDeadlineTimer::Forever);
    return true;
  } catch (const std::exception& e) {
    qWarning() << "[StreamWorker] transform_block exception for dataset" << state.config.uniqueId
               << ":" << e.what();
    lua_settop(L, 0);
    m_luaDeadline = QDeadlineTimer(QDeadlineTimer::Forever);
    return false;
  }
}

/**
 * @brief JS half of the block dispatch: array + info object through the worker-owned QJSEngine,
 *        under the watchdog. A runaway script is interrupted off-thread and the block falls back
 *        to raw samples instead of pinning this worker forever (A1).
 */
bool IO::StreamProcessor::runJsBlockTransform(ChannelState& state, quint64 blockNumber, double t0Ms)
{
  const qsizetype count = static_cast<qsizetype>(m_scratch.size());
  QJSValue samples      = m_js->newArray(static_cast<quint32>(count));
  for (qsizetype i = 0; i < count; ++i)
    samples.setProperty(static_cast<quint32>(i), m_scratch[static_cast<std::size_t>(i)]);

  QJSValue info = m_js->newObject();
  info.setProperty(QStringLiteral("sourceId"), m_config.sourceId);
  info.setProperty(QStringLiteral("uniqueId"), state.config.uniqueId);
  info.setProperty(QStringLiteral("blockNumber"), static_cast<double>(blockNumber));
  info.setProperty(QStringLiteral("timestampMs"), t0Ms);
  info.setProperty(QStringLiteral("sampleRate"), m_config.sampleRate);
  info.setProperty(QStringLiteral("count"), static_cast<double>(count));
  info.setProperty(QStringLiteral("firstSampleIndex"), static_cast<double>(state.firstSampleIndex));

  // code-verify off
  // Without a watchdog there is no interrupt source, so the raw call is the only way to run the
  // block transform; the watchdog arm is taken whenever one exists.
  const QJSValue result = m_jsWatchdog ? m_jsWatchdog->call(state.jsBlockFn, {samples, info})
                                       : state.jsBlockFn.call({samples, info});
  // code-verify on
  if (m_jsWatchdog && m_jsWatchdog->lastCallTimedOut()) [[unlikely]] {
    m_jsTimedOut = true;
    return false;
  }

  if (result.isError()) [[unlikely]] {
    qWarning() << "[StreamWorker] JS transform_block failed for dataset" << state.config.uniqueId
               << ":" << result.toString();
    return false;
  }

  if (result.isArray()) {
    const quint32 n =
      std::min(static_cast<quint32>(count), result.property(QStringLiteral("length")).toUInt());
    for (quint32 i = 0; i < n; ++i)
      m_scratch[i] = result.property(i).toNumber();
  }

  return true;
}

/**
 * @brief Per-sample fallback: transform(value) applied to every scratch sample at full rate on
 *        this thread (the existing per-sample contract, R9). The JS watchdog is armed ONCE for the
 *        whole pass, exactly as the frame lane arms once per dataset pass rather than per call.
 */
void IO::StreamProcessor::runSampleTransform(ChannelState& state)
{
  const std::size_t count = m_scratch.size();

  if (state.luaRef >= 0 && m_lua) {
    lua_State* L = m_lua;
    m_luaDeadline.setRemainingTime(kWatchdogMs);
    try {
      SS_NO_UNROLL
      for (std::size_t i = 0; i < count; ++i) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, state.luaRef);
        lua_pushnumber(L, m_scratch[i]);
        if (lua_pcall(L, 1, 1, 0) != LUA_OK) [[unlikely]] {
          ++m_transformErrors;
          lua_pop(L, 1);
          break;
        }

        if (lua_isnumber(L, -1))
          m_scratch[i] = lua_tonumber(L, -1);

        lua_pop(L, 1);
      }
    } catch (const std::exception&) {
      ++m_transformErrors;
      lua_settop(L, 0);
    }

    m_luaDeadline = QDeadlineTimer(QDeadlineTimer::Forever);
    return;
  }

  if (!state.jsValid)
    return;

  if (m_jsWatchdog)
    m_jsWatchdog->arm();

  // code-verify off
  // The watchdog is armed once above this per-sample loop and isInterrupted() is checked after
  // every call; a guardedCall per sample would re-arm the timer at sample rate.
  SS_NO_UNROLL
  for (std::size_t i = 0; i < count; ++i) {
    const QJSValue result = state.jsFn.call({QJSValue(m_scratch[i])});
    // code-verify on
    if (m_js && m_js->isInterrupted()) [[unlikely]] {
      m_jsTimedOut = true;
      m_js->setInterrupted(false);
      break;
    }

    if (result.isError()) [[unlikely]] {
      ++m_transformErrors;
      break;
    }

    if (result.isNumber())
      m_scratch[i] = result.toNumber();
  }

  if (m_jsWatchdog)
    m_jsWatchdog->disarm();
}

/**
 * @brief Re-deinterleaves this block's raw samples into the scratch, the fallback a timed-out
 *        transform leaves behind: the block publishes the source's own values rather than the
 *        half-transformed mixture the abort produced (R2.2).
 */
void IO::StreamProcessor::restoreRawSamples(const IO::SampleBlock& block, int index)
{
  const auto frames  = static_cast<std::size_t>(block.frames);
  const int channels = std::max(1, block.channels);
  SS_ASSERT(index >= 0 && index < channels, return);
  SS_ASSERT(m_scratch.size() >= frames, return);

  DSP::simdDeinterleaveToF64(block.samples.data(), frames, channels, index, m_scratch.data());
}

/**
 * @brief Counts a stream-lane transform timeout and logs it once per worker. Diagnostics are
 *        PULLED (spec 0033): the 1 Hz problem-center poll reads transformTimeoutCount(), so this
 *        path never pushes a signal, allocates, or locks at block rate.
 */
SS_COLD void IO::StreamProcessor::noteTransformTimeout(const ChannelState& state)
{
  ++m_transformTimeouts;
  ++m_transformErrors;

  if (m_transformTimeouts > 1)
    return;

  qWarning() << "[StreamWorker] JS transform for dataset" << state.config.uniqueId << "exceeded"
             << kWatchdogMs << "ms -- falling back to raw samples";
}

/**
 * @brief Copies the transformed block into the channel's column: the samples exactly as the source
 *        produced them, on the block's own uniform grid. Nothing is reduced here -- the widget
 *        decimates the visible window at screen resolution when it draws, and a dashboard that
 *        cannot keep up drops whole blocks at its own ring, which counts them.
 */
void IO::StreamProcessor::publishChannel(ChannelState& state, DataModel::BlockColumn& column)
{
  const std::size_t count = m_scratch.size();
  if (count == 0) [[unlikely]]
    return;

  if (column.values.size() < count) [[unlikely]]
    column.values.resize(count);

  std::copy_n(m_scratch.data(), count, column.values.data());
  publishFftWindow(state, column);
}

/**
 * @brief Copies a filled FFT ring into the column's window (two contiguous runs); nothing until
 *        the ring has filled once.
 */
void IO::StreamProcessor::publishFftWindow(const ChannelState& state,
                                           DataModel::BlockColumn& column) const
{
  if (state.fftRing.empty() || state.fftFill < state.fftRing.size())
    return;

  column.fftWindow.resize(state.fftRing.size());

  const std::size_t cap      = state.fftRing.size();
  const std::size_t firstRun = cap - state.fftHead;
  std::copy_n(state.fftRing.data() + state.fftHead, firstRun, column.fftWindow.data());
  std::copy_n(state.fftRing.data(), state.fftHead, column.fftWindow.data() + firstRun);
}

/**
 * @brief Evaluates every expression channel sample-major (spec 0060): per sample the processed
 *        channels publish their value into the SlotTable, then each expression channel
 *        evaluates its raw sample, filters it and publishes the result, so a sibling reads "the
 *        latest published value" exactly as on the frame lane. Allocation-free per sample.
 */
void IO::StreamProcessor::processExpressionChannels(const IO::SampleBlock& block,
                                                    DataModel::DataBlock& out)
{
  SS_ASSERT(block.channels > 0, return);
  SS_ASSERT(out.columns.size() == m_channels.size(), return);

  const auto frames  = static_cast<std::size_t>(block.frames);
  const int channels = std::max(1, block.channels);
  const double t0Sec = std::chrono::duration<double>(block.t0.time_since_epoch()).count();
  const double dtSec = std::chrono::duration<double>(block.dt).count();
  const float* raw   = block.samples.data();

  for (std::size_t c = 0; c < m_channels.size(); ++c)
    if (m_channels[c].exprValid && out.columns[c].values.size() < frames)
      out.columns[c].values.resize(frames);

  for (auto& state : m_channels)
    if (state.exprValid && state.filter)
      tuneFilter(state, block);

  for (std::size_t i = 0; i < frames; ++i) {
    const double t = t0Sec + static_cast<double>(i) * dtSec;

    for (std::size_t c = 0; c < m_channels.size(); ++c) {
      const ChannelState& state = m_channels[c];
      if (state.exprValid || i >= out.columns[c].values.size())
        continue;

      m_exprSlots.publish(state.config.uniqueId, out.columns[c].values[i]);
    }

    for (std::size_t c = 0; c < m_channels.size(); ++c) {
      ChannelState& state = m_channels[c];
      if (!state.exprValid)
        continue;

      const int index = state.config.channel;
      double v = (index >= 0 && index < channels)
                 ? static_cast<double>(
                     raw[i * static_cast<std::size_t>(channels) + static_cast<std::size_t>(index)])
                 : std::numeric_limits<double>::quiet_NaN();
      if (state.config.decoder.format != DataModel::ValueFormatNone) [[unlikely]]
        v = DataModel::decode_value(state.config.decoder, v);

      const double computed    = state.expr.run(v, t, m_exprSlots);
      const double y           = state.filter ? state.filter->step(computed) : computed;
      out.columns[c].values[i] = y;
      m_exprSlots.publish(state.config.uniqueId, y);
    }
  }

  for (std::size_t c = 0; c < m_channels.size(); ++c) {
    ChannelState& state = m_channels[c];
    if (!state.exprValid)
      continue;

    auto& column            = out.columns[c];
    column.uniqueId         = state.config.uniqueId;
    state.firstSampleIndex += static_cast<quint64>(frames);
    if (frames == 0) [[unlikely]]
      continue;

    state.latest = column.values[frames - 1];
    column.fftWindow.clear();
    if (!state.fftRing.empty())
      appendFftRing(state, column.values.data(), frames);

    publishFftWindow(state, column);
  }
}

/**
 * @brief Appends a block to a sample ring as at most two contiguous runs. A block longer than the
 *        ring keeps only its tail, which is what the per-sample overwrite it replaces left behind.
 */
static void pushSamples(std::vector<double>& ring,
                        std::size_t& head,
                        std::size_t& fill,
                        const double* samples,
                        std::size_t count)
{
  const std::size_t cap = ring.size();
  SS_ASSERT(cap > 0, return);
  SS_ASSERT(head < cap, head = 0);

  const double* src = samples;
  std::size_t start = head;
  std::size_t n     = count;
  if (n > cap) [[unlikely]] {
    src   += (n - cap);
    start  = (start + (n - cap)) % cap;
    n      = cap;
  }

  const std::size_t firstRun = std::min(n, cap - start);
  std::copy_n(src, firstRun, ring.data() + start);
  if (n > firstRun)
    std::copy_n(src + firstRun, n - firstRun, ring.data());

  head = (start + n) % cap;
  fill = std::min(cap, fill + count);
}

/**
 * @brief Appends a block to a channel's FFT ring.
 */
void IO::StreamProcessor::appendFftRing(ChannelState& state,
                                        const double* samples,
                                        std::size_t count)
{
  pushSamples(state.fftRing, state.fftHead, state.fftFill, samples, count);
}

/**
 * @brief Claims the lowest free pooled block, or null when every slot is pinned (the caller
 *        counts the block lost); lowest first keeps a session that never stalls on the slots it
 *        has bound. The use_count probe is an atomic read and the acquire fence pairs with the
 *        consumer's release of its last alias, so reuse happens-after every read of the slot.
 */
std::shared_ptr<DataModel::DataBlock> IO::StreamProcessor::claimBlockSlot()
{
  SS_ASSERT(!m_updatePool.empty(), return nullptr);
  SS_ASSERT(m_updatePool.size() <= kBlockPoolSlots, return nullptr);

  for (const auto& slot : m_updatePool) {
    if (slot.use_count() != 1)
      continue;

    std::atomic_thread_fence(std::memory_order_acquire);
    return slot;
  }

  return nullptr;
}

//--------------------------------------------------------------------------------------------------
// StreamWorker facade
//--------------------------------------------------------------------------------------------------

/**
 * @brief Creates the worker thread, moves the processor onto it, wires the driver's typed block
 *        signal (queued, block rate) and schedules engine compilation on the worker thread. A
 *        non-null @p frameBuilder grants transforms the shared data-table API; unit tests and
 *        the benchmark pass null and keep a table-free sandbox.
 */
IO::StreamWorker::StreamWorker(HAL_Driver* driver,
                               const StreamConfig& config,
                               DataModel::FrameBuilder* frameBuilder,
                               QObject* parent)
  : QObject(parent)
  , m_config(config)
  , m_abandoned(false)
  , m_thread(std::make_unique<QThread>())
  , m_processor(nullptr)
  , m_paused(false)
{
  SS_ASSERT(driver != nullptr, return);
  SS_ASSERT_LOG(!config.datasets.empty());

  m_thread->setObjectName(QStringLiteral("StreamWorker-%1").arg(config.sourceId));

  m_processor = new StreamProcessor(config, &m_paused, frameBuilder);
  m_processor->moveToThread(m_thread.get());
  m_thread->start();

  // code-verify off
  // The real-time band is per thread and never inherited, so the worker claims it from inside its
  // own event loop rather than the caller doing it here (spec 0075, N2).
  // code-verify on
  QMetaObject::invokeMethod(
    m_processor,
    [] { Platform::AppPlatform::registerIngestThreadWithMmcss(); },
    Qt::QueuedConnection);

  // code-verify off
  // Compilation is posted BEFORE the feed is connected: both land in the worker's event queue, so
  // wiring the feed first lets the blocks that arrive in between run untransformed (A12).
  // code-verify on
  QMetaObject::invokeMethod(
    m_processor, &IO::StreamProcessor::compileEngines, Qt::QueuedConnection);

  m_feed = connect(driver,
                   &IO::HAL_Driver::sampleBlockReceived,
                   m_processor,
                   &IO::StreamProcessor::onSampleBlock,
                   Qt::QueuedConnection);
}

/**
 * @brief Stops the worker (idempotent) before destruction.
 */
IO::StreamWorker::~StreamWorker()
{
  stop();

  if (!m_abandoned)
    delete m_processor;

  m_processor = nullptr;
}

/**
 * @brief Returns the project source this worker serves.
 */
int IO::StreamWorker::sourceId() const noexcept
{
  return m_config.sourceId;
}

/**
 * @brief True when teardown abandoned a hung Fast-mode script (the thread leaks by design, R21).
 */
bool IO::StreamWorker::abandoned() const noexcept
{
  return m_abandoned;
}

/**
 * @brief Returns the immutable stream configuration.
 */
const IO::StreamConfig& IO::StreamWorker::config() const noexcept
{
  return m_config;
}

/**
 * @brief Returns the worker-affine processor (counters are plain quint64 pulled at 1 Hz).
 */
IO::StreamProcessor* IO::StreamWorker::processor() const noexcept
{
  return m_processor;
}

/**
 * @brief Mirrors the session pause into the worker (GUI-written): the processor drops incoming
 *        blocks while set, the stream-lane counterpart of PipelineHost::routeFrames' pause gate.
 */
void IO::StreamWorker::setPaused(bool paused) noexcept
{
  m_paused.store(paused, std::memory_order_relaxed);
}

/**
 * @brief Joins the worker: engine teardown queued ahead of quit, bounded wait, then
 *        warn-and-abandon on a hung Fast-mode script (R21). The abandon latch makes the
 *        destructor's repeat call free and releases the QThread, whose OS thread still runs.
 */
void IO::StreamWorker::stop()
{
  if (m_abandoned || !m_thread || !m_thread->isRunning())
    return;

  if (m_feed)
    disconnect(m_feed);

  if (m_processor) {
    m_processor->requestStop();
    QMetaObject::invokeMethod(
      m_processor, &IO::StreamProcessor::teardownEngines, Qt::QueuedConnection);
  }

  m_thread->quit();
  if (!m_thread->wait(kJoinTimeoutMs)) [[unlikely]] {
    m_abandoned = true;
    (void)m_thread.release();
    qWarning() << "[StreamWorker] source" << m_config.sourceId << "worker did not stop within"
               << kJoinTimeoutMs << "ms (hung script?) -- abandoning it (R21)";
  }
}
