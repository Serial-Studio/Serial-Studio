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

#include "DataModel/Scripting/DeviceWriteApi.h"

// clang-format off
extern "C" {
#include <lauxlib.h>
#include <lua.h>
}
// clang-format on

#include <atomic>
#include <chrono>
#include <QByteArray>
#include <QDebug>
#include <QJSEngine>
#include <QString>
#include <stdexcept>

#include "Core/IO/IDeviceWriter.h"
#include "Core/SSAssert.h"
#include "DataModel/IDashboardControl.h"
#include "DataModel/Scripting/DashboardApi.h"
#include "DataModel/Scripting/ScriptResult.h"
#include "IO/PipelineHost.h"

//--------------------------------------------------------------------------------------------------
// Constants
//--------------------------------------------------------------------------------------------------

static constexpr std::size_t kWriteLogSlots = 16;
static constexpr qint64 kWriteLogIntervalNs = 1'000'000'000;

static std::atomic<int> s_writeLogOutcome[kWriteLogSlots];
static std::atomic<qint64> s_writeLogAtNs[kWriteLogSlots];
static std::atomic<quint32> s_writeLogSkipped[kWriteLogSlots];

//--------------------------------------------------------------------------------------------------
// Device writer binding (spec 0077 T64)
//--------------------------------------------------------------------------------------------------

static IO::IDeviceWriter* s_deviceWriter = nullptr;

/**
 * @brief Binds the outbound device path scripts, actions and the frame builder write through; the
 *        composition root calls this once.
 */
void DataModel::setDeviceWriter(IO::IDeviceWriter* writer) noexcept
{
  s_deviceWriter = writer;
}

/**
 * @brief Returns the bound device writer; a write reached before the root has bound one is a
 *        composition defect, so the release fallback is a static writer that fails every write
 *        and captures nothing, never a null dereference.
 */
IO::IDeviceWriter& DataModel::requireDeviceWriter()
{
  struct NullWriter final : IO::IDeviceWriter {
    [[nodiscard]] qint64 writeDataToDevice(int, const QByteArray&) override { return -1; }

    [[nodiscard]] qint64 writeAndArmReply(int, const QByteArray&) override { return -1; }

    [[nodiscard]] QByteArray pollReplyBuffer(int) const override { return {}; }

    void disarmReplyCapture(int) override {}
  };

  static NullWriter nullWriter;

  SS_ASSERT(s_deviceWriter != nullptr, return nullWriter);
  return *s_deviceWriter;
}

using namespace DataModel::ScriptResult;

//--------------------------------------------------------------------------------------------------
// Shared write + logging core
//--------------------------------------------------------------------------------------------------

/**
 * @brief Decides whether a write's log line prints now; @p skipped receives how many earlier
 *        writes it stands for. A source logs once a second while its outcome holds, so a script
 *        streaming samples at frame rate cannot bury the log, and a change between success and
 *        failure prints at once. Atomics only: scripts call this from several threads.
 */
static bool claimWriteLog(int sourceId, bool succeeded, quint32& skipped)
{
  SS_ASSERT(sourceId >= 0, return true);

  using Clock        = std::chrono::steady_clock;
  const auto slot    = static_cast<std::size_t>(sourceId) % kWriteLogSlots;
  const auto elapsed = Clock::now().time_since_epoch();
  const qint64 now   = std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count();
  const int outcome  = succeeded ? 1 : 2;
  SS_ASSERT(now > 0, return true);

  qint64 last = s_writeLogAtNs[slot].load(std::memory_order_relaxed);
  const bool changed =
    s_writeLogOutcome[slot].exchange(outcome, std::memory_order_relaxed) != outcome;
  const bool due = changed || now - last >= kWriteLogIntervalNs;
  if (!due || !s_writeLogAtNs[slot].compare_exchange_strong(last, now, std::memory_order_relaxed)) {
    s_writeLogSkipped[slot].fetch_add(1, std::memory_order_relaxed);
    return false;
  }

  skipped = s_writeLogSkipped[slot].exchange(0, std::memory_order_relaxed);
  return true;
}

/**
 * @brief Performs the synchronous write to @p sourceId and logs the attempt. The drivers own
 *        their sockets on the GUI thread, so a parser or transform engine hosted on the pipeline
 *        thread (spec 0051 M3) marshals there: writing across threads only buffers the bytes and
 *        leaves the notifier disabled, so the device never sees them.
 */
