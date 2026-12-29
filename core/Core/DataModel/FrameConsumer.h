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

#pragma once

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <new>
#include <QCoreApplication>
#include <QDebug>
#include <QObject>
#include <QThread>
#include <QTimer>
#include <stdexcept>
#include <type_traits>
#include <unordered_map>
#include <vector>

#include "Core/DataModel/IBlockSink.h"
#include "Core/ThirdParty/readerwriterqueue.h"

namespace DataModel {
/**
 * @brief Configuration parameters for frame consumers.
 */
struct FrameConsumerConfig {
  size_t queueCapacity  = 8192;
  size_t flushThreshold = 1024;
  int timerIntervalMs   = 1000;
};

/**
 * @brief Non-template Q_OBJECT base for frame consumer workers. Owns the monotonic-ns clock shared
 * by CSV, MDF4 and Sessions export workers.
 */
class FrameConsumerWorkerBase : public QObject {
  Q_OBJECT

signals:
  void resourceOpenChanged();

public:
  explicit FrameConsumerWorkerBase(QObject* parent = nullptr);
  virtual ~FrameConsumerWorkerBase();

  qint64 monotonicFrameNs(std::chrono::steady_clock::time_point now,
                          std::chrono::steady_clock::time_point baseline);

  [[nodiscard]] qint64 monotonicSourceNs(int sourceId, qint64 ns);

  void resetMonotonicClock();

  [[nodiscard]] bool markFlushPosted() noexcept;
  void clearFlushPost() noexcept;

public slots:
  virtual void processData() = 0;
  virtual void close()       = 0;
  virtual void flush()       = 0;

private:
  qint64 m_lastFrameNs;

  // Per-source last offset: the tie-break is per source, or one source rewrites another's time
  std::unordered_map<int, qint64> m_lastSourceNs;

  // Coalesces the producer's threshold posts: one pending processData event, not one per enqueue
  std::atomic<bool> m_flushPosted;
};

/**
 * @brief Threaded worker that drains a lock-free queue of T into `processItems()` in batches.
 * Subclasses implement `processItems()`, `closeResources()`, `isResourceOpen()`.
 */
template<typename T>
class FrameConsumerWorker : public FrameConsumerWorkerBase {
public:
  /**
   * @brief Constructs a frame consumer worker.
   */
  FrameConsumerWorker(moodycamel::ReaderWriterQueue<T>* queue,
                      std::atomic<bool>* enabled,
                      std::atomic<size_t>* queueSize)
    : FrameConsumerWorkerBase(nullptr), m_queue(queue), m_enabled(enabled), m_queueSize(queueSize)
  {
    m_writeBuffer.reserve(kMaxItemsPerBatch);
  }

  ~FrameConsumerWorker() override = default;

  /**
   * @brief Processes one batch of pending frames from the queue (timer-driven).
   */
  void processData() override
  {
    // code-verify off
    // Cleared BEFORE the drain, so an item enqueued while this batch is being written re-arms the
    // trigger instead of waiting for the 1 Hz timer; a redundant post is harmless, a missed one
    // stalls the lane.
    // code-verify on
    clearFlushPost();

    if (!m_enabled->load(std::memory_order_relaxed))
      return;

    drainBatch();
  }

  /**
   * @brief Flushes remaining data and closes resources; the try/catch is mandatory because this
   * runs through Qt's event loop, where an escaping exception would cross the dispatch boundary.
   */
  void close() override
  {
    try {
      // code-verify off: drain even when disabled so a just-disabled consumer's backlog writes out
      while (drainBatch() > 0) {
      }
      // code-verify on
      closeResources();
    } catch (const std::exception& e) {
      qWarning() << "[FrameConsumer] Exception during close:" << e.what();
    } catch (...) {
      qWarning() << "[FrameConsumer] Unknown exception during close";
    }

    Q_EMIT resourceOpenChanged();
  }

  /**
   * @brief Drains every pending frame without closing resources; keeps the worker reusable and
   * deliberately ignores the enabled flag so a just-disabled consumer still writes out its backlog.
   */
  void flush() override
  {
    try {
      // code-verify off: bounded queue drain; each drainBatch() consumes items or returns 0
      while (drainBatch() > 0) {
      }
      // code-verify on
    } catch (const std::exception& e) {
      qWarning() << "[FrameConsumer] Exception during flush:" << e.what();
    } catch (...) {
      qWarning() << "[FrameConsumer] Unknown exception during flush";
    }
  }

protected:
  virtual void processItems(const std::vector<T>& items) = 0;
  virtual void closeResources()                          = 0;
  [[nodiscard]] virtual bool isResourceOpen() const      = 0;

