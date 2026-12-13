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

#pragma once

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

class QStandardItem;
class QAbstractItemModel;

namespace Misc {
class Translator;
}  // namespace Misc

namespace DataModel {

class CustomModel;
struct FilterDescriptor;

/**
 * @brief QML bridge of the dataset filter dialog (spec 0133): the filter catalog grouped by
 *        family, the parameter form of the selected filter, its help page and the verdict on
 *        the values typed so far. It edits a working copy; the dialog commits through the
 *        Project Editor, which owns the licence gate and the project write.
 */
class DatasetFilterModel : public QObject {
  // clang-format off
  Q_OBJECT
  Q_PROPERTY(QVariantList catalog
             READ catalog
             NOTIFY catalogChanged)
  Q_PROPERTY(QString filterId
             READ filterId
             WRITE setFilterId
             NOTIFY filterIdChanged)
  Q_PROPERTY(QString filterName
             READ filterName
             NOTIFY filterIdChanged)
  Q_PROPERTY(QString documentation
             READ documentation
             NOTIFY filterIdChanged)
  Q_PROPERTY(QVariantMap params
             READ params
             NOTIFY paramsChanged)
  Q_PROPERTY(QString error
             READ error
             NOTIFY errorChanged)
  Q_PROPERTY(QAbstractItemModel* parameterModel
             READ parameterModel
             NOTIFY parameterModelChanged)
  Q_PROPERTY(int parameterCount
             READ parameterCount
             NOTIFY parameterModelChanged)
  // clang-format on

signals:
  void errorChanged();
  void paramsChanged();
  void catalogChanged();
  void filterIdChanged();
  void parameterModelChanged();

public:
  explicit DatasetFilterModel(QObject* parent = nullptr);

  [[nodiscard]] QString error() const;
  [[nodiscard]] QString filterId() const;
  [[nodiscard]] QVariantMap params() const;
  [[nodiscard]] QString filterName() const;
  [[nodiscard]] QVariantList catalog() const;
  [[nodiscard]] int parameterCount() const;
  [[nodiscard]] QString documentation() const;
  [[nodiscard]] QAbstractItemModel* parameterModel() const;

public slots:
  void setFilterId(const QString& id);
  void load(const QString& id, const QVariantMap& params);

private slots:
  void onLanguageChanged();
  void onItemChanged(QStandardItem* item);

private:
  void validate();
  void rebuildParameterModel();
  [[nodiscard]] const FilterDescriptor* descriptor() const;

private:
  QString m_error;
  QString m_filterId;
  QJsonObject m_params;
  CustomModel* m_parameterModel;
  Misc::Translator& m_translator;
};

}  // namespace DataModel
