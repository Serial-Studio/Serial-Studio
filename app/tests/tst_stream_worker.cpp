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

#include <atomic>
#include <chrono>
#include <functional>
#include <QJsonObject>
#include <QTest>
#include <vector>

#include "DataModel/Filters/FilterRegistry.h"
#include "DataModel/FrameBuilder.h"
#include "IO/StreamWorker.h"

/**
 * StreamWorker.cpp references these FrameBuilder members when a frame builder is injected; every
 * suite construction passes the default nullptr, so the calls never execute here. Defining them as
 * stubs satisfies the linker without dragging FrameBuilder.cpp's dependency web into the lean test
 * tier (they are the only FrameBuilder symbols this link set may reference; the table-API scan the
 * worker runs is header-only for the same reason).
 */
void DataModel::FrameBuilder::injectTableApiLua(lua_State*) {}

void DataModel::FrameBuilder::injectTableApiJS(QJSEngine*) {}

void DataModel::FrameBuilder::installTableApiNamesLua(lua_State*) {}

void DataModel::FrameBuilder::installTableApiNames(QJSEngine*) {}

void DataModel::FrameBuilder::releaseTableApiUser() {}

using DataModel::DataBlockPtr;
using IO::SampleBlock;
using IO::SampleBlockPtr;
using IO::StreamChannelConfig;
using IO::StreamConfig;
using IO::StreamProcessor;
using IO::StreamWorker;

/**
 * @brief Minimal concrete HAL driver used to feed the worker's block signal.
 */
class StubDriver : public IO::HAL_Driver {
  Q_OBJECT

public:
  void close() override {}

  [[nodiscard]] bool isOpen() const noexcept override { return true; }

  [[nodiscard]] bool isReadable() const noexcept override { return true; }

  [[nodiscard]] bool isWritable() const noexcept override { return false; }

  [[nodiscard]] bool isStreamCapable() const noexcept override { return true; }

  [[nodiscard]] bool configurationOk() const noexcept override { return true; }

  [[nodiscard]] qint64 write(const QByteArray&) override { return -1; }

  [[nodiscard]] bool open(const QIODevice::OpenMode) override { return true; }

  [[nodiscard]] QList<IO::DriverProperty> driverProperties() const override { return {}; }

public slots:

  void setDriverProperty(const QString&, const QVariant&) override {}

public:
  void feed(const SampleBlockPtr& block) { publishSampleBlock(block); }
};

/**
 * @brief Builds a mono block of @p values at 48 kHz starting at a fixed epoch.
 */
static SampleBlockPtr makeBlock(const std::vector<float>& values)
{
  auto block      = std::make_shared<SampleBlock>();
  block->channels = 1;
  block->frames   = static_cast<qsizetype>(values.size());
  block->samples  = values;
  block->t0       = SampleBlock::SteadyTimePoint(std::chrono::seconds(1));
  block->dt       = std::chrono::nanoseconds(1'000'000'000 / 48'000);
  return block;
}

/**
 * @brief Builds a one-channel stream config with optional transform code and FFT.
 */
static StreamConfig makeConfig(const QString& transform = QString(),
                               int language             = 1,
                               int fftSamples           = 0)
{
  StreamConfig config;
  config.sourceId   = 0;
  config.channels   = 1;
  config.sampleRate = 48000.0;

  StreamChannelConfig channel;
  channel.uniqueId          = 7;
  channel.channel           = 0;
  channel.plot              = true;
  channel.fft               = fftSamples > 0;
  channel.fftSamples        = fftSamples;
  channel.transformCode     = transform;
  channel.transformLanguage = language;
  config.datasets.push_back(channel);
  return config;
}

/**
 * @brief Collects the blocks a worker publishes. Since spec 0055 D8 the worker owns no display
 *        ring: it emits blockReady on its own thread, so the connection is queued and
 *        QTest::qWait pumps the blocks onto the test thread.
 */
