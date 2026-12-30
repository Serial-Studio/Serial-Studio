/*
 * Serial Studio - https://serial-studio.com/
 *
 * Copyright (C) 2020–2025 Alex Spataru <https://aspatru.com>
 *
 * This file is part of the proprietary features of Serial Studio and is
 * licensed under the Serial Studio Commercial License.
 *
 * Redistribution, modification, or use of this file in any form is permitted
 * only under the terms of a valid Serial Studio Commercial License obtained
 * from the author.
 *
 * This file must not be used or included in builds distributed under the
 * GNU General Public License (GPL) unless explicitly permitted by a
 * commercial agreement.
 *
 * For details, see:
 * https://github.com/Serial-Studio/Serial-Studio/blob/master/LICENSE.md
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

#include "UI/Widgets/ImageView.h"

#include <QColor>
#include <QImage>
#include <utility>

#include "API/HandlerContext.h"
#include "Core/SerialStudio.h"
#include "Core/SSAssert.h"
#include "IO/ConnectionManager.h"
#include "Sessions/Player.h"
#include "UI/Dashboard.h"
#include "UI/ImageProvider.h"
#include "UI/Widgets/ImageExport.h"

//--------------------------------------------------------------------------------------------------
// Image format magic bytes
//--------------------------------------------------------------------------------------------------

static const QByteArray kJpegStart("\xFF\xD8\xFF", 3);
static const QByteArray kPngStart("\x89\x50\x4E\x47\x0D\x0A\x1A\x0A", 8);
static const QByteArray kBmpStart("BM", 2);
static const QByteArray kWebpStart("RIFF", 4);
static const QByteArray kJpegEnd("\xFF\xD9", 2);
static const QByteArray kPngEnd("\x49\x45\x4E\x44\xAE\x42\x60\x82", 8);
static constexpr quint32 kMaxImageSize = 64 * 1024 * 1024;

//--------------------------------------------------------------------------------------------------
// ImageFrameReader
//--------------------------------------------------------------------------------------------------

/**
 * @brief Constructs an autodetect-mode reader.
 */
Widgets::ImageFrameReader::ImageFrameReader(QObject* parent)
  : QObject(parent), m_mode(DetectionMode::Autodetect), m_inFrame(false)
{}

/**
 * @brief Constructs a manual-mode reader with explicit start/end byte sequences.
 */
Widgets::ImageFrameReader::ImageFrameReader(QByteArray startSeq, QByteArray endSeq, QObject* parent)
  : QObject(parent)
  , m_mode(DetectionMode::Manual)
  , m_startSeq(std::move(startSeq))
  , m_endSeq(std::move(endSeq))
  , m_inFrame(false)
{}

/**
 * @brief Forgets the bytes held so far. Replay calls this when it jumps, because the bytes that
 *        follow are not the continuation of the ones before (spec 0150).
 */
void Widgets::ImageFrameReader::reset()
{
  m_accumulator.clear();
  m_inFrame = false;
}

/**
 * @brief Appends incoming bytes to the accumulator and dispatches to the active detection mode.
 */
void Widgets::ImageFrameReader::processData(const IO::CapturedDataPtr& data)
{
  SS_ASSERT(m_mode == DetectionMode::Autodetect || m_mode == DetectionMode::Manual, return);

  if (!data || data->data.isEmpty())
    return;

  // code-verify off
  m_accumulator.append(data->data);
  // code-verify on

  if (m_mode == DetectionMode::Autodetect)
    processAutodetect();
  else
    processManual();
}

/**
 * @brief Scans the accumulator for JPEG, PNG, BMP, and WebP magic bytes and
 *        emits @c frameReady() for each complete frame found.
 */
