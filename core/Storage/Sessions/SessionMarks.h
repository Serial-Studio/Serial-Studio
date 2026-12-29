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

#include <chrono>
#include <cmath>
#include <QSqlQuery>
#include <QString>
#include <QVariant>

namespace Sessions {

inline constexpr int kMaxMarkLabel       = 128;
inline constexpr int kMaxMarkNote        = 4096;
inline constexpr int kMaxMarksPerSession = 10000;
inline constexpr int kMaxMarksPerRequest = 1000;

inline constexpr auto kMarkTableSql = "CREATE TABLE IF NOT EXISTS session_marks ("
                                      "  mark_id      INTEGER PRIMARY KEY AUTOINCREMENT,"
                                      "  session_id   INTEGER NOT NULL,"
                                      "  timestamp_ns INTEGER NOT NULL,"
                                      "  label        TEXT NOT NULL,"
                                      "  note         TEXT,"
                                      "  origin       TEXT NOT NULL"
                                      ")";

inline constexpr auto kMarkIndexSql = "CREATE INDEX IF NOT EXISTS idx_marks_session_ts "
                                      "ON session_marks (session_id, timestamp_ns)";

inline constexpr auto kMarkInsertSql =
  "INSERT INTO session_marks (session_id, timestamp_ns, label, note, origin) "
  "VALUES (?, ?, ?, ?, ?)";

/**
 * @brief Who placed a mark (spec 0146). The file stores the name, so a reader keeps an origin it
 *        does not know.
 */
enum class MarkOrigin : int {
  Operator = 0,
  Api      = 1,
  Data     = 2,
};

/**
 * @brief The name a mark origin is stored under.
 */
[[nodiscard]] constexpr const char* markOriginName(MarkOrigin origin) noexcept
{
  constexpr const char* kNames[3] = {"operator", "api", "data"};
  const int index                 = static_cast<int>(origin);
  return (index >= 0 && index < 3) ? kNames[index] : "operator";
}

/**
 * @brief Why a mark's text cannot be stored.
 */
enum class MarkProblem : int {
  None         = 0,
  BlankLabel   = 1,
  LabelTooLong = 2,
  NoteTooLong  = 3,
};

/**
 * @brief Checks a mark's name and note against the limits: a name is 1 to 128 characters and
 *        not blank, a note at most 4,096 characters.
 */
[[nodiscard]] inline MarkProblem markTextProblem(const QString& label, const QString& note)
{
  if (label.trimmed().isEmpty())
    return MarkProblem::BlankLabel;

  if (label.size() > kMaxMarkLabel)
    return MarkProblem::LabelTooLong;

  return note.size() > kMaxMarkNote ? MarkProblem::NoteTooLong : MarkProblem::None;
}

/**
 * @brief The reason a mark's text was refused, in words an API caller can act on.
 */
[[nodiscard]] inline QString markProblemText(MarkProblem problem)
{
  switch (problem) {
    case MarkProblem::BlankLabel:
      return QStringLiteral("A mark name cannot be blank.");
    case MarkProblem::LabelTooLong:
      return QStringLiteral("A mark name holds at most 128 characters.");
    case MarkProblem::NoteTooLong:
      return QStringLiteral("A mark note holds at most 4096 characters.");
    case MarkProblem::None:
      break;
  }

  return QString();
}

/**
 * @brief One mark on its way from the thread that handled the command to the session worker.
 *        The stamp is the steady clock read when the command was handled; nothing re-stamps it.
 */
struct MarkEntry {
  std::chrono::steady_clock::time_point stamped;
  QString label;
  QString note;
  MarkOrigin origin;
};

/**
 * @brief Why the recorder did not take a mark.
 */
enum class MarkRefusal : int {
  None      = 0,
  NoSession = 1,
  BadText   = 2,
  TooMany   = 3,
  Busy      = 4,
};

/**
 * @brief The recorder's answer to a mark request: the name it was given, or why it was refused.
 */
struct MarkRequest {
  MarkRefusal refusal;
  MarkProblem problem;
  QString label;
};

/**
 * @brief A mark's time in the session's time base. A stamp older than the session's time zero
 *        reads as zero, never as a negative time.
 */
[[nodiscard]] inline qint64 markTimeNs(std::chrono::steady_clock::time_point stamped,
                                       std::chrono::steady_clock::time_point baseline) noexcept
{
  const auto elapsed = stamped - baseline;
  const qint64 ns    = std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count();
  return ns < 0 ? 0 : ns;
}

/**
 * @brief Writes one mark through @p prepared (kMarkInsertSql), after checking its text. The one
 *        insert the session worker, the Historian worker and their test share. An empty note is
 *        stored as NULL.
 */
[[nodiscard]] inline bool insertMarkRow(QSqlQuery& prepared,
                                        int sessionId,
                                        qint64 timestampNs,
                                        const QString& label,
                                        const QString& note,
                                        MarkOrigin origin)
{
  if (sessionId < 0 || markTextProblem(label, note) != MarkProblem::None)
    return false;

  prepared.bindValue(0, sessionId);
  prepared.bindValue(1, timestampNs < 0 ? 0 : timestampNs);
  prepared.bindValue(2, label);
  prepared.bindValue(3, note.isEmpty() ? QVariant(QMetaType(QMetaType::QString)) : QVariant(note));
  prepared.bindValue(4, QString::fromLatin1(markOriginName(origin)));
  return prepared.exec();
}

/**
 * @brief Which samples of a dataset get a mark when marks are generated from data.
 */
enum class MarkEdgeMode : int {
  AnyChange    = 0,
  EntersNumber = 1,
  EntersText   = 2,
};

/**
 * @brief Finds the samples where a dataset enters a value, or changes at all (spec 0146 R7). Fed
 *        one sample at a time in time order, across block boundaries; a run of equal samples,
 *        which is what a folded row decodes to, yields nothing. The first sample of a session
 *        is where the dataset started, not a change, so it never yields a mark.
 */
class MarkEdgeFinder {
public:
  /**
   * @brief Builds a finder for @p mode; @p number or @p text is the value to enter.
   */
  MarkEdgeFinder(MarkEdgeMode mode, double number, const QString& text)
    : m_mode(mode)
    , m_number(number)
    , m_text(text)
    , m_lastNumber(0.0)
    , m_lastNumeric(true)
    , m_lastMatched(false)
    , m_primed(false)
  {}