class BlockCollector : public QObject {
  Q_OBJECT

public:
  explicit BlockCollector(StreamWorker& worker)
  {
    connect(
      worker.processor(),
      &StreamProcessor::blockReady,
      this,
      [this](const DataBlockPtr& block) {
        if (block)
          m_blocks.push_back(block);
      },
      Qt::QueuedConnection);
  }

  [[nodiscard]] const std::vector<DataBlockPtr>& blocks() const noexcept { return m_blocks; }

  /**
   * @brief Last sample of the first column across every collected block, or 0 when none arrived.
   */
  [[nodiscard]] double latest() const
  {
    for (auto it = m_blocks.rbegin(); it != m_blocks.rend(); ++it) {
      const auto& block = **it;
      if (block.columns.empty() || block.samples <= 0)
        continue;

      return block.columns.front().values[static_cast<std::size_t>(block.samples - 1)];
    }

    return 0.0;
  }

private:
  std::vector<DataBlockPtr> m_blocks;
};

/**
 * @brief Builds a four-sample mono block whose samples all equal @p index, stamped 10 ms after
 *        the one before it, so a published block names the arrival it came from.
 */
static SampleBlockPtr makeStampedBlock(int index)
{
  auto block      = std::make_shared<SampleBlock>();
  block->channels = 1;
  block->frames   = 4;
  block->samples  = std::vector<float>(4, static_cast<float>(index));
  block->t0       = SampleBlock::SteadyTimePoint(std::chrono::milliseconds(1000 + 10 * index));
  block->dt       = std::chrono::nanoseconds(1'000'000'000 / 48'000);
  return block;
}

/**
 * @brief Capture time of makeStampedBlock(@p index), in nanoseconds.
 */
static qint64 stampNs(int index)
{
  return std::chrono::nanoseconds(std::chrono::milliseconds(1000 + 10 * index)).count();
}

/**
 * @brief Builds a stream config with @p channels plain datasets on one source.
 */
static StreamConfig makeWideConfig(int channels)
{
  StreamConfig config = makeConfig();
  config.channels     = channels;
  config.datasets.clear();
  for (int i = 0; i < channels; ++i) {
    StreamChannelConfig channel;
    channel.uniqueId = 100 + i;
    channel.channel  = i;
    config.datasets.push_back(channel);
  }

  return config;
}

/**
 * @brief Drives a processor on the test thread and re-enters it from its own blockReady signal,
 *        the way a transform's data-table call lets the next driver block in while one is still
 *        in flight (spec 0139). Records what each published block carried and keeps the block
 *        itself only when asked, because a kept block pins its pool slot.
 */
class ReentrantFeed : public QObject {
  Q_OBJECT

public:
  struct Seen {
    quint64 number;
    double first;
    qint64 t0Ns;
  };

  explicit ReentrantFeed(StreamProcessor& processor)
    : m_processor(processor), m_keep(false), m_perEmit(0), m_next(0)
  {
    connect(
      &processor,
      &StreamProcessor::blockReady,
      this,
      [this](const DataBlockPtr& block) { onBlock(block); },
      Qt::DirectConnection);
  }

  [[nodiscard]] const std::vector<Seen>& seen() const noexcept { return m_seen; }

  void keepBlocks() { m_keep = true; }

  void releaseBlocks() { m_kept.clear(); }

  void runOnce(std::function<void()> hook) { m_hook = std::move(hook); }

