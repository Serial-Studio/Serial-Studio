/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020–2026 Alex Spataru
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

#include <QJsonArray>
#include <QJsonDocument>
#include <QTest>

#include "DataModel/Project/ProjectReparent.h"

// ProjectModel cannot be linked here (see the tst_proto_importer note in CMakeLists.txt), so the
// check and apply steps live in the header and are driven on plain group vectors. Undo, the
// lock and workspace references need the model and are covered by
// tests/integration/test_project_reparent.py.

/**
 * @brief Builds a dataset with a stable identity that a move must not change.
 */
static DataModel::Dataset dataset(const int uniqueId, const QString& title, const int index)
{
  DataModel::Dataset d;
  d.uniqueId = uniqueId;
  d.title    = title;
  d.index    = index;
  return d;
}

/**
 * @brief Builds a group on @p sourceId holding @p datasets, positional ids filled in.
 */
static DataModel::Group group(const int groupId,
                              const int sourceId,
                              std::vector<DataModel::Dataset> datasets)
{
  DataModel::Group g;
  g.groupId  = groupId;
  g.sourceId = sourceId;
  g.title    = QStringLiteral("G%1").arg(groupId);
  g.datasets = std::move(datasets);
  for (size_t i = 0; i < g.datasets.size(); ++i) {
    g.datasets[i].datasetId = static_cast<int>(i);
    g.datasets[i].groupId   = groupId;
    g.datasets[i].sourceId  = sourceId;
  }

  return g;
}

/**
 * @brief Builds an output panel on @p sourceId with @p count controls.
 */
static DataModel::Group panel(const int groupId, const int sourceId, const int count)
{
  DataModel::Group g;
  g.groupId   = groupId;
  g.sourceId  = sourceId;
  g.groupType = DataModel::GroupType::Output;
  for (int i = 0; i < count; ++i) {
    DataModel::OutputWidget w;
    w.widgetId = i;
    w.groupId  = groupId;
    w.sourceId = sourceId;
    w.title    = QStringLiteral("P%1C%2").arg(groupId).arg(i);
    g.outputWidgets.push_back(w);
  }

  return g;
}

/**
 * @brief Serializes @p groups so two states can be compared byte for byte.
 */
static QByteArray bytes(const std::vector<DataModel::Group>& groups)
{
  QJsonArray array;
  for (const auto& g : groups)
    array.append(DataModel::serialize(g));

  return QJsonDocument(array).toJson(QJsonDocument::Compact);
}

/**
 * @brief Two input groups on different devices and two output panels.
 */
static std::vector<DataModel::Group> project()
{
  return {
    group(0, 0, {dataset(101, QStringLiteral("a"), 1), dataset(102, QStringLiteral("b"), 2)}),
    group(1, 1, {dataset(201, QStringLiteral("c"), 1)}),
    panel(2, 0, 2),
    panel(3, 1, 1),
  };
}

/**
 * @brief Re-parenting moves of spec 0134: identity, renumbering, device carry and refusals.
 */
class TstProjectReparent : public QObject {
  Q_OBJECT

private slots:
  void datasetKeepsIdentityAndTakesTheDevice();
  void datasetLandsAtTheDroppedPosition();
  void datasetMoveRenumbersBothGroups();
  void refusedDatasetMovesChangeNothing();
  void controlLeavesOnePanelAndJoinsTheOther();
  void refusedControlMovesChangeNothing();
  void groupDeviceReachesDatasetsAndControls();
  void slotsFollowAMoveAcrossParents();
  void workspaceTilesFollowTheDataset();
};

//--------------------------------------------------------------------------------------------------
// Datasets
//--------------------------------------------------------------------------------------------------

/**
 * @brief AC3: the moved dataset is the same dataset, on the new group's device.
 */