static qint64 performDeviceWrite(int sourceId, const QByteArray& data, QString& errorMsgOut)
{
  if (sourceId < 0) {
    errorMsgOut = QStringLiteral("deviceWrite: sourceId must be >= 0");
    qInfo().noquote() << QStringLiteral("[deviceWrite] rejected source=%1 bytes=%2 (negative id)")
                           .arg(sourceId)
                           .arg(data.size());
    return -1;
  }

  qint64 written = -1;
  IO::PipelineHost::runOnGuiThreadBlocking([&] {
    try {
      written = DataModel::requireDeviceWriter().writeDataToDevice(sourceId, data);
    } catch (const std::exception& e) {
      errorMsgOut = QString::fromUtf8(e.what());
    } catch (...) {
      errorMsgOut = QStringLiteral("unknown exception");
    }
  });

  if (written <= 0 && errorMsgOut.isEmpty())
    errorMsgOut = QStringLiteral("device not connected or write failed");

  quint32 skipped = 0;
  if (!claimWriteLog(sourceId, written > 0, skipped))
    return written;

  auto line = QStringLiteral("[deviceWrite] source=%1 bytes=%2 written=%3")
                .arg(sourceId)
                .arg(data.size())
                .arg(written);
  if (skipped > 0)
    line += QStringLiteral(" (+%1 more)").arg(skipped);

  qInfo().noquote() << line;
  return written;
}

//--------------------------------------------------------------------------------------------------
// Lua glue
//--------------------------------------------------------------------------------------------------

/**
 * @brief Lua C closure for deviceWrite(data, sourceId?) returning a result table.
 */
static int luaDeviceWrite(lua_State* L)
{
  const int defaultSourceId = static_cast<int>(lua_tointeger(L, lua_upvalueindex(1)));

  if (!lua_isstring(L, 1)) {
    pushLuaResult(L, false, QStringLiteral("deviceWrite: data must be a string"));
    return 1;
  }

  size_t len      = 0;
  const char* str = lua_tolstring(L, 1, &len);

  int sourceId = defaultSourceId;
  if (lua_gettop(L) >= 2 && !lua_isnil(L, 2)) {
    if (!lua_isnumber(L, 2)) {
      pushLuaResult(L, false, QStringLiteral("deviceWrite: sourceId must be a number"));
      return 1;
    }
    sourceId = static_cast<int>(lua_tointeger(L, 2));
  }

  const QByteArray bytes(str, static_cast<int>(len));
  if (bytes.isEmpty()) {
    pushLuaResult(L, false, QStringLiteral("deviceWrite: data is empty"));
    return 1;
  }

  QString errorMsg;
  const qint64 written = performDeviceWrite(sourceId, bytes, errorMsg);
  pushLuaResult(L, written > 0 && errorMsg.isEmpty(), errorMsg);
  return 1;
}

//--------------------------------------------------------------------------------------------------
// JS bridge
//--------------------------------------------------------------------------------------------------

/**
 * @brief Constructs a JS-side deviceWrite bridge owned by @p parent.
 */
DataModel::DeviceWriteBridge::DeviceWriteBridge(QObject* parent) : QObject(parent) {}

/**
 * @brief Implements deviceWrite(data, sourceId?) for the JS scripting engine.
 */
QVariantMap DataModel::DeviceWriteBridge::write(const QJSValue& data, const QJSValue& sourceIdVal)
{
  int sourceId = defaultSourceId;
  if (!sourceIdVal.isUndefined() && !sourceIdVal.isNull()) {
    if (!sourceIdVal.isNumber())
      return makeError(QStringLiteral("deviceWrite: sourceId must be a number"));

    sourceId = static_cast<int>(sourceIdVal.toInt());
  }

  QByteArray bytes;
  if (data.isString()) {
    bytes = data.toString().toUtf8();
  } else if (data.isArray()) {
    const int len = data.property(QStringLiteral("length")).toInt();
    bytes.reserve(len);
    for (int i = 0; i < len; ++i)
      bytes.append(static_cast<char>(data.property(static_cast<quint32>(i)).toInt() & 0xff));
  } else {
    return makeError(QStringLiteral("deviceWrite: data must be a string or byte array"));
  }

  if (bytes.isEmpty())
    return makeError(QStringLiteral("deviceWrite: data is empty"));

  QString errorMsg;
  const qint64 written = performDeviceWrite(sourceId, bytes, errorMsg);
  return makeResult(written > 0 && errorMsg.isEmpty(), errorMsg);
}

//--------------------------------------------------------------------------------------------------
// Public installation entry points
//--------------------------------------------------------------------------------------------------

/**
 * @brief Installs deviceWrite() as a Lua global with @p defaultSourceId in its upvalue.
 */
void DataModel::DeviceWriteApi::installLua(lua_State* L, int defaultSourceId)
{
  SS_ASSERT(L != nullptr, return);

  lua_pushinteger(L, defaultSourceId);
  lua_pushcclosure(L, luaDeviceWrite, 1);
  lua_setglobal(L, "deviceWrite");
}

/**
 * @brief Installs deviceWrite() into a QJSEngine, reusing the bridge if already attached.
 */