  /**
   * @brief Queues blocks @p from to @p to (inclusive); @p perEmit of them are fed from inside
   *        each published block.
   */
  void queue(int from, int to, std::size_t perEmit)
  {
    for (int i = from; i <= to; ++i)
      m_pending.push_back(makeStampedBlock(i));

    m_perEmit = perEmit;
  }

private:
  void onBlock(const DataBlockPtr& block)
  {
    if (!block || block->columns.empty())
      return;

    const qint64 t0 =
      std::chrono::duration_cast<std::chrono::nanoseconds>(block->t0.time_since_epoch()).count();
    m_seen.push_back({block->blockNumber, block->columns.front().values[0], t0});
    if (m_keep)
      m_kept.push_back(block);

    if (m_hook) {
      const auto hook = std::move(m_hook);
      m_hook          = nullptr;
      hook();
    }

    for (std::size_t i = 0; i < m_perEmit && m_next < m_pending.size(); ++i)
      m_processor.onSampleBlock(m_pending[m_next++]);
  }

private:
  StreamProcessor& m_processor;
  bool m_keep;
  std::size_t m_perEmit;
  std::size_t m_next;
  std::vector<Seen> m_seen;
  std::vector<DataBlockPtr> m_kept;
  std::vector<SampleBlockPtr> m_pending;
  std::function<void()> m_hook;
};

/**
 * @brief Unit coverage for the stream worker: teardown ordering (the repo's recurring crash
 *        class), impulse survival through the display path (AC9 logic tier), transforms, and the
 *        Safe-mode runaway abort (AC8/AC17 logic tier).
 */
class TestStreamWorker : public QObject {
  Q_OBJECT

private slots:
  void teardownJoinsAndIsIdempotent();
  void impulseSurvivesDisplayPath();
  void blockTransformApplies();
  void perSampleTransformApplies();
  void safeModeAbortsRunawayTransform();
  void jsRunawayBlockTransformTimesOut();
  void jsRunawayPerSampleTransformTimesOut();
  void outOfRangeChannelClearsItsColumn();
  void fftWindowPublishedWhenFilled();
  void filterRunsAfterTheTransform();
  void aBlockArrivingMidFlightIsPublishedNext();
  void aBlockArrivingDuringTheDrainKeepsItsPlace();
  void aFullHoldDiscardsTheNewestAndCountsIt();
  void aPausedSourceHoldsNothing();
  void teardownDuringAWaitDropsTheHeldBlocks();
  void aStopRequestDuringAWaitDropsTheHeldBlocks();
  void aConsumerHoldingBlocksCostsNone();
  void anExhaustedPoolCountsTheBlockAndRecovers();
  void thePoolIsSizedFromTheBudget();
  void aBacklogPastOnePassIsFinishedInOrder();
};

/**
 * @brief stop() joins the thread, twice in a row, and destruction after stop is clean.
 */
void TestStreamWorker::teardownJoinsAndIsIdempotent()
{
  StubDriver driver;
  auto worker = std::make_unique<StreamWorker>(&driver, makeConfig());

  driver.feed(makeBlock({1.0f, 2.0f, 3.0f}));
  QTest::qWait(100);

  worker->stop();
  QVERIFY(!worker->abandoned());
  worker->stop();
  QVERIFY(!worker->abandoned());
  worker.reset();
}

/**
 * @brief A single-sample impulse in a long block must reach the published samples (R11).
 */
void TestStreamWorker::impulseSurvivesDisplayPath()
{
  StubDriver driver;
  StreamWorker worker(&driver, makeConfig());

  BlockCollector collector(worker);

  std::vector<float> samples(4800, 0.0f);
  samples[2400] = 100.0f;
  driver.feed(makeBlock(samples));

  bool found = false;
  for (int i = 0; i < 100 && !found; ++i) {
    QTest::qWait(20);
    for (const auto& block : collector.blocks())
      for (const auto& column : block->columns)
        for (qsizetype k = 0; k < block->samples; ++k)
          if (qFuzzyCompare(column.values[static_cast<std::size_t>(k)], 100.0))
            found = true;
  }

  QVERIFY2(found, "impulse peak never reached the published samples");
  worker.stop();
}

/**
 * @brief transform_block output replaces the samples (latest value reflects the transform).
 */