  /**
   * @brief Returns whether processing is currently enabled.
   */
  [[nodiscard]] bool consumerEnabled() const noexcept
  {
    return m_enabled && m_enabled->load(std::memory_order_relaxed);
  }

private:
  /**
   * @brief Dequeues and writes up to one batch; returns the number of frames processed.
   */
  size_t drainBatch()
  {
    T item;
    size_t dequeued = 0;
    // code-verify off: m_writeBuffer is pre-reserved to kMaxItemsPerBatch in the constructor
    while (dequeued < kMaxItemsPerBatch && m_queue->try_dequeue(item)) {
      m_writeBuffer.push_back(std::move(item));
      ++dequeued;
    }
    // code-verify on

    if (dequeued >= kMaxItemsPerBatch) [[unlikely]]
      qWarning() << "[FrameConsumer] Batch size limit reached -- remaining items deferred";

    const auto count = m_writeBuffer.size();
    if (count == 0)
      return 0;

    m_queueSize->fetch_sub(count, std::memory_order_relaxed);

    const bool wasOpen = isResourceOpen();
    try {
      processItems(m_writeBuffer);
    } catch (const std::exception& e) {
      qWarning() << "[FrameConsumer] Exception in processItems:" << e.what();
    } catch (...) {
      qWarning() << "[FrameConsumer] Unknown exception in processItems";
    }

    const bool isOpen = isResourceOpen();
    if (wasOpen != isOpen)
      Q_EMIT resourceOpenChanged();

    // code-verify off: release the pooled-frame refs now that they are written, not at the next
    // drain cycle, so a backlog cannot pin the slot pool
    m_writeBuffer.clear();
    // code-verify on
    return count;
  }

  static constexpr size_t kMaxItemsPerBatch = 10000;
  std::vector<T> m_writeBuffer;
  moodycamel::ReaderWriterQueue<T>* m_queue;
  std::atomic<bool>* m_enabled;
  std::atomic<size_t>* m_queueSize;
};

/**
 * @brief The QObject base a consumer of payload @c T gets: a block consumer is a block sink (spec
 *        0077), so the publisher can hand it blocks through IBlockSink and read its verdict; a
 *        consumer of any other payload (images, console text) is a plain QObject unless it names
 *        IBlockSink itself.
 */
template<typename T>
using FrameConsumerBase = std::conditional_t<std::is_same_v<T, DataBlockPtr>, IBlockSink, QObject>;

/**
 * @brief Main-thread facade that owns a `FrameConsumerWorker` on a dedicated QThread. Provides a
 * lock-free `enqueueData()` hotpath with periodic + threshold-based flushing. @c Base is the
 * QObject it derives from: IBlockSink for block payloads by default, chosen explicitly by a
 * consumer whose payload is something else but which still takes blocks (the audio export).
 */
template<typename T, typename Base = FrameConsumerBase<T>>
class FrameConsumer : public Base {
public:
  /**
   * @brief Constructs a frame consumer with the given configuration.
   */
  explicit FrameConsumer(const FrameConsumerConfig& config = {})
    : Base(nullptr)
    , m_config(config)
    , m_pendingQueue(config.queueCapacity)
    , m_consumerEnabled(true)
    , m_queueSize(0)
    , m_worker(nullptr)
    , m_timer(nullptr)
    , m_queueOverruns(0)
  {}

  /**
   * @brief Initializes the worker thread and timer.
   */
  void initializeWorker()
  {
    m_worker = createWorker();
    m_worker->moveToThread(&m_workerThread);

    QObject::connect(&m_workerThread, &QThread::finished, m_worker, &QObject::deleteLater);

    m_workerThread.start();

    m_timer = new QTimer();
    m_timer->setInterval(m_config.timerIntervalMs);
    m_timer->setTimerType(Qt::PreciseTimer);
    m_timer->moveToThread(&m_workerThread);

    QObject::connect(m_timer, &QTimer::timeout, m_worker, &FrameConsumerWorkerBase::processData);
    QObject::connect(&m_workerThread, &QThread::finished, m_timer, &QObject::deleteLater);

    QMetaObject::invokeMethod(m_timer, "start", Qt::QueuedConnection);
  }

  /**
   * @brief Updates the worker timer interval at runtime; safe to call from the main thread.
   */
  void setTimerIntervalMs(int ms)
  {
    if (!m_timer || ms <= 0)
      return;

    QTimer* timer = m_timer;
    QMetaObject::invokeMethod(
      m_timer, [timer, ms] { timer->setInterval(ms); }, Qt::QueuedConnection);
  }

  /**
   * @brief Drains the worker's backlog without stopping it; the worker stays reusable. Skips the
   * flush at exit because BlockingQueuedConnection needs a live event loop on both ends.
   */
  void flushWorker()
  {
    if (!m_worker || !m_workerThread.isRunning())
      return;

    if (qApp)
      QMetaObject::invokeMethod(
        m_worker, &FrameConsumerWorkerBase::flush, Qt::BlockingQueuedConnection);
  }

