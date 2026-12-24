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

#include "DataModel/FrameBuilder/DatasetFilterBank.h"

#include <cmath>
#include <limits>
#include <QCoreApplication>
#include <QJsonObject>

#include "Core/DataModel/Frame.h"
#include "Core/DataModel/ValueDecoder.h"
#include "Core/SSAssert.h"
#include "DataModel/Filters/FilterRegistry.h"

/**
 * @brief Stamp of a slot no reprocess pass has stepped yet; every real stamp is later.
 */
static constexpr qint64 kNeverRefiltered = std::numeric_limits<qint64>::min();

/**
 * @brief What a slot holds before its filter has taken a sample.
 */
static constexpr double kUnfedSample = std::numeric_limits<double>::quiet_NaN();

//--------------------------------------------------------------------------------------------------
// Construction and build
//--------------------------------------------------------------------------------------------------

/**
 * @brief Constructs an empty bank: no dataset is filtered until build() runs.
 */
DataModel::DatasetFilterBank::DatasetFilterBank() : m_failedCount(0) {}

/**
 * @brief True when no dataset of the last build has a running filter.
 */
bool DataModel::DatasetFilterBank::empty() const noexcept
{
  return m_slots.empty();
}

/**
 * @brief How many running filters stopped at the rate measured on the wire. Readable from any
 *        thread, so the Problem Center crosses into the pipeline only when there is something
 *        to fetch.
 */
int DataModel::DatasetFilterBank::failedCount() const noexcept
{
  return m_failedCount.load(std::memory_order_relaxed);
}

/**
 * @brief Rebuilds the bank from @p frame and stamps each dataset's slot, -1 where no filter
 *        runs. Must run on the project template BEFORE any per-source or pooled copy of it
 *        is made: the copies carry the slot, and one dataset has one filter state whichever
 *        copy a lane writes. A blank id is no filter; a refused one is kept as a problem.
 */
void DataModel::DatasetFilterBank::build(Frame& frame)
{
  m_slots.clear();
  m_refused.clear();
  m_failedCount.store(0, std::memory_order_relaxed);

  for (auto& group : frame.groups) {
    for (auto& dataset : group.datasets) {
      dataset.filterSlot = -1;
      const QString id   = dataset.filter.trimmed();
      if (id.isEmpty())
        continue;

      QString error;
      auto channel =
        makeFilterChannel(id, QJsonObject::fromVariantMap(dataset.filterParams), error);
      if (!channel) {
        m_refused.push_back({dataset.uniqueId, error});
        continue;
      }

      dataset.filterSlot = static_cast<int>(m_slots.size());
      m_slots.push_back({std::move(*channel),
                         kNeverRefiltered,
                         kUnfedSample,
                         kUnfedSample,
                         dataset.uniqueId,
                         false,
                         true});
    }
  }

  SS_ASSERT_LOG(m_slots.size() <= static_cast<std::size_t>(std::numeric_limits<int>::max()));
}

/**
 * @brief Clears every filter's state and rate measurement (a connection opening or closing);
 *        the slots and their buffers stay, so the datasets keep their stamps.
 */
void DataModel::DatasetFilterBank::reset() noexcept
{
  for (auto& slot : m_slots) {
    slot.channel.reset();
    slot.input        = kUnfedSample;
    slot.held         = kUnfedSample;
    slot.refilteredMs = kNeverRefiltered;
    slot.failed       = false;
    slot.fresh        = true;
  }

  m_failedCount.store(0, std::memory_order_relaxed);
}

//--------------------------------------------------------------------------------------------------
// Problems
//--------------------------------------------------------------------------------------------------

/**
 * @brief Lists the datasets whose filter is not running: the ones build() refused, then the
 *        ones whose parameters cannot work at the sample rate measured since (spec 0133 R15).
 */
std::vector<DataModel::DatasetFilterBank::Problem> DataModel::DatasetFilterBank::problems() const
{
  std::vector<Problem> list = m_refused;
  for (const auto& slot : m_slots) {
    if (!slot.channel.failed())
      continue;

    list.push_back({slot.uniqueId,
                    QCoreApplication::translate(
                      "DatasetFilters",
                      "The filter's parameters do not work at the sample rate measured on this "
                      "source. A cutoff or centre frequency must stay below half the sample "
                      "rate and well above zero, and a notch needs a higher quality factor "
                      "when its frequency is close to that half.")});
  }

  return list;
}

//--------------------------------------------------------------------------------------------------
// Per-sample filtering
//--------------------------------------------------------------------------------------------------

/**
 * @brief Writes a filtered number into @p dataset, value text included, in place. A value the
 *        filter returned as it came keeps the text the device sent.
 */
