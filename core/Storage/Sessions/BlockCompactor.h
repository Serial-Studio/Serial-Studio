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

#pragma once

#include <optional>
#include <QByteArray>
#include <QStringView>
#include <vector>

#include "Core/DataModel/DataBlock.h"
#include "Sessions/StreamBlockCodec.h"

namespace Sessions {

/**
 * @brief Merged rows never exceed the frame lane's own block cap (spec 0138), so no reader meets
 *        a frame-lane row larger than the ones a fast parsed source already records.
 */
inline constexpr qsizetype kMergedBlockSampleCap = 64;

/**
 * @brief The two per-session storage choices (spec 0138), latched when a session starts.
 */
struct StorageOptions {
  bool foldRepeats    = false;  ///< Merge slow blocks per drain and fold identical runs
  bool float32Samples = false;  ///< Store dense numeric columns as float32

  /**
   * @brief Whether a session recorded with these options can hold a non-plain row.
   */
  [[nodiscard]] bool isCompact() const noexcept { return foldRepeats || float32Samples; }
};

/**
 * @brief Parses the `--session-storage` value: `plain`, or `fold` and `float32` in any
 *        combination separated by commas. Returns nothing for any other text.
 */
[[nodiscard]] std::optional<StorageOptions> parseStorageOptions(QStringView text);

/**
 * @brief The run-wide `--session-storage` override, or nothing when the project decides.
 */
[[nodiscard]] std::optional<StorageOptions> storageOverride();

/**
 * @brief Sets or clears the run-wide override. Read by the recorder's worker when a session
 *        opens, so a change applies to the next session.
 */
void setStorageOverride(const std::optional<StorageOptions>& options);

/**
 * @brief The options a session opening now records with: the override when one is set, else the
 *        two keys of @p projectSnapshot (the recorder's serialized project, empty outside project
 *        mode, which reads as both off).
 */
[[nodiscard]] StorageOptions resolveStorageOptions(const QByteArray& projectSnapshot);

/**
 * @brief One `blocks` row ready to bind: the blobs in their declared layout plus the aggregates
 *        computed from the values the row will decode to.
 */
struct EncodedRow {
  int encoding       = kEncodingPlain;
  bool numeric       = true;
  double minValue    = 0.0;
  double maxValue    = 0.0;
  double sumValue    = 0.0;
  qint64 finiteCount = 0;
  QByteArray values;
  QByteArray rawValues;
  QByteArray texts;
  QByteArray rawTexts;
};

/**
 * @brief Encodes @p column of @p block as one row. With both options off the blobs are exactly the
 *        spec-0055 layout, so a session that never asked for compact storage records unchanged.
 */
[[nodiscard]] EncodedRow encodeBlockRow(const DataModel::DataBlock& block,
                                        const DataModel::BlockColumn& column,
                                        const StorageOptions& options);

/**
 * @brief Merges the slow (irregular) blocks of one recorder drain per source (spec 0138). Nothing
 *        is carried from one drain to the next, so a session boundary or a crash never finds
 *        samples the recorder was still holding. Worker-thread only.
 */
class BlockCompactor {
public:
  BlockCompactor();

  BlockCompactor(BlockCompactor&&)                 = delete;
  BlockCompactor(const BlockCompactor&)            = delete;
  BlockCompactor& operator=(BlockCompactor&&)      = delete;
  BlockCompactor& operator=(const BlockCompactor&) = delete;

  [[nodiscard]] std::vector<DataModel::DataBlockPtr> compact(
    const std::vector<DataModel::DataBlockPtr>& items);

private:
  struct OpenBlock {
    int sourceId = -1;
    DataModel::DataBlockPtr first;
    std::shared_ptr<DataModel::DataBlock> merged;
    std::vector<qint8> flags;
  };

  [[nodiscard]] OpenBlock* findOpen(int sourceId);
  void open(const DataModel::DataBlockPtr& block);
  void append(OpenBlock& entry, const DataModel::DataBlock& block);
  void close(OpenBlock& entry, std::vector<DataModel::DataBlockPtr>& out);

private:
  std::vector<OpenBlock> m_open;
};

}  // namespace Sessions