void DataModel::DeviceWriteApi::installJS(QJSEngine* js, int defaultSourceId)
{
  SS_ASSERT(js != nullptr, return);

  auto global       = js->globalObject();
  auto existingProp = global.property(QStringLiteral("__ss_dw"));

  DataModel::DeviceWriteBridge* bridge = nullptr;
  if (existingProp.isQObject())
    bridge = qobject_cast<DataModel::DeviceWriteBridge*>(existingProp.toQObject());

  if (!bridge) {
    bridge         = new DataModel::DeviceWriteBridge(js);
    auto bridgeVal = js->newQObject(bridge);
    global.setProperty(QStringLiteral("__ss_dw"), bridgeVal);
  }

  bridge->defaultSourceId = defaultSourceId;
}

/**
 * @brief Updates the JS deviceWrite() default sourceId in place; no-op if not installed.
 */
void DataModel::DeviceWriteApi::setJSDefaultSourceId(QJSEngine* js, int defaultSourceId)
{
  SS_ASSERT(js != nullptr, return);

  auto existingProp = js->globalObject().property(QStringLiteral("__ss_dw"));
  if (!existingProp.isQObject())
    return;

  if (auto* bridge = qobject_cast<DataModel::DeviceWriteBridge*>(existingProp.toQObject()))
    bridge->defaultSourceId = defaultSourceId;
}

//--------------------------------------------------------------------------------------------------
// actionFire glue
//--------------------------------------------------------------------------------------------------

/**
 * @brief Dispatches an action by its public actionId; returns ok + diagnostic on failure. Dashboard
 *        is GUI-affine and the dispatch ends in a device write, so a pipeline-hosted engine
 *        marshals for the same reason performDeviceWrite() does.
 */
static bool fireActionByPublicId(int actionId, QString& errorMsgOut)
{
  auto& dashboard = DataModel::requireDashboardControl();

  int idx = -1;
  IO::PipelineHost::runOnGuiThreadBlocking([&] {
    idx = dashboard.actionIndexForId(actionId);
    if (idx < 0)
      return;

    try {
      dashboard.activateAction(idx, false);
    } catch (const std::exception& e) {
      errorMsgOut = QString::fromUtf8(e.what());
    } catch (...) {
      errorMsgOut = QStringLiteral("unknown exception");
    }
  });

  if (idx < 0) {
    errorMsgOut = QStringLiteral("actionFire: no action with actionId=%1").arg(actionId);
    qInfo().noquote() << QStringLiteral("[actionFire] rejected id=%1 (not found)").arg(actionId);
    return false;
  }

  qInfo().noquote() << QStringLiteral("[actionFire] id=%1 index=%2 %3")
                         .arg(actionId)
                         .arg(idx)
                         .arg(errorMsgOut.isEmpty() ? QStringLiteral("ok") : errorMsgOut);
  return errorMsgOut.isEmpty();
}

/**
 * @brief Lua C closure for actionFire(actionId) returning {ok, error?}.
 */
static int luaActionFire(lua_State* L)
{
  if (!lua_isnumber(L, 1)) {
    pushLuaResult(L, false, QStringLiteral("actionFire: actionId must be a number"));
    return 1;
  }

  const int actionId = static_cast<int>(lua_tointeger(L, 1));
  QString errorMsg;
  const bool ok = fireActionByPublicId(actionId, errorMsg);
  pushLuaResult(L, ok, errorMsg);
  return 1;
}

/**
 * @brief Installs actionFire() as a Lua global.
 */
void DataModel::ActionFireApi::installLua(lua_State* L)
{
  SS_ASSERT(L != nullptr, return);

  lua_pushcfunction(L, luaActionFire);
  lua_setglobal(L, "actionFire");
}

/**
 * @brief Constructs a JS-side actionFire bridge owned by @p parent.
 */
DataModel::ActionFireBridge::ActionFireBridge(QObject* parent) : QObject(parent) {}

/**
 * @brief Implements actionFire(actionId) for the JS scripting engine.
 */
QVariantMap DataModel::ActionFireBridge::fire(const QJSValue& actionIdVal)
{
  if (!actionIdVal.isNumber())
    return makeError(QStringLiteral("actionFire: actionId must be a number"));

  const int actionId = static_cast<int>(actionIdVal.toInt());
  QString errorMsg;
  const bool ok = fireActionByPublicId(actionId, errorMsg);
  return makeResult(ok, errorMsg);
}

/**
 * @brief Installs actionFire() into a QJSEngine, reusing the bridge if already attached.
 */
void DataModel::ActionFireApi::installJS(QJSEngine* js)
{
  SS_ASSERT(js != nullptr, return);

  auto global       = js->globalObject();
  auto existingProp = global.property(QStringLiteral("__ss_af"));
  if (existingProp.isQObject()
      && qobject_cast<DataModel::ActionFireBridge*>(existingProp.toQObject()))
    return;

  auto* bridge   = new DataModel::ActionFireBridge(js);
  auto bridgeVal = js->newQObject(bridge);
  global.setProperty(QStringLiteral("__ss_af"), bridgeVal);
}