void DataModel::DatasetFilterBank::write(Dataset& dataset, double input, double output) noexcept
{
  if (output == input || std::isnan(input))
    return;

  dataset.numericValue = output;
  DataModel::render_number_in_place(dataset.value, output);
}

/**
 * @brief Runs @p dataset's filter on its current numeric value, a new sample stamped
 *        @p timestampMs by its source. A text value is left as it is and starts the filter
 *        over; a stale slot is left alone.
 */
void DataModel::DatasetFilterBank::filter(Dataset& dataset, qint64 timestampMs) noexcept
{
  const auto index = static_cast<std::size_t>(dataset.filterSlot);
  if (index >= m_slots.size()) [[unlikely]]
    return;

  Slot& slot = m_slots[index];
  if (!dataset.isNumeric) [[unlikely]] {
    restart(slot);
    return;
  }

  slot.input = dataset.numericValue;
  step(slot, timestampMs);
  write(dataset, slot.input, slot.held);
}

/**
 * @brief Makes @p slot's filter forget what it has seen, because its dataset now shows text:
 *        a reading that says "Disconnected" and then returns must start from its first new
 *        number, not blend with the values from before. The tuned rate is kept. A slot that
 *        took no sample since it last started over is left alone: one compare per frame.
 */
void DataModel::DatasetFilterBank::restart(Slot& slot) noexcept
{
  if (slot.fresh)
    return;

  slot.channel.restart();
  slot.input = kUnfedSample;
  slot.held  = kUnfedSample;
  slot.fresh = true;
}

/**
 * @brief Steps @p slot with its last sample and keeps the failed count in step with the
 *        channel, which changes only when a measured rate retunes it.
 */
void DataModel::DatasetFilterBank::step(Slot& slot, qint64 timestampMs) noexcept
{
  slot.fresh = false;
  slot.held  = slot.channel.step(slot.input, timestampMs);
  if (slot.channel.failed() == slot.failed) [[likely]]
    return;

  slot.failed = !slot.failed;
  m_failedCount.fetch_add(slot.failed ? 1 : -1, std::memory_order_relaxed);
}

/**
 * @brief Steps @p dataset's filter with the sample it took last: a change-driven transform
 *        that was skipped left the same value standing for another frame, and a filter that
 *        works in time has to see it or it stops halfway to that value.
 */
void DataModel::DatasetFilterBank::repeat(Dataset& dataset, qint64 timestampMs) noexcept
{
  const auto index = static_cast<std::size_t>(dataset.filterSlot);
  if (index >= m_slots.size() || !dataset.isNumeric) [[unlikely]]
    return;

  Slot& slot = m_slots[index];
  if (std::isnan(slot.input))
    return;

  step(slot, timestampMs);
  write(dataset, dataset.numericValue, slot.held);
}

/**
 * @brief The reprocess pass's twin of filter(): a computed dataset's recomputed value is a
 *        new sample, stepped once per stamp because a refresh visits two copies of the slot (a
 *        later value at that stamp is kept as the sample to repeat), and text starts its filter
 *        over. A channel-fed one gets the value the filter last produced: its copy here is the
 *        sample already seen, or a text its source has since replaced, so it restarts nothing.
 */
void DataModel::DatasetFilterBank::refilter(Dataset& dataset, qint64 timestampMs) noexcept
{
  const auto index = static_cast<std::size_t>(dataset.filterSlot);
  if (index >= m_slots.size()) [[unlikely]]
    return;

  Slot& slot = m_slots[index];
  if (!dataset.isNumeric) [[unlikely]] {
    if (dataset.virtual_)
      restart(slot);

    return;
  }

  if (dataset.virtual_ && timestampMs > slot.refilteredMs) {
    slot.refilteredMs = timestampMs;
    filter(dataset, timestampMs);
    return;
  }

  if (dataset.virtual_)
    slot.input = dataset.numericValue;

  if (std::isnan(slot.held))
    return;

  write(dataset, dataset.numericValue, slot.held);
}

/**
 * @brief The reprocess pass's twin of repeat(), for a computed dataset whose change-driven
 *        transform was skipped: it steps once per stamp, like refilter(), and a second copy of
 *        the dataset takes the held value. A channel-fed dataset is left alone, because only
 *        its source's frames are samples.
 */
void DataModel::DatasetFilterBank::repeatReprocessed(Dataset& dataset, qint64 timestampMs) noexcept
{
  const auto index = static_cast<std::size_t>(dataset.filterSlot);
  if (index >= m_slots.size() || !dataset.isNumeric || !dataset.virtual_) [[unlikely]]
    return;

  Slot& slot = m_slots[index];
  if (std::isnan(slot.input))
    return;

  if (timestampMs > slot.refilteredMs) {
    slot.refilteredMs = timestampMs;
    step(slot, timestampMs);
  }

  write(dataset, dataset.numericValue, slot.held);
}