void TstProjectReparent::datasetKeepsIdentityAndTakesTheDevice()
{
  auto groups = project();
  QCOMPARE(DataModel::checkDatasetMove(groups, 0, 1, 1, true), DataModel::ReparentVerdict::Allowed);

  const int at      = DataModel::applyDatasetMove(groups, 0, 1, 1, 99);
  const auto& moved = groups[1].datasets[static_cast<size_t>(at)];
  QCOMPARE(at, 1);
  QCOMPARE(moved.uniqueId, 102);
  QCOMPARE(moved.title, QStringLiteral("b"));
  QCOMPARE(moved.index, 2);
  QCOMPARE(moved.groupId, 1);
  QCOMPARE(moved.sourceId, 1);
  QCOMPARE(groups[0].datasets.size(), size_t(1));
  QCOMPARE(groups[1].datasets.size(), size_t(2));
}

/**
 * @brief A drop between two siblings inserts there; an index past the end appends.
 */
void TstProjectReparent::datasetLandsAtTheDroppedPosition()
{
  auto groups = project();
  QCOMPARE(DataModel::applyDatasetMove(groups, 0, 0, 1, 0), 0);
  QCOMPARE(groups[1].datasets[0].uniqueId, 101);
  QCOMPARE(groups[1].datasets[1].uniqueId, 201);

  QCOMPARE(DataModel::applyDatasetMove(groups, 0, 0, 1, -5), 0);
  QCOMPARE(groups[1].datasets[0].uniqueId, 102);
  QVERIFY(groups[0].datasets.empty());
}

/**
 * @brief Positional ids stay dense in both groups, since the editor addresses by position.
 */
void TstProjectReparent::datasetMoveRenumbersBothGroups()
{
  auto groups = project();
  QCOMPARE(DataModel::applyDatasetMove(groups, 0, 0, 1, 0), 0);
  for (const auto& g : groups)
    for (size_t i = 0; i < g.datasets.size(); ++i) {
      QCOMPARE(g.datasets[i].datasetId, static_cast<int>(i));
      QCOMPARE(g.datasets[i].groupId, g.groupId);
    }
}

/**
 * @brief AC6: every refusal is decided before anything is touched.
 */
void TstProjectReparent::refusedDatasetMovesChangeNothing()
{
  const auto groups = project();
  const auto before = bytes(groups);
  using V           = DataModel::ReparentVerdict;

  QCOMPARE(DataModel::checkDatasetMove(groups, 9, 0, 1, true), V::UnknownItem);
  QCOMPARE(DataModel::checkDatasetMove(groups, -1, 0, 1, true), V::UnknownItem);
  QCOMPARE(DataModel::checkDatasetMove(groups, 0, 7, 1, true), V::UnknownItem);
  QCOMPARE(DataModel::checkDatasetMove(groups, 0, 0, 9, true), V::UnknownParent);
  QCOMPARE(DataModel::checkDatasetMove(groups, 0, 0, 0, true), V::SameParent);
  QCOMPARE(DataModel::checkDatasetMove(groups, 0, 0, 2, false), V::ParentRefuses);
  QCOMPARE(bytes(groups), before);
}

//--------------------------------------------------------------------------------------------------
// Output controls and devices
//--------------------------------------------------------------------------------------------------

/**
 * @brief AC5: the control appears once, in the second panel, writing to that panel's device.
 */
void TstProjectReparent::controlLeavesOnePanelAndJoinsTheOther()
{
  auto groups = project();
  QCOMPARE(DataModel::checkOutputWidgetMove(groups, 2, 0, 3), DataModel::ReparentVerdict::Allowed);

  const int at = DataModel::applyOutputWidgetMove(groups, 2, 0, 3, 0);
  QCOMPARE(at, 0);
  QCOMPARE(groups[2].outputWidgets.size(), size_t(1));
  QCOMPARE(groups[3].outputWidgets.size(), size_t(2));
  QCOMPARE(groups[3].outputWidgets[0].title, QStringLiteral("P2C0"));
  QCOMPARE(groups[3].outputWidgets[0].sourceId, 1);
  QCOMPARE(groups[3].outputWidgets[0].groupId, 3);
  QCOMPARE(groups[3].outputWidgets[1].widgetId, 1);
  QCOMPARE(groups[2].outputWidgets[0].widgetId, 0);
  QCOMPARE(groups[2].outputWidgets[0].title, QStringLiteral("P2C1"));
}