void TestStreamWorker::blockTransformApplies()
{
  const QString code = QStringLiteral("function transform_block(samples, info)\n"
                                      "  for i = 1, info.count do\n"
                                      "    samples[i] = samples[i] * 2\n"
                                      "  end\n"
                                      "  return samples\n"
                                      "end\n");

  StubDriver driver;
  StreamWorker worker(&driver, makeConfig(code));
  BlockCollector collector(worker);

  driver.feed(makeBlock({1.0f, 2.0f, 21.0f}));

  double latest = 0.0;
  for (int i = 0; i < 100 && latest == 0.0; ++i) {
    QTest::qWait(20);
    latest = collector.latest();
  }

  QCOMPARE(latest, 42.0);
  worker.stop();
}

/**
 * @brief The per-sample transform(value) fallback runs at full rate when no block form exists.
 */
void TestStreamWorker::perSampleTransformApplies()
{
  const QString code = QStringLiteral("function transform(value)\n"
                                      "  return value + 1\n"
                                      "end\n");

  StubDriver driver;
  StreamWorker worker(&driver, makeConfig(code));
  BlockCollector collector(worker);

  driver.feed(makeBlock({1.0f, 2.0f, 3.0f}));

  double latest = 0.0;
  for (int i = 0; i < 100 && latest == 0.0; ++i) {
    QTest::qWait(20);
    latest = collector.latest();
  }

  QCOMPARE(latest, 4.0);
  worker.stop();
}

/**
 * @brief Safe mode: a `while true` block transform is aborted by the watchdog, the block falls
 *        back to raw samples, and the error is counted (AC8 logic tier).
 */
void TestStreamWorker::safeModeAbortsRunawayTransform()
{
  const QString code = QStringLiteral("function transform_block(samples, info)\n"
                                      "  while true do end\n"
                                      "end\n");

  auto config        = makeConfig(code);
  config.luaFastMode = false;

  StubDriver driver;
  StreamWorker worker(&driver, config);
  BlockCollector collector(worker);

  driver.feed(makeBlock({5.0f, 6.0f, 7.0f}));

  double latest = 0.0;
  for (int i = 0; i < 200 && latest == 0.0; ++i) {
    QTest::qWait(25);
    latest = collector.latest();
  }

  QCOMPARE(latest, 7.0);
  QVERIFY(worker.processor() != nullptr);
  QVERIFY(worker.processor()->transformErrorCount() >= 1);
  worker.stop();
  QVERIFY(!worker.abandoned());
}

/**
 * @brief JS parity with Safe-mode Lua (A1): a `while(true)` transform_block is interrupted
 *        off-thread, the block falls back to the source's own samples, and the timeout is counted
 *        for the 1 Hz diagnostics pull. Before the fix this pinned the worker thread forever.
 */
void TestStreamWorker::jsRunawayBlockTransformTimesOut()
{
  const QString code = QStringLiteral("function transform_block(samples, info) {\n"
                                      "  while (true) {}\n"
                                      "}\n");

  StubDriver driver;
  StreamWorker worker(&driver, makeConfig(code, SerialStudio::JavaScript));
  BlockCollector collector(worker);

  driver.feed(makeBlock({5.0f, 6.0f, 7.0f}));

  double latest = 0.0;
  for (int i = 0; i < 200 && latest == 0.0; ++i) {
    QTest::qWait(25);
    latest = collector.latest();
  }

  QCOMPARE(latest, 7.0);
  QVERIFY(worker.processor() != nullptr);
  QVERIFY(worker.processor()->transformTimeoutCount() >= 1);
  QVERIFY(worker.processor()->transformErrorCount() >= 1);
  worker.stop();
  QVERIFY(!worker.abandoned());
}

/**
 * @brief The per-sample JS lane is armed once for the whole pass, so a runaway transform(value)
 *        aborts within one budget rather than per sample, and the block falls back to raw.
 */