  /**
   * @brief Takes the next sample and returns true when it is an edge.
   */
  [[nodiscard]] bool feed(bool isNumeric, double number, const QString& text)
  {
    const bool matched = matches(isNumeric, number, text);
    const bool changed = m_primed && differs(isNumeric, number, text);
    const bool entered = m_primed && matched && !m_lastMatched;

    m_lastNumeric = isNumeric;
    m_lastNumber  = number;
    m_lastText    = isNumeric ? QString() : text;
    m_lastMatched = matched;
    m_primed      = true;
    return m_mode == MarkEdgeMode::AnyChange ? changed : entered;
  }

  /**
   * @brief Whether two numbers are the same value for marking: equal, both NaN, or within one
   *        part in a billion, so a value typed as text matches the one a device sent.
   */
  [[nodiscard]] static bool sameNumber(double a, double b) noexcept
  {
    if (std::isnan(a) || std::isnan(b))
      return std::isnan(a) && std::isnan(b);

    if (a == b)
      return true;

    const double scale = std::fmax(1.0, std::fmax(std::fabs(a), std::fabs(b)));
    return std::fabs(a - b) <= 1e-9 * scale;
  }

private:
  /**
   * @brief Whether a sample holds the value the rule asks for.
   */
  [[nodiscard]] bool matches(bool isNumeric, double number, const QString& text) const
  {
    if (m_mode == MarkEdgeMode::EntersNumber)
      return isNumeric && sameNumber(number, m_number);

    return m_mode == MarkEdgeMode::EntersText && !isNumeric && text == m_text;
  }

  /**
   * @brief Whether a sample differs from the one before it.
   */
  [[nodiscard]] bool differs(bool isNumeric, double number, const QString& text) const
  {
    if (isNumeric != m_lastNumeric)
      return true;

    return isNumeric ? !sameNumber(number, m_lastNumber) : text != m_lastText;
  }

private:
  MarkEdgeMode m_mode;
  double m_number;
  QString m_text;
  QString m_lastText;
  double m_lastNumber;
  bool m_lastNumeric;
  bool m_lastMatched;
  bool m_primed;
};

}  // namespace Sessions