/**
 * @brief AC6: wrong targets and a panel's last control are refused.
 */
void TstProjectReparent::refusedControlMovesChangeNothing()
{
  const auto groups = project();
  const auto before = bytes(groups);
  using V           = DataModel::ReparentVerdict;

  QCOMPARE(DataModel::checkOutputWidgetMove(groups, 2, 5, 3), V::UnknownItem);
  QCOMPARE(DataModel::checkOutputWidgetMove(groups, 8, 0, 3), V::UnknownItem);
  QCOMPARE(DataModel::checkOutputWidgetMove(groups, 2, 0, 8), V::UnknownParent);
  QCOMPARE(DataModel::checkOutputWidgetMove(groups, 2, 0, 2), V::SameParent);
  QCOMPARE(DataModel::checkOutputWidgetMove(groups, 2, 0, 0), V::ParentRefuses);
  QCOMPARE(DataModel::checkOutputWidgetMove(groups, 3, 0, 2), V::LastControl);
  QCOMPARE(bytes(groups), before);
}

/**
 * @brief AC4: a group moved to another device takes its datasets and its controls along.
 */
void TstProjectReparent::groupDeviceReachesDatasetsAndControls()
{
  auto groups = project();
  DataModel::applyGroupSource(groups[0], 4);
  DataModel::applyGroupSource(groups[2], 4);

  QCOMPARE(groups[0].sourceId, 4);
  for (const auto& d : groups[0].datasets)
    QCOMPARE(d.sourceId, 4);

  QCOMPARE(groups[2].sourceId, 4);
  for (const auto& w : groups[2].outputWidgets)
    QCOMPARE(w.sourceId, 4);

  QCOMPARE(groups[1].sourceId, 1);
}

/**
 * @brief The moved item lands on its new slot; old neighbours close the gap, new ones make room.
 */
void TstProjectReparent::slotsFollowAMoveAcrossParents()
{
  const auto at = [](int parent, int index) {
    const auto slot = DataModel::slotAfterMove({parent, index}, 0, 1, 2, 1);
    return qMakePair(slot.parent, slot.index);
  };

  QCOMPARE(at(0, 1), qMakePair(2, 1));
  QCOMPARE(at(0, 0), qMakePair(0, 0));
  QCOMPARE(at(0, 2), qMakePair(0, 1));
  QCOMPARE(at(2, 0), qMakePair(2, 0));
  QCOMPARE(at(2, 1), qMakePair(2, 2));
  QCOMPARE(at(1, 1), qMakePair(1, 1));
  QCOMPARE(at(-1, -1), qMakePair(-1, -1));
}

/**
 * @brief A tile names its dataset by group and dataset identity: only the moved dataset's
 *        tiles change group, and a second pass changes nothing.
 */
void TstProjectReparent::workspaceTilesFollowTheDataset()
{
  DataModel::Workspace workspace;
  workspace.widgetRefs = {
    {1, 10, 0, 102},
    {2, 10, 0, 101},
    {3, 10, 0,  -1},
    {4, 20, 0, 102},
  };

  std::vector<DataModel::Workspace> workspaces{workspace, workspace};
  QCOMPARE(DataModel::retargetDatasetRefs(workspaces, 102, 20), 2);
  for (const auto& w : workspaces) {
    QCOMPARE(w.widgetRefs[0].groupUniqueId, 20);
    QCOMPARE(w.widgetRefs[1].groupUniqueId, 10);
    QCOMPARE(w.widgetRefs[2].groupUniqueId, 10);
    QCOMPARE(w.widgetRefs[3].groupUniqueId, 20);
  }

  QCOMPARE(DataModel::retargetDatasetRefs(workspaces, 102, 20), 0);
}

QTEST_APPLESS_MAIN(TstProjectReparent)

#include "tst_project_reparent.moc"