void TestStreamWorker::jsRunawayPerSampleTransformTimesOut()
{
  const QString code = QStringLiteral("function transform(value) {\n"
                                      "  while (true) {}\n"
                                      "}\n");

  StubDriver driver;
  StreamWorker worker(&driver, makeConfig(code, SerialStudio::JavaScript));
  BlockCollector collector(worker);

  driver.feed(makeBlock({5.0f, 6.0f, 7.0f}));

  double latest = 0.0;
  for (int i = 0; i < 200 && latest == 0.0; ++i) {
    QTest::qWait(25);
    latest = collector.latest();
  }

  QCOMPARE(latest, 7.0);
  QVERIFY(worker.processor()->transformTimeoutCount() >= 1);
  worker.stop();
  QVERIFY(!worker.abandoned());
}

/**
 * @brief A block that does not carry the configured channel clears that column instead of
 *        republishing the previous block's samples (A12): the widget must go quiet, not freeze on
 *        a stale value that looks live.
 */
void TestStreamWorker::outOfRangeChannelClearsItsColumn()
{
  auto config                = makeConfig();
  config.channels            = 4;
  config.datasets[0].channel = 3;

  StubDriver driver;
  StreamWorker worker(&driver, config);
  BlockCollector collector(worker);

  auto wide      = std::make_shared<SampleBlock>();
  wide->channels = 4;
  wide->frames   = 2;
  wide->samples  = {0.0f, 0.0f, 0.0f, 11.0f, 0.0f, 0.0f, 0.0f, 22.0f};
  wide->t0       = SampleBlock::SteadyTimePoint(std::chrono::seconds(1));
  wide->dt       = std::chrono::nanoseconds(1'000'000'000 / 48'000);
  driver.feed(wide);

  double latest = 0.0;
  for (int i = 0; i < 100 && latest == 0.0; ++i) {
    QTest::qWait(20);
    latest = collector.latest();
  }

  QCOMPARE(latest, 22.0);

  const std::size_t before = collector.blocks().size();
  driver.feed(makeBlock({33.0f, 44.0f}));
  for (int i = 0; i < 100 && collector.blocks().size() == before; ++i)
    QTest::qWait(20);

  QVERIFY(collector.blocks().size() > before);
  QCOMPARE(collector.latest(), 0.0);
  worker.stop();
}

/**
 * @brief Once the FFT ring fills, updates carry a full linearized window of the newest samples.
 */
void TestStreamWorker::fftWindowPublishedWhenFilled()
{
  StubDriver driver;
  StreamWorker worker(&driver, makeConfig(QString(), 1, 8));
  BlockCollector collector(worker);

  driver.feed(makeBlock({1, 2, 3, 4, 5, 6, 7, 8, 9, 10}));

  std::vector<double> window;
  for (int i = 0; i < 100 && window.empty(); ++i) {
    QTest::qWait(20);
    for (const auto& block : collector.blocks())
      if (!block->columns.empty() && !block->columns.front().fftWindow.empty())
        window = block->columns.front().fftWindow;
  }

  QCOMPARE(window.size(), std::size_t(8));
  QCOMPARE(window.front(), 3.0);
  QCOMPARE(window.back(), 10.0);
  worker.stop();
}

/**
 * @brief A filtered channel publishes what a bare filter tuned to the source's rate produces
 *        from the transformed samples, block after block (spec 0133 R6): the filter runs after
 *        the transform and keeps its state across blocks.
 */
