/*
 * Serial Studio - https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru <https://aspatru.com>
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

#pragma once

#include <QObject>
#include <vector>

#include "Core/DataModel/Frame.h"
#include "UI/Widgets/Output/ControlPort.h"

namespace Widgets {
namespace Output {

class Base;

/**
 * @brief The output controls on the dashboard right now (spec 0140). A panel adds its models
 *        when built and removes them in its destructor body, while they are still alive, so a
 *        driver outside QML can put a control at rest before it goes. It is also the port that
 *        driver acts through. GUI thread only; it owns nothing.
 */
class ControlRegistry
  : public QObject
  , public ControlPort {
  Q_OBJECT

signals:
  void changed();
  void aboutToRemove(int groupId, int widgetId);

public:
  explicit ControlRegistry(QObject* parent = nullptr);

  struct Entry {
    DataModel::OutputWidget config;
    Base* model;
  };

  [[nodiscard]] const std::vector<Entry>& entries() const noexcept;
  [[nodiscard]] Base* find(int groupId, int widgetId) const;

  [[nodiscard]] int controlCount() const override;
  [[nodiscard]] const DataModel::OutputWidget& controlConfig(int i) const override;
  [[nodiscard]] double controlValue(int i) const override;
  [[nodiscard]] bool controlLatched(int i) const override;

  void add(const DataModel::OutputWidget& config, Base* model);
  void remove(Base* model);
  void setControlValue(int i, double value) override;
  void setControlLatched(int i, bool on) override;
  void clickControl(int i) override;
  void flushControl(int i) override;

private:
  std::vector<Entry> m_entries;
};

}  // namespace Output
}  // namespace Widgets