void Widgets::ImageFrameReader::processAutodetect()
{
  SS_ASSERT(m_mode == DetectionMode::Autodetect, return);
  SS_ASSERT(!m_accumulator.isEmpty(), return);

  constexpr int kMaxIterations = 10000;
  int iterations               = 0;
  while (iterations < kMaxIterations) {
    ++iterations;
    if (!m_inFrame && !seekToFrameStart())
      break;

    StepResult result = extractWebpFrame();
    if (result == StepResult::Continue)
      continue;

    if (result == StepResult::Break)
      break;

    result = extractBmpFrame();
    if (result == StepResult::Continue)
      continue;

    if (result == StepResult::Break)
      break;

    result = extractMarkerFrame();
    if (result == StepResult::Break)
      break;
  }

  if (iterations >= kMaxIterations) [[unlikely]]
    qWarning() << "[ImageView] Autodetect loop iteration limit reached";

  constexpr qsizetype kMaxAccumulator = 16 * 1024 * 1024;
  if (m_accumulator.size() > kMaxAccumulator) {
    m_accumulator.clear();
    m_inFrame = false;
  }
}

/**
 * @brief Trims to the earliest image-format magic bytes; returns false if absent.
 */
bool Widgets::ImageFrameReader::seekToFrameStart()
{
  qsizetype jpegPos = m_accumulator.indexOf(kJpegStart);
  qsizetype pngPos  = m_accumulator.indexOf(kPngStart);
  qsizetype bmpPos  = m_accumulator.indexOf(kBmpStart);
  qsizetype webpPos = m_accumulator.indexOf(kWebpStart);

  const bool webpMagicOk = webpPos >= 0 && m_accumulator.size() >= webpPos + 12
                        && m_accumulator[webpPos + 8] == 'W' && m_accumulator[webpPos + 9] == 'E'
                        && m_accumulator[webpPos + 10] == 'B' && m_accumulator[webpPos + 11] == 'P';
  if (!webpMagicOk)
    webpPos = -1;

  auto pickEarliest = [](qsizetype a, qsizetype b) {
    if (a >= 0 && (b < 0 || a <= b))
      return a;

    return b;
  };

  qsizetype startPos = pickEarliest(jpegPos, pngPos);
  startPos           = pickEarliest(startPos, bmpPos);
  startPos           = pickEarliest(startPos, webpPos);

  if (startPos < 0)
    return false;

  m_accumulator.remove(0, startPos);
  m_inFrame = true;
  return true;
}

/**
 * @brief Extracts a WebP frame from the accumulator front when present.
 */
Widgets::ImageFrameReader::StepResult Widgets::ImageFrameReader::extractWebpFrame()
{
  if (!(m_accumulator.startsWith(kWebpStart) && m_accumulator.size() >= 12
        && m_accumulator[8] == 'W' && m_accumulator[9] == 'E' && m_accumulator[10] == 'B'
        && m_accumulator[11] == 'P'))
    return StepResult::Unhandled;

  const auto* raw          = reinterpret_cast<const quint8*>(m_accumulator.constData());
  const quint32 chunkSize  = static_cast<quint32>(raw[4]) | (static_cast<quint32>(raw[5]) << 8)
                           | (static_cast<quint32>(raw[6]) << 16)
                           | (static_cast<quint32>(raw[7]) << 24);
  const qsizetype frameLen = 8 + static_cast<qsizetype>(chunkSize);

  if (chunkSize > kMaxImageSize) {
    m_accumulator.remove(0, 4);
    m_inFrame = false;
    return StepResult::Continue;
  }

  if (m_accumulator.size() < frameLen)
    return StepResult::Break;

  QByteArray frame = m_accumulator.left(frameLen);
  m_accumulator.remove(0, frameLen);
  m_inFrame = false;

  Q_EMIT frameReady(frame);
  return StepResult::Continue;
}

/**
 * @brief Extracts a BMP frame from the accumulator front when present.
 */
Widgets::ImageFrameReader::StepResult Widgets::ImageFrameReader::extractBmpFrame()
{
  if (!m_accumulator.startsWith(kBmpStart))
    return StepResult::Unhandled;

  if (m_accumulator.size() < 6)
    return StepResult::Break;

  const auto* raw  = reinterpret_cast<const quint8*>(m_accumulator.constData());
  const quint32 sz = static_cast<quint32>(raw[2]) | (static_cast<quint32>(raw[3]) << 8)
                   | (static_cast<quint32>(raw[4]) << 16) | (static_cast<quint32>(raw[5]) << 24);

  if (sz < 14 || sz > kMaxImageSize) {
    m_accumulator.remove(0, 2);
    m_inFrame = false;
    return StepResult::Continue;
  }

  if (m_accumulator.size() < static_cast<qsizetype>(sz))
    return StepResult::Break;

  QByteArray frame = m_accumulator.left(static_cast<qsizetype>(sz));
  m_accumulator.remove(0, static_cast<qsizetype>(sz));
  m_inFrame = false;

  Q_EMIT frameReady(frame);
  return StepResult::Continue;
}