void TestStreamWorker::filterRunsAfterTheTransform()
{
  const QString code = QStringLiteral("function transform(value)\n"
                                      "  return value * 2\n"
                                      "end\n");

  StreamConfig config            = makeConfig(code);
  config.datasets.front().filter = QStringLiteral("low_pass");
  config.datasets.front().filterParams.insert(QStringLiteral("cutoff"), 2000.0);
  config.datasets.front().filterParams.insert(QStringLiteral("order"), 3);

  QString error;
  auto reference = DataModel::makeFilterChannel(
    QStringLiteral("low_pass"),
    QJsonObject{
      {QStringLiteral("cutoff"), 2000.0},
      { QStringLiteral("order"),      3}
  },
    error);
  if (!reference.has_value())
    QSKIP("the filter catalog is not compiled into this build");

  reference->setRate(48000.0);

  StubDriver driver;
  StreamWorker worker(&driver, config);
  BlockCollector collector(worker);

  std::vector<double> expected;
  for (int b = 0; b < 3; ++b) {
    std::vector<float> samples(256);
    for (int n = 0; n < 256; ++n)
      samples[static_cast<std::size_t>(n)] = static_cast<float>(((b * 256 + n) * 37) % 17) - 8.0f;

    for (const float sample : samples)
      expected.push_back(reference->step(2.0 * static_cast<double>(sample)));

    driver.feed(makeBlock(samples));
  }

  for (int i = 0; i < 100 && collector.blocks().size() < 3; ++i)
    QTest::qWait(20);

  QCOMPARE(collector.blocks().size(), std::size_t(3));

  std::size_t at = 0;
  for (const auto& block : collector.blocks()) {
    QCOMPARE(block->samples, qsizetype(256));
    for (qsizetype k = 0; k < block->samples; ++k, ++at) {
      const double got = block->columns.front().values[static_cast<std::size_t>(k)];
      QVERIFY2(std::abs(got - expected[at]) <= 1e-9 * std::max(1.0, std::abs(expected[at])),
               qPrintable(QString::number(at)));
    }
  }

  worker.stop();
}

/**
 * @brief A block delivered while the one before it is still being processed is published right
 *        after it, with the next block number and its own capture time, and nothing is lost
 *        (spec 0139 AC1).
 */
void TestStreamWorker::aBlockArrivingMidFlightIsPublishedNext()
{
  StreamProcessor processor(makeConfig());
  ReentrantFeed feed(processor);
  feed.queue(1, 1, 1);

  processor.onSampleBlock(makeStampedBlock(0));

  const auto& seen = feed.seen();
  QCOMPARE(seen.size(), std::size_t(2));
  QCOMPARE(seen[0].number, quint64(1));
  QCOMPARE(seen[0].first, 0.0);
  QCOMPARE(seen[1].number, quint64(2));
  QCOMPARE(seen[1].first, 1.0);
  QCOMPARE(seen[1].t0Ns, stampNs(1));
  QCOMPARE(processor.lostBlockCount(), quint64(0));
}

/**
 * @brief A block delivered while a held block is being processed queues behind it: order and
 *        numbering hold across the drain (spec 0139 AC2).
 */
void TestStreamWorker::aBlockArrivingDuringTheDrainKeepsItsPlace()
{
  StreamProcessor processor(makeConfig());
  ReentrantFeed feed(processor);
  feed.queue(1, 2, 1);

  processor.onSampleBlock(makeStampedBlock(0));

  const auto& seen = feed.seen();
  QCOMPARE(seen.size(), std::size_t(3));
  for (std::size_t i = 0; i < seen.size(); ++i) {
    QCOMPARE(seen[i].number, quint64(i + 1));
    QCOMPARE(seen[i].first, static_cast<double>(i));
    QCOMPARE(seen[i].t0Ns, stampNs(static_cast<int>(i)));
  }

  QCOMPARE(processor.lostBlockCount(), quint64(0));
}

/**
 * @brief More arrivals than the hold takes during one wait: the first ones are published in
 *        order and the excess is counted, never processed out of turn (spec 0139 AC3).
 */