  /**
   * @brief Drains the worker and closes its resources, leaving the thread running so a fresh file
   * can be opened after. Idempotent, and independent of any main-thread open-state mirror: that
   * mirror lands through a queued signal, so a caller that has not spun the event loop since the
   * worker opened would otherwise skip the close and keep writing the previous file.
   */
  void closeWorkerResources()
  {
    if (!m_worker || !m_workerThread.isRunning())
      return;

    if (qApp)
      QMetaObject::invokeMethod(
        m_worker, &FrameConsumerWorkerBase::close, Qt::BlockingQueuedConnection);
  }

  /**
   * @brief Flushes and stops the worker thread, then disables enqueues and drops the deleted
   * worker/timer pointers so a post-teardown enqueueData() cannot invoke on freed memory.
   * Idempotent; call before QApplication teardown. The blocking flush needs a live qApp.
   */
  void stopWorker()
  {
    m_consumerEnabled.store(false, std::memory_order_relaxed);

    if (!m_worker || !m_workerThread.isRunning())
      return;

    if (qApp)
      QMetaObject::invokeMethod(
        m_worker, &FrameConsumerWorkerBase::close, Qt::BlockingQueuedConnection);

    m_workerThread.quit();
    m_workerThread.wait();

    m_worker = nullptr;
    m_timer  = nullptr;
  }

  /**
   * @brief Destructor ensures all data is flushed before shutdown.
   */
  virtual ~FrameConsumer() { stopWorker(); }

  /**
   * @brief Checks if the consumer is currently enabled.
   */
  [[nodiscard]] bool consumerEnabled() const
  {
    return m_consumerEnabled.load(std::memory_order_relaxed);
  }

  /**
   * @brief Enables or disables frame processing.
   */
  void setConsumerEnabled(const bool enabled)
  {
    m_consumerEnabled.store(enabled, std::memory_order_relaxed);
  }

  /**
   * @brief Items discarded because the queue was full, since this consumer was built (spec 0144).
   *        Pulled at 1 Hz by the loss sample and the Problem Center; nothing is emitted for a drop.
   */
  [[nodiscard]] std::uint64_t queueOverruns() const noexcept
  {
    return m_queueOverruns.load(std::memory_order_relaxed);
  }

protected:
  /**
   * @brief Factory method to create the worker object.
   */
  virtual FrameConsumerWorkerBase* createWorker() = 0;

  /**
   * @brief Enqueues a data item for processing on the worker thread. A full queue discards the
   *        item and counts it, on that branch only: the path that enqueues gains nothing.
   */
  void enqueueData(const T& item)
  {
    if (!m_consumerEnabled.load(std::memory_order_relaxed))
      return;

    if (!m_pendingQueue.try_enqueue(item)) [[unlikely]] {
      m_queueOverruns.fetch_add(1, std::memory_order_relaxed);
      return;
    }

    const auto size = m_queueSize.fetch_add(1, std::memory_order_relaxed) + 1;
    if (size >= m_config.flushThreshold)
      requestFlush();
  }

  /**
   * @brief Threshold trigger for a consumer's SECOND producer lane (the historian's raw-byte
   *        queue): its backlog shares this facade's flush post instead of waiting for the 1 Hz
   *        timer, which is what let the raw lane truncate above ~1000 chunks/s (B2).
   */
  void noteSecondaryEnqueued(std::size_t pending)
  {
    if (pending < m_config.flushThreshold)
      return;

    requestFlush();
  }

private:
  /**
   * @brief Posts one processData wake-up per drain cycle. Past the threshold EVERY enqueue used to
   *        post a QMetaCallEvent from the pipeline thread -- a heap allocation on the publish path
   *        and an unbounded worker event queue while the worker was fsync-bound (B8).
   */
  void requestFlush()
  {
    if (!m_worker) [[unlikely]]
      return;

    if (m_worker->markFlushPosted())
      return;

    QMetaObject::invokeMethod(
      m_worker, &FrameConsumerWorkerBase::processData, Qt::QueuedConnection);
  }

protected:
  static constexpr std::size_t kCacheLine = 64;

  FrameConsumerConfig m_config;
  moodycamel::ReaderWriterQueue<T> m_pendingQueue;
  alignas(kCacheLine) std::atomic<bool> m_consumerEnabled;
  alignas(kCacheLine) std::atomic<size_t> m_queueSize;
  QThread m_workerThread;
  FrameConsumerWorkerBase* m_worker;
  QTimer* m_timer;
  std::atomic<std::uint64_t> m_queueOverruns;
};

}  // namespace DataModel