/**
 * @brief Extracts a JPEG or PNG frame using its end-of-image marker.
 */
Widgets::ImageFrameReader::StepResult Widgets::ImageFrameReader::extractMarkerFrame()
{
  QByteArray endMarker;
  qsizetype endMarkerLen = 0;
  if (m_accumulator.startsWith(kJpegStart)) {
    endMarker    = kJpegEnd;
    endMarkerLen = kJpegEnd.size();
  } else if (m_accumulator.startsWith(kPngStart)) {
    endMarker    = kPngEnd;
    endMarkerLen = kPngEnd.size();
  } else {
    m_accumulator.clear();
    m_inFrame = false;
    return StepResult::Break;
  }

  qsizetype endPos = m_accumulator.indexOf(endMarker, 1);
  if (endPos < 0)
    return StepResult::Break;

  qsizetype frameLen = endPos + endMarkerLen;
  QByteArray frame   = m_accumulator.left(frameLen);
  m_accumulator.remove(0, frameLen);
  m_inFrame = false;

  Q_EMIT frameReady(frame);
  return StepResult::Continue;
}

/**
 * @brief Searches the accumulator for the user-supplied start/end sequences
 *        and emits @c frameReady() for each complete frame found.
 */
void Widgets::ImageFrameReader::processManual()
{
  SS_ASSERT(m_mode == DetectionMode::Manual, return);

  if (m_startSeq.isEmpty() || m_endSeq.isEmpty())
    return;

  constexpr int kMaxIterations = 10000;
  int iterations               = 0;
  while (iterations < kMaxIterations) {
    ++iterations;
    if (!m_inFrame) {
      qsizetype startPos = m_accumulator.indexOf(m_startSeq);
      if (startPos < 0)
        break;

      m_accumulator.remove(0, startPos + m_startSeq.size());
      m_inFrame = true;
    }

    qsizetype endPos = m_accumulator.indexOf(m_endSeq);
    if (endPos < 0)
      break;

    QByteArray frame = m_accumulator.left(endPos);
    m_accumulator.remove(0, endPos + m_endSeq.size());
    m_inFrame = false;

    if (!frame.isEmpty())
      Q_EMIT frameReady(frame);
  }

  if (iterations >= kMaxIterations) [[unlikely]]
    qWarning() << "[ImageView] Manual loop iteration limit reached";

  constexpr qsizetype kMaxAccumulator = 16 * 1024 * 1024;
  if (m_accumulator.size() > kMaxAccumulator) {
    m_accumulator.clear();
    m_inFrame = false;
  }
}

//--------------------------------------------------------------------------------------------------
// ImageView
//--------------------------------------------------------------------------------------------------

/**
 * @brief Constructs the ImageView widget model and wires the driver connection.
 */
Widgets::ImageView::ImageView(int index, QQuickItem* parent)
  : QQuickItem(parent)
  , m_connectionManager(API::handlerContext().connectionManager)
  , m_dashboard(UI::Dashboard::instance())
  , m_index(index)
  , m_groupId(-1)
  , m_sourceId(0)
  , m_frameCount(0)
  , m_imageWidth(0)
  , m_imageHeight(0)
  , m_exportEnabled(ImageExport::instance().exportEnabled())
  , m_replayFlushQueued(false)
  , m_primaryColor(Qt::black)
  , m_imageFormat(QStringLiteral("Unknown"))
  , m_reader(nullptr)
{
  if (VALIDATE_WIDGET(SerialStudio::DashboardImageView, m_index)) {
    const auto& group = GET_GROUP(SerialStudio::DashboardImageView, m_index);
    m_groupId         = group.groupId;
    m_sourceId        = group.sourceId;
    m_groupTitle      = group.title;
  }

  m_providerKey = QStringLiteral("imageview:%1").arg(m_groupId);

  connect(&m_connectionManager,
          &IO::ConnectionManager::driverChanged,
          this,
          &ImageView::reconfigureReader);

  auto& player = API::handlerContext().sessionsPlayer;
  connect(&player, &Sessions::Player::rawReplayReset, this, &ImageView::onReplayReset);
  connect(&player, &Sessions::Player::rawBytesReplayed, this, &ImageView::onReplayBytes);

  reconfigureReader();
}