void TestStreamWorker::aFullHoldDiscardsTheNewestAndCountsIt()
{
  const int capacity = static_cast<int>(IO::kDeferredBlockSlots);
  const int excess   = 5;

  StreamProcessor processor(makeConfig());
  ReentrantFeed feed(processor);
  feed.queue(1, capacity + excess, static_cast<std::size_t>(capacity + excess));

  processor.onSampleBlock(makeStampedBlock(0));

  const auto& seen = feed.seen();
  QCOMPARE(seen.size(), static_cast<std::size_t>(capacity + 1));
  for (std::size_t i = 0; i < seen.size(); ++i) {
    QCOMPARE(seen[i].number, quint64(i + 1));
    QCOMPARE(seen[i].first, static_cast<double>(i));
  }

  QCOMPARE(processor.lostBlockCount(), quint64(excess));
}

/**
 * @brief A block that arrives after the session was paused is not held for later, even when
 *        another block is in flight (spec 0139 AC4).
 */
void TestStreamWorker::aPausedSourceHoldsNothing()
{
  std::atomic<bool> paused(false);
  StreamProcessor processor(makeConfig(), &paused);
  ReentrantFeed feed(processor);
  feed.runOnce([&paused] { paused.store(true); });
  feed.queue(1, 1, 1);

  processor.onSampleBlock(makeStampedBlock(0));
  QCOMPARE(feed.seen().size(), std::size_t(1));

  paused.store(false);
  processor.onSampleBlock(makeStampedBlock(2));

  const auto& seen = feed.seen();
  QCOMPARE(seen.size(), std::size_t(2));
  QCOMPARE(seen[1].number, quint64(2));
  QCOMPARE(seen[1].first, 2.0);
  QCOMPARE(processor.lostBlockCount(), quint64(0));
}

/**
 * @brief A teardown requested while a block is in flight discards the blocks held behind it,
 *        uncounted, and the ones that arrive after the request; none runs after the engines are
 *        gone, and the processor still takes the next block (spec 0139 AC4).
 */
void TestStreamWorker::teardownDuringAWaitDropsTheHeldBlocks()
{
  StreamProcessor processor(makeConfig());
  ReentrantFeed feed(processor);
  feed.runOnce([&processor] {
    processor.onSampleBlock(makeStampedBlock(1));
    processor.teardownEngines();
  });
  feed.queue(2, 2, 1);

  processor.onSampleBlock(makeStampedBlock(0));
  QCOMPARE(feed.seen().size(), std::size_t(1));
  QCOMPARE(processor.lostBlockCount(), quint64(0));

  processor.onSampleBlock(makeStampedBlock(3));

  const auto& seen = feed.seen();
  QCOMPARE(seen.size(), std::size_t(2));
  QCOMPARE(seen[1].number, quint64(2));
  QCOMPARE(seen[1].first, 3.0);
}

/**
 * @brief A stop requested while a block is in flight ends the drain at once: the block held
 *        behind it and the one that arrives after the request are discarded, uncounted, so
 *        joining the worker never waits on a backlog.
 */
void TestStreamWorker::aStopRequestDuringAWaitDropsTheHeldBlocks()
{
  StreamProcessor processor(makeConfig());
  ReentrantFeed feed(processor);
  feed.runOnce([&processor] {
    processor.onSampleBlock(makeStampedBlock(1));
    processor.requestStop();
  });
  feed.queue(2, 2, 1);

  processor.onSampleBlock(makeStampedBlock(0));

  QCOMPARE(feed.seen().size(), std::size_t(1));
  QCOMPARE(feed.seen().front().first, 0.0);
  QCOMPARE(processor.lostBlockCount(), quint64(0));
}

/**
 * @brief A consumer that still holds a hundred published blocks, as a stalled dashboard or
 *        pipeline does, costs the next block nothing (spec 0139 AC5).
 */
void TestStreamWorker::aConsumerHoldingBlocksCostsNone()
{
  StreamProcessor processor(makeConfig());
  ReentrantFeed feed(processor);
  feed.keepBlocks();

  for (int i = 0; i <= 100; ++i)
    processor.onSampleBlock(makeStampedBlock(i));

  const auto& seen = feed.seen();
  QCOMPARE(seen.size(), std::size_t(101));
  QCOMPARE(seen.back().number, quint64(101));
  QCOMPARE(seen.back().first, 100.0);
  QCOMPARE(processor.lostBlockCount(), quint64(0));
}