/**
 * @brief Destroys the widget and its associated @c ImageFrameReader.
 */
Widgets::ImageView::~ImageView()
{
  if (m_reader) {
    m_reader->deleteLater();
    m_reader = nullptr;
  }
}

/**
 * @brief Returns a cache-busting URL for the current frame.
 */
QString Widgets::ImageView::imageUrl() const
{
  return QStringLiteral("image://serial-studio-img/") + m_providerKey + QStringLiteral("/")
       + QString::number(m_frameCount);
}

/**
 * @brief Returns the detected format of the last decoded frame (e.g. "JPEG").
 */
const QString& Widgets::ImageView::imageFormat() const noexcept
{
  return m_imageFormat;
}

/**
 * @brief Returns the total number of frames decoded since the last connection.
 */
int Widgets::ImageView::frameCount() const noexcept
{
  return m_frameCount;
}

/**
 * @brief Returns the pixel width of the last decoded frame.
 */
int Widgets::ImageView::imageWidth() const noexcept
{
  return m_imageWidth;
}

/**
 * @brief Returns the pixel height of the last decoded frame.
 */
int Widgets::ImageView::imageHeight() const noexcept
{
  return m_imageHeight;
}

/**
 * @brief Returns the dominant color of the last decoded frame.
 */
QColor Widgets::ImageView::primaryColor() const
{
  return m_primaryColor;
}

/**
 * @brief Returns the dashboard group title associated with this widget.
 */
const QString& Widgets::ImageView::groupTitle() const noexcept
{
  return m_groupTitle;
}

/**
 * @brief Returns whether per-widget image export is currently enabled.
 */
bool Widgets::ImageView::exportEnabled() const noexcept
{
  return m_exportEnabled;
}

/**
 * @brief Enables or disables per-widget image export.
 */
void Widgets::ImageView::setExportEnabled(bool enabled)
{
  if (m_exportEnabled == enabled)
    return;

  m_exportEnabled = enabled;

  if (!enabled) {
    static auto& imageExport = ImageExport::instance();
    imageExport.closeSession(m_groupId);
  }

  Q_EMIT exportEnabledChanged();
}

/**
 * @brief Decodes a complete image frame and pushes it to the image provider.
 */
void Widgets::ImageView::onFrameReady(const QByteArray& data)
{
  SS_ASSERT(m_reader != nullptr, return);

  if (data.isEmpty())
    return;

  const bool replaying = API::handlerContext().sessionsPlayer.isOpen();
  if (!replaying && m_connectionManager.paused())
    return;

  m_imageFormat = detectFormat(data);

  QImage img = QImage::fromData(data);
  if (img.isNull())
    return;

  m_imageWidth  = img.width();
  m_imageHeight = img.height();

  {
    constexpr int kThumbSide   = 16;
    constexpr int kThumbPixels = kThumbSide * kThumbSide;
    const QImage thumb =
      img.scaled(kThumbSide, kThumbSide, Qt::IgnoreAspectRatio, Qt::FastTransformation)
        .convertToFormat(QImage::Format_RGB32);
    quint64 r = 0, g = 0, b = 0;
    for (int y = 0; y < thumb.height(); ++y) {
      const QRgb* line = reinterpret_cast<const QRgb*>(thumb.constScanLine(y));
      for (int x = 0; x < thumb.width(); ++x) {
        r += qRed(line[x]);
        g += qGreen(line[x]);
        b += qBlue(line[x]);
      }
    }
    m_primaryColor = QColor(static_cast<int>(r / kThumbPixels),
                            static_cast<int>(g / kThumbPixels),
                            static_cast<int>(b / kThumbPixels));
  }

  if (auto* prov = UI::ImageProvider::global())
    prov->setImage(m_providerKey, img);

  if (m_exportEnabled && !replaying) {
    static auto& imageExport = ImageExport::instance();
    imageExport.enqueueImage(data, m_imageFormat, m_groupId, m_groupTitle, m_dashboard.title());
  }

  ++m_frameCount;
  Q_EMIT imageReady();
}

/**
 * @brief Routes a scanned picture. Live, every picture is decoded. During a replay a seek or a
 *        catch-up delivers many at once and only the last is ever seen, so the newest one per
 *        event-loop pass is decoded (spec 0150).
 */
void Widgets::ImageView::onReaderFrame(const QByteArray& data)
{
  if (!API::handlerContext().sessionsPlayer.isOpen()) {
    onFrameReady(data);
    return;
  }

  m_replayFrame = data;
  if (m_replayFlushQueued)
    return;

  m_replayFlushQueued = true;
  QMetaObject::invokeMethod(this, &ImageView::flushReplayFrame, Qt::QueuedConnection);
}

/**
 * @brief Decodes the newest picture a replay delivered since the last pass.
 */
void Widgets::ImageView::flushReplayFrame()
{
  m_replayFlushQueued    = false;
  const QByteArray frame = std::exchange(m_replayFrame, QByteArray());
  if (m_reader && !frame.isEmpty())
    onFrameReady(frame);
}

/**
 * @brief Replay jumped: the scanner's partial picture belongs to another moment.
 */
void Widgets::ImageView::onReplayReset()
{
  m_replayFrame.clear();
  if (m_reader)
    m_reader->reset();
}

/**
 * @brief Feeds the scanner the recorded bytes of this widget's source during a replay.
 */
void Widgets::ImageView::onReplayBytes(int deviceId, const IO::CapturedDataPtr& data)
{
  if (deviceId != m_sourceId || !m_reader)
    return;

  m_reader->processData(data);
}

/**
 * @brief Destroys the current @c ImageFrameReader and creates a new one with the latest delimiter
 *        configuration from the project model. The scanner exists with no driver too: a replay
 *        feeds it the recorded bytes instead.
 */
void Widgets::ImageView::reconfigureReader()
{
  SS_ASSERT(m_index >= 0, return);
  SS_ASSERT(!m_providerKey.isEmpty(), return);

  if (m_reader) {
    m_reader->deleteLater();
    m_reader = nullptr;
  }

  QString mode;
  QString startHex;
  QString endHex;

  if (VALIDATE_WIDGET(SerialStudio::DashboardImageView, m_index)) {
    const auto& group = GET_GROUP(SerialStudio::DashboardImageView, m_index);
    mode              = group.imgDetectionMode;
    startHex          = group.imgStartSequence;
    endHex            = group.imgEndSequence;
  }

  if (mode == QLatin1String("manual") && !startHex.isEmpty() && !endHex.isEmpty()) {
    m_reader = new ImageFrameReader(
      SerialStudio::hexToBytes(startHex), SerialStudio::hexToBytes(endHex), this);
  } else {
    m_reader = new ImageFrameReader(this);
  }

  connect(
    m_reader, &ImageFrameReader::frameReady, this, &ImageView::onReaderFrame, Qt::QueuedConnection);

  auto* driver = m_connectionManager.driver(m_sourceId);
  if (driver)
    connect(driver, &IO::HAL_Driver::dataReceived, m_reader, &ImageFrameReader::processData);
}

/**
 * @brief Identifies the image format from the first few bytes of @p data.
 */
QString Widgets::ImageView::detectFormat(const QByteArray& data)
{
  if (data.size() >= 3 && static_cast<quint8>(data[0]) == 0xFF
      && static_cast<quint8>(data[1]) == 0xD8 && static_cast<quint8>(data[2]) == 0xFF)
    return QStringLiteral("JPEG");

  if (data.size() >= 8 && static_cast<quint8>(data[0]) == 0x89 && data[1] == 'P' && data[2] == 'N'
      && data[3] == 'G')
    return QStringLiteral("PNG");

  if (data.size() >= 2 && data[0] == 'B' && data[1] == 'M')
    return QStringLiteral("BMP");

  if (data.size() >= 12 && data[0] == 'R' && data[1] == 'I' && data[2] == 'F' && data[3] == 'F'
      && data[8] == 'W' && data[9] == 'E' && data[10] == 'B' && data[11] == 'P')
    return QStringLiteral("WebP");

  return QStringLiteral("Unknown");
}