/**
 * @brief With every block the budget allows held by a consumer, the next one is counted lost;
 *        once the consumer lets go, the block after that is published (spec 0139 AC6).
 */
void TestStreamWorker::anExhaustedPoolCountsTheBlockAndRecovers()
{
  const StreamConfig config = makeConfig();
  const int pool_slots      = static_cast<int>(StreamProcessor::blockPoolSlotsFor(config));

  StreamProcessor processor(config);
  ReentrantFeed feed(processor);
  feed.keepBlocks();

  for (int i = 0; i < pool_slots; ++i)
    processor.onSampleBlock(makeStampedBlock(i));

  QCOMPARE(feed.seen().size(), static_cast<std::size_t>(pool_slots));
  QCOMPARE(processor.lostBlockCount(), quint64(0));

  processor.onSampleBlock(makeStampedBlock(pool_slots));
  QCOMPARE(feed.seen().size(), static_cast<std::size_t>(pool_slots));
  QCOMPARE(processor.lostBlockCount(), quint64(1));

  feed.releaseBlocks();
  processor.onSampleBlock(makeStampedBlock(pool_slots + 1));

  const auto& seen = feed.seen();
  QCOMPARE(seen.size(), static_cast<std::size_t>(pool_slots + 1));
  QCOMPARE(seen.back().first, static_cast<double>(pool_slots + 1));
  QCOMPARE(processor.lostBlockCount(), quint64(1));
}

/**
 * @brief The pool takes as many blocks as the per-source budget pays for at a slot's full
 *        storage: the cap for a narrow stream, the floor for a wide one, the quotient between.
 */
void TestStreamWorker::thePoolIsSizedFromTheBudget()
{
  QCOMPARE(StreamProcessor::blockPoolSlotsFor(makeConfig()), IO::kBlockPoolSlots);
  QCOMPARE(StreamProcessor::blockPoolSlotsFor(makeWideConfig(64)), IO::kBlockPoolFloor);

  const std::size_t slotBytes = 8 * static_cast<std::size_t>(IO::kStreamBlockSampleCap) * 8;
  QCOMPARE(StreamProcessor::blockPoolSlotsFor(makeWideConfig(8)),
           IO::kBlockPoolBudgetBytes / slotBytes);

  StreamConfig empty = makeConfig();
  empty.datasets.clear();
  QCOMPARE(StreamProcessor::blockPoolSlotsFor(empty), IO::kBlockPoolFloor);
}

/**
 * @brief Two arrivals per processed block outrun the drain: it stops at its per-pass bound and
 *        continues from the event loop. Whatever is published is still in arrival order, and
 *        every block is either published or counted.
 */
void TestStreamWorker::aBacklogPastOnePassIsFinishedInOrder()
{
  const int total = 600;

  StreamProcessor processor(makeConfig());
  ReentrantFeed feed(processor);
  feed.queue(1, total, 2);

  processor.onSampleBlock(makeStampedBlock(0));
  QCOMPARE(feed.seen().size(), IO::kDeferredBlockSlots + 1);
  QVERIFY(quint64(feed.seen().size()) + processor.lostBlockCount() < quint64(total + 1));

  QTRY_COMPARE(quint64(feed.seen().size()) + processor.lostBlockCount(), quint64(total + 1));

  const auto& seen = feed.seen();
  QVERIFY(seen.size() > IO::kDeferredBlockSlots + 1);
  QVERIFY(processor.lostBlockCount() > 0);
  for (std::size_t i = 1; i < seen.size(); ++i) {
    QVERIFY(seen[i].first > seen[i - 1].first);
    QCOMPARE(seen[i].number, quint64(i + 1));
  }
}

QTEST_MAIN(TestStreamWorker)
#include "tst_stream_worker.moc"
