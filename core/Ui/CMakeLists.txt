#
# Serial Studio
# https://serial-studio.com/
#
# Copyright (C) 2020–2025 Alex Spataru
#
# This file is dual-licensed:
#
# - Under the GNU GPLv3 (or later) for builds that exclude Pro modules.
# - Under the Serial Studio Commercial License for builds that include
#   any Pro functionality.
#
# You must comply with the terms of one of these licenses, depending
# on your use case.
#
# For GPL terms, see <https://www.gnu.org/licenses/gpl-3.0.html>
# For commercial terms, see LICENSES/LicenseRef-SerialStudio-Commercial.txt.
#
# SPDX-License-Identifier: GPL-3.0-or-later OR LicenseRef-SerialStudio-Commercial

#---------------------------------------------------------------------------------------------------
# SerialStudioUi -- the presentation layer (spec 0076)
#---------------------------------------------------------------------------------------------------
#
# The C++ half of the interface: the Dashboard facade and every visualization and output widget,
# the taskbar and window manager, the console, the platform window decorations, the AI assistant,
# and the Misc/ services (themes, translations, icons, extensions, problems, diagnostics).
#
# Misc/ModuleManager.* and Misc/CLI* stay with the executable: they are the composition root and
# its command line, and nothing below them may reach either.
#
# Headers ride along with their sources so AUTOMOC sees the Q_OBJECT classes; the same entries were
# removed from the executable's HEADERS list, or moc would run twice and the link would fail on
# duplicate staticMetaObject symbols.
#
# A strict layer since spec 0077: it includes only itself and Core, Pipeline, Devices, Storage and Api, and the include
# roots and links below say exactly that. scripts/layer-verify.py fails on an include, an
# include root or a link outside that graph.
#
#---------------------------------------------------------------------------------------------------

qt_add_library(
  SerialStudioUi STATIC

  Misc/ThemeManager.cpp
  Misc/ThemeCatalog.cpp
  Misc/ThemeSectionCheck.cpp
  Misc/CommonFonts.cpp
  Misc/ContextRegistry.cpp
  Misc/Utilities.cpp
  Misc/ProblemCenter.cpp
  Misc/ConnectionDiagnostics.cpp
  Misc/Diagnostics/DeviceAccess.cpp
  Misc/Diagnostics/SerialChecks.cpp
  Misc/Diagnostics/BluetoothChecks.cpp
  Misc/Diagnostics/NetworkChecks.cpp
  Misc/Problems/ProjectCheckers.cpp
  Misc/Problems/LinkCheckers.cpp
  Misc/Problems/ScriptCheckers.cpp
  Misc/Problems/StartupCheckers.cpp
  Misc/ExtensionManager.cpp
  Misc/Extensions/PluginRunner.cpp
  Misc/Extensions/ExtensionCatalog.cpp
  Misc/Extensions/ExtensionInstaller.cpp
  Misc/Extensions/ExtensionAutoUpdater.cpp
  Misc/Examples.cpp
  Misc/HelpCenter.cpp
  Misc/IconEngine.cpp
  Misc/IconPacks.cpp
  Misc/IconPackImageProvider.cpp
  Misc/IconRegistryLegacy.cpp
  UI/CommandRegistry.cpp
  UI/CommandStrings.cpp
  UI/Widgets/StrokeHdrMaterial.cpp
  Misc/GraphicsBackend.cpp
  Misc/HdrOutput.cpp
  Misc/FramePacing.cpp
  Misc/HighDpiScaling.cpp
  Misc/SimdSettings.cpp
  Misc/CrashTracker.cpp
  Misc/BackupManager.cpp
  ApiHandlers/UiHandlers.cpp
  ApiHandlers/AssistantHandler.cpp
  ApiHandlers/AutomationHandler.cpp
  ApiHandlers/ConsoleHandler.cpp
  ApiHandlers/DashboardHandler.cpp
  ApiHandlers/DiagnosticsHandler.cpp
  ApiHandlers/ExtensionHandler.cpp
  ApiHandlers/AlarmsHandler.cpp
  ApiHandlers/ProblemsHandler.cpp
  ApiHandlers/WindowHandler.cpp
  ApiHandlers/WorkspaceProfileHandler.cpp
  ApiHandlers/WorkspacesHandler.cpp
  Platform/FileOpenEventFilter.cpp
  Platform/KioskControl.cpp
  Platform/KioskSession.cpp
  UI/DashboardWidget.cpp
  UI/Dashboard.cpp
  UI/SerialStudioHelpers.cpp
  UI/Dashboard/DashboardTools.cpp
  UI/Dashboard/DashboardIngest.cpp
  UI/Dashboard/PlotControlBank.cpp
  UI/Dashboard/PlotMemoryLedger.cpp
  UI/Dashboard/ReplaySeekEngine.cpp
  UI/Dashboard/TimeRingSizing.cpp
  UI/Dashboard/DashboardViewState.cpp
  UI/Dashboard/DashboardWiring.cpp
  UI/Dashboard/WidgetMapBuilder.cpp
  UI/AlarmMonitor.cpp
  UI/WidgetVisibility.cpp
  UI/Alarms/AlarmAnnunciator.cpp
  UI/Alarms/AnnunciatorChecker.cpp
  UI/Alarms/AnnunciatorSequence.cpp
  UI/Alarms/AnnunciatorSources.cpp
  UI/Alarms/AppEventSounds.cpp
  UI/Alarms/SoundTheme.cpp
  UI/Alarms/SourceSilenceWatch.cpp
  UI/Automation/ElementCatalog.cpp
  UI/Automation/InputSynthesizer.cpp
  UI/Automation/WindowCapture.cpp
  UI/Automation/WindowInventory.cpp
  UI/Taskbar.cpp
  UI/Taskbar/TaskbarModel.cpp
  UI/Taskbar/TaskbarWindowMap.cpp
  UI/Taskbar/FocusCycler.cpp
  UI/Taskbar/TaskbarSearch.cpp
  UI/Taskbar/TaskbarWorkspaces.cpp
  UI/WindowManager/WindowGeometry.cpp
  UI/WindowManager/SnapOverlay.cpp
  UI/WindowManager/WindowLayoutStore.cpp
  UI/TaskbarSettings.cpp
  UI/WindowManager.cpp
  UI/SnapGuides.cpp
  UI/UISessionRegistry.cpp
  UI/WidgetRegistry.cpp
  UI/WidgetExtensions.cpp
  UI/WidgetManifestParser.cpp
  Misc/Problems/ExtensionCheckers.cpp
  UI/Widgets/ExtensionData.cpp
  UI/Widgets/LEDPanel.cpp
  UI/Widgets/Gauge.cpp
  UI/Widgets/Plot.cpp
  UI/Widgets/PlotBase.cpp
  UI/Widgets/PlotAreaFill.cpp
  UI/Widgets/GpuStroke.cpp
  UI/Widgets/SdfStroke.cpp
  UI/Widgets/SdfStrokeMaterial.cpp
  UI/Widgets/PlotCurve.cpp
  UI/Widgets/Compass.cpp
  UI/Widgets/Bar.cpp
  UI/Widgets/BarPanel.cpp
  UI/Widgets/Meter.cpp
  UI/Widgets/FFTPlot.cpp
  UI/Widgets/Accelerometer.cpp
  UI/Widgets/DataGrid.cpp
  UI/Widgets/DatasetWidgetLinks.cpp
  UI/Widgets/Terminal.cpp
  UI/Widgets/Terminal/AnsiPalette.cpp
  UI/Widgets/Terminal/TerminalBuffer.cpp
  UI/Widgets/Terminal/Vt100Keymap.cpp
  UI/Widgets/Terminal/AnsiStateMachine.cpp
  UI/Widgets/Terminal/TerminalCatchUp.cpp
  UI/Widgets/Terminal/TerminalSearch.cpp
  UI/Widgets/Terminal/TerminalHighlighter.cpp
  UI/Widgets/Gyroscope.cpp
  UI/Widgets/GPS.cpp
  UI/Widgets/MultiPlot.cpp
  UI/Widgets/WebView.cpp
  Console/Annotations.cpp
  Console/Handler.cpp
  Console/SendLibrary.cpp
  Console/SendSequence.cpp
  Console/AutoReplyRule.cpp
  Console/AutoReply.cpp
  Console/HighlightRules.cpp
  Console/WelcomeText.cpp
  Console/SilentLinkWatch.cpp
  Console/TextFormat.cpp
  Console/Export.cpp
  Misc/Utilities.h
  Misc/CommonFonts.h
  Misc/ContextRegistry.h
  Misc/ThemeManager.h
  Misc/ThemeCatalog.h
  Misc/ThemeSectionCheck.h
  Misc/ProblemCenter.h
  Misc/ConnectionDiagnostics.h
  Misc/Diagnostics/DiagnosticsShared.h
  Misc/Diagnostics/DeviceAccess.h
  Misc/Diagnostics/SerialChecks.h
  Misc/Diagnostics/BluetoothChecks.h
  Misc/Diagnostics/NetworkChecks.h
  Misc/Problems/ProjectCheckers.h
  Misc/Problems/LinkCheckers.h
  Misc/Problems/ScriptCheckers.h
  Misc/Problems/ExtensionCheckers.h
  Misc/Problems/StartupCheckers.h
  Misc/ExtensionManager.h
  Misc/Extensions/PluginRunner.h
  Misc/Extensions/ExtensionCatalog.h
  Misc/Extensions/ExtensionInstaller.h
  Misc/Extensions/ExtensionAutoUpdater.h
  Misc/Examples.h
  Misc/HelpCenter.h
  Misc/IconEngine.h
  Misc/IconPacks.h
  Misc/IconPackImageProvider.h
  Misc/IconRegistryLegacy.h
  UI/CommandRegistry.h
  UI/Widgets/StrokeHdrMaterial.h
  Misc/GraphicsBackend.h
  Misc/HdrOutput.h
  Misc/FramePacing.h
  Misc/FramePacingMeter.h
  Misc/HdrTransfer.h
  Misc/HighDpiScaling.h
  Misc/SimdSettings.h
  Misc/CrashTracker.h
  Misc/BackupManager.h
  ApiHandlers/UiHandlers.h
  ApiHandlers/AssistantHandler.h
  ApiHandlers/AutomationHandler.h
  ApiHandlers/MessageBoxGate.h
  ApiHandlers/ConsoleHandler.h
  ApiHandlers/DashboardHandler.h
  ApiHandlers/DiagnosticsHandler.h
  ApiHandlers/ExtensionHandler.h
  ApiHandlers/AlarmsHandler.h
  ApiHandlers/ProblemsHandler.h
  ApiHandlers/WindowHandler.h
  ApiHandlers/WorkspaceProfileHandler.h
  ApiHandlers/WorkspacesHandler.h
  UI/Dashboard.h
  UI/SerialStudioHelpers.h
  UI/Dashboard/DashboardTools.h
  UI/Dashboard/DashboardIngest.h
  UI/Dashboard/PlotControlBank.h
  UI/Dashboard/PlotMemoryLedger.h
  UI/Dashboard/RebuildRetryLedger.h
  UI/Dashboard/ReplaySeekEngine.h
  UI/Dashboard/TimeRingSizing.h
  UI/Dashboard/DashboardViewState.h
  UI/Dashboard/DashboardWiring.h
  UI/Dashboard/WidgetMapBuilder.h
  UI/DashboardWidget.h
  UI/AlarmDeadband.h
  UI/AlarmDelay.h
  UI/AlarmMonitor.h
  UI/WidgetVisibility.h
  UI/Alarms/AlarmAnnunciator.h
  UI/Alarms/AnnunciatorChecker.h
  UI/Alarms/AnnunciatorSequence.h
  UI/Alarms/AppEventSounds.h
  UI/Alarms/SoundTheme.h
  UI/Alarms/SourceSilenceWatch.h
  UI/Automation/ElementCatalog.h
  UI/Automation/InputSynthesizer.h
  UI/Automation/WindowCapture.h
  UI/Automation/WindowInventory.h
  UI/Taskbar.h
  UI/Taskbar/TaskbarModel.h
  UI/Taskbar/TaskbarWindowMap.h
  UI/Taskbar/FocusCycler.h
  UI/Taskbar/TaskbarSearch.h
  UI/Taskbar/TaskbarWorkspaces.h
  UI/WindowManager/WindowGeometry.h
  UI/WindowManager/SnapOverlay.h
  UI/WindowManager/WindowLayoutStore.h
  UI/TaskbarSettings.h
  UI/WindowManager.h
  UI/SnapGuides.h
  UI/WidgetRegistry.h
  UI/WidgetBands.h
  UI/WidgetExtensions.h
  UI/WidgetManifestParser.h
  UI/Widgets/GPS.h
  UI/Widgets/MultiPlot.h
  UI/Widgets/WebView.h
  UI/Widgets/Gauge.h
  UI/Widgets/Plot.h
  UI/Widgets/PlotBase.h
  UI/Widgets/PlotAreaFill.h
  UI/Widgets/GpuStroke.h
  UI/Widgets/SdfStroke.h
  UI/Widgets/SdfStrokeMaterial.h
  UI/Widgets/PlotCurve.h
  UI/Widgets/PlotLogScale.h
  UI/Widgets/PlotAutoScale.h
  UI/Widgets/PlotLaneRanges.h
  UI/Widgets/DataGrid.h
  UI/Widgets/DatasetWidgetLinks.h
  UI/Widgets/FFTPlot.h
  UI/Widgets/FFTWindow.h
  UI/Widgets/Gyroscope.h
  UI/Widgets/Bar.h
  UI/Widgets/BarPanel.h
  UI/Widgets/Meter.h
  UI/Widgets/Accelerometer.h
  UI/Widgets/ExtensionData.h
  UI/Widgets/LEDPanel.h
  UI/Widgets/Compass.h
  UI/Widgets/Terminal.h
  UI/Widgets/Terminal/AnsiPalette.h
  UI/Widgets/Terminal/TerminalBuffer.h
  UI/Widgets/Terminal/Vt100Keymap.h
  UI/Widgets/Terminal/AnsiStateMachine.h
  UI/Widgets/Terminal/TerminalCatchUp.h
  UI/Widgets/Terminal/TerminalSearch.h
  UI/Widgets/Terminal/TerminalHighlighter.h
  UI/UISessionRegistry.h
  Platform/NativeWindow.h
  Platform/KioskControl.h
  Platform/KioskSession.h
  Console/Annotations.h
  Console/Handler.h
  Console/SendLibrary.h
  Console/SendSequence.h
  Console/AutoReplyRule.h
  Console/AutoReply.h
  Console/HighlightRules.h
  Console/WelcomeText.h
  Console/SilentLinkWatch.h
  Console/TextFormat.h
  Console/Export.h
)

add_library(SerialStudio::Ui ALIAS SerialStudioUi)

#---------------------------------------------------------------------------------------------------
# The project editor (spec 0077)
#---------------------------------------------------------------------------------------------------
#
# The QML-facing ProjectEditor facade with its by-value sub-objects (Editor*.{h,cpp},
# spec 0070 shape), the embedded code editors that
# QCodeEditor backs, the frame-parser model and the transmit test dialog. Generated/DatasetForm.cpp
# is emitted by scripts/generate-property-registry.py: never hand-edit it.
#
#---------------------------------------------------------------------------------------------------

target_sources(
  SerialStudioUi PRIVATE

  ProjectEditor/ProjectEditor.cpp
  ProjectEditor/EditorWiring.cpp
  ProjectEditor/EditorSelection.cpp
  ProjectEditor/EditorTree.cpp
  ProjectEditor/EditorForms.cpp
  ProjectEditor/EditorForms/OutputJoystickRows.cpp
  ProjectEditor/EditorForms/OutputStateRows.cpp
  ProjectEditor/EditorForms/OutputValueRows.cpp
  ProjectEditor/EditorForms/SourceFramingRows.cpp
  ProjectEditor/EditorCommit.cpp
  ProjectEditor/EditorSummaries.cpp
  ProjectEditor/EditorMultiSelect.cpp
  ProjectEditor/EditorFilter.cpp
  ProjectEditor/EditorInflux.cpp
  ProjectEditor/EditorInspection.cpp
  ProjectEditor/EditorMqtt.cpp
  ProjectEditor/EditorVocabulary.cpp
  ProjectEditor/ProjectNavHistory.cpp
  ProjectEditor/Generated/DatasetForm.cpp
  ProjectEditor/Editors/JsCodeEditor.cpp
  ProjectEditor/Editors/EmbeddedCodeEditor.cpp
  ProjectEditor/Editors/EmbeddedCodeEditorItem.cpp
  ProjectEditor/Editors/ControlScriptEditor.cpp
  ProjectEditor/Editors/TransformLibraryEditor.cpp
  ProjectEditor/Editors/PublisherScriptEditor.cpp
  ProjectEditor/Editors/MacroEditor.cpp
  ProjectEditor/Editors/SerialStudioCompleter.cpp
  ProjectEditor/Editors/FrameParserModel.cpp
  ProjectEditor/Editors/ParameterForm.cpp
  ProjectEditor/Editors/DatasetFilterModel.cpp
  ProjectEditor/Editors/ExpressionHighlighter.cpp
  ProjectEditor/Editors/OutputCodeEditor.cpp
  ProjectEditor/Editors/DatasetTransformEditor.cpp
  ProjectEditor/ProjectEditor.h
  ProjectEditor/EditorWiring.h
  ProjectEditor/EditorSelection.h
  ProjectEditor/EditorTree.h
  ProjectEditor/EditorForms.h
  ProjectEditor/EditorForms/OutputJoystickRows.h
  ProjectEditor/EditorForms/OutputStateRows.h
  ProjectEditor/EditorForms/OutputValueRows.h
  ProjectEditor/EditorForms/SourceFramingRows.h
  ProjectEditor/EditorCommit.h
  ProjectEditor/EditorSummaries.h
  ProjectEditor/EditorMultiSelect.h
  ProjectEditor/EditorFilter.h
  ProjectEditor/EditorInflux.h
  ProjectEditor/EditorInspection.h
  ProjectEditor/EditorMqtt.h
  ProjectEditor/EditorVocabulary.h
  ProjectEditor/ProjectEditorIcons.h
  ProjectEditor/ProjectEditorItemIds.h
  ProjectEditor/ProjectNavHistory.h
  ProjectEditor/Editors/JsCodeEditor.h
  ProjectEditor/Editors/EmbeddedCodeEditor.h
  ProjectEditor/Editors/EmbeddedCodeEditorItem.h
  ProjectEditor/Editors/ControlScriptEditor.h
  ProjectEditor/Editors/TransformLibraryEditor.h
  ProjectEditor/Editors/PublisherScriptEditor.h
  ProjectEditor/Editors/MacroEditor.h
  ProjectEditor/Editors/SerialStudioCompleter.h
  ProjectEditor/Editors/ExpressionHighlighter.h
  ProjectEditor/Editors/FrameParserModel.h
  ProjectEditor/Editors/ParameterForm.h
  ProjectEditor/Editors/DatasetFilterModel.h
  ProjectEditor/Editors/OutputCodeEditor.h
  ProjectEditor/Editors/DatasetTransformEditor.h
)

if(BUILD_COMMERCIAL)
  target_sources(
    SerialStudioUi PRIVATE

    ProjectEditor/Editors/PainterCodeEditor.h
    ProjectEditor/Editors/PainterCodeEditor.cpp
    ApiHandlers/NotificationsHandler.h
    ApiHandlers/NotificationsHandler.cpp
    ApiHandlers/JoysticksHandler.h
    ApiHandlers/JoysticksHandler.cpp
    Console/BusMonitor.h
    Console/BusMonitor.cpp
    Console/ModbusRtuAnalyzer.h
    Console/ModbusRtuAnalyzer.cpp
  )
endif()

#---------------------------------------------------------------------------------------------------
# Pro widgets, the shortcut generator and the AI assistant
#---------------------------------------------------------------------------------------------------

if(BUILD_COMMERCIAL)
  target_sources(
    SerialStudioUi PRIVATE

    Misc/Diagnostics/AudioChecks.h
    UI/Widgets/Plot3D.h
    UI/Widgets/Plot3D/Plot3DNodes.h
    UI/Widgets/Plot3D/Plot3DOverlay.h
    UI/Widgets/Plot3D/Plot3DStereo.h
    UI/Widgets/Plot3D/Plot3DEyeMaterial.h
    UI/Widgets/ImageView.h
    UI/Widgets/SessionExplorer.h
    UI/Widgets/ImageExport.h
    UI/Widgets/AudioExport.h
    UI/Widgets/Waterfall.h
    UI/Widgets/Waterfall/WaterfallMath.h
    UI/Widgets/Waterfall/WaterfallTicks.h
    UI/Widgets/Waterfall/WaterfallColorMap.h
    UI/Widgets/Waterfall/WaterfallTiles.h
    UI/Widgets/Waterfall/WaterfallViewState.h
    UI/Widgets/Waterfall/WaterfallOverlay.h
    UI/Widgets/Waterfall/WaterfallHdrMaterial.h
    UI/Widgets/Waterfall/WaterfallRingTexture.h
    UI/Widgets/Waterfall/WaterfallSpectrogramNodes.h
    UI/Widgets/Painter.h
    UI/Widgets/PainterContext.h
    UI/Widgets/Painter/PainterGradient.h
    UI/Widgets/Painter/PainterPattern.h
    UI/Widgets/Painter/PainterEnums.h
    UI/Widgets/Painter/PainterGeometry.h
    UI/Widgets/Painter/PainterBlur.h
    UI/Widgets/Painter/PainterFont.h
    UI/Widgets/PainterDataBridge.h
    UI/ImageProvider.h
    UI/Widgets/Output/Base.h
    UI/Widgets/Output/Button.h
    UI/Widgets/Output/ControlPort.h
    UI/Widgets/Output/ControlRegistry.h
    UI/Widgets/Output/Slider.h
    UI/Widgets/Output/Toggle.h
    UI/Widgets/Output/TextField.h
    UI/Widgets/Output/Panel.h
    UI/Widgets/Output/Preview.h
    UI/Widgets/Output/StateBinding.h
    UI/Widgets/Output/TransmitTarget.h
    UI/Widgets/Output/PanelLayout.h
    Misc/DeploymentPackager.h
    Misc/ShortcutGenerator.h
    UI/Joysticks/Joysticks.h
    UI/Joysticks/JoystickOnConnect.h
    UI/Joysticks/JoystickRouter.h
    UI/Joysticks/JoystickRumble.h
    AI/Logging.h
    AI/KeyVault.h
    AI/CommandRegistry.h
    AI/FileSandbox.h
    AI/ToolDispatcher.h
    AI/Tools/ToolBulkTools.h
    AI/Tools/ToolCatalog.h
    AI/Tools/ToolCompact.h
    AI/Tools/ToolDispatch.h
    AI/Tools/ToolFilesystemTools.h
    AI/Tools/ToolResolve.h
    AI/Tools/ToolSchemas.h
    AI/Tools/ToolScriptTools.h
    AI/Tools/ToolSupport.h
    AI/Tools/ToolTileTools.h
    AI/Assistant.h
    AI/Attachments.h
    AI/DocSearch.h
    AI/Redactor.h
    AI/SseEventReader.h
    AI/ContextBuilder.h
    AI/Conversation.h
    AI/Conversation/AsyncToolRunner.h
    AI/Conversation/AutoVerifier.h
    AI/Conversation/ChatDigest.h
    AI/Conversation/HelpFetcher.h
    AI/Conversation/MetaToolRunner.h
    AI/Conversation/ToolCallStatus.h
    AI/Conversation/ToolTurnRunner.h
    AI/Conversation/HistorySurgery.h
    AI/Conversation/MetaToolCatalog.h
    AI/Conversation/ReplyAssembly.h
    AI/Conversation/TokenBudget.h
    AI/ChatStore.h
    AI/SentinelProbe.h
    AI/MemoryStore.h
    AI/SkillRouter.h
    AI/Providers/Provider.h
    AI/Providers/ProviderJson.h
    AI/Providers/ThinkTagSplitter.h
    AI/Providers/ImmediateErrorReply.h
    AI/Providers/AnthropicProvider.h
    AI/Providers/AnthropicReply.h
    AI/Providers/OpenAICompatibleProvider.h
    AI/Providers/OpenAIProvider.h
    AI/Providers/OpenAIReply.h
    AI/Providers/GeminiProvider.h
    AI/Providers/GeminiReply.h
    AI/Providers/LocalProvider.h
    Misc/Diagnostics/AudioChecks.cpp
    UI/Widgets/Plot3D.cpp
    UI/Widgets/Plot3D/Plot3DNodes.cpp
    UI/Widgets/Plot3D/Plot3DOverlay.cpp
    UI/Widgets/Plot3D/Plot3DStereo.cpp
    UI/Widgets/Plot3D/Plot3DEyeMaterial.cpp
    UI/Widgets/ImageView.cpp
    UI/Widgets/SessionExplorer.cpp
    UI/Widgets/ImageExport.cpp
    UI/Widgets/AudioExport.cpp
    UI/Widgets/Waterfall.cpp
    UI/Widgets/Waterfall/WaterfallTicks.cpp
    UI/Widgets/Waterfall/WaterfallColorMap.cpp
    UI/Widgets/Waterfall/WaterfallTiles.cpp
    UI/Widgets/Waterfall/WaterfallViewState.cpp
    UI/Widgets/Waterfall/WaterfallOverlay.cpp
    UI/Widgets/Waterfall/WaterfallHdrMaterial.cpp
    UI/Widgets/Waterfall/WaterfallRingTexture.cpp
    UI/Widgets/Waterfall/WaterfallSpectrogramNodes.cpp
    UI/Widgets/Painter.cpp
    UI/Widgets/PainterContext.cpp
    UI/Widgets/Painter/PainterGradient.cpp
    UI/Widgets/Painter/PainterBlur.cpp
    UI/Widgets/Painter/PainterFont.cpp
    UI/Widgets/Painter/PainterPattern.cpp
    UI/Widgets/PainterDataBridge.cpp
    UI/ImageProvider.cpp
    UI/Widgets/Output/Base.cpp
    UI/Widgets/Output/Button.cpp
    UI/Widgets/Output/ControlRegistry.cpp
    UI/Widgets/Output/Slider.cpp
    UI/Widgets/Output/Toggle.cpp
    UI/Widgets/Output/TextField.cpp
    UI/Widgets/Output/Panel.cpp
    UI/Widgets/Output/Preview.cpp
    UI/Widgets/Output/StateBinding.cpp
    UI/Widgets/Output/PanelLayout.cpp
    Misc/DeploymentPackager.cpp
    Misc/ShortcutGenerator.cpp
    UI/Joysticks/Joysticks.cpp
    UI/Joysticks/JoystickOnConnect.cpp
    UI/Joysticks/JoystickRouter.cpp
    AI/Logging.cpp
    AI/KeyVault.cpp
    AI/CommandRegistry.cpp
    AI/FileSandbox.cpp
    AI/ToolDispatcher.cpp
    AI/Tools/ToolBulkTools.cpp
    AI/Tools/ToolCatalog.cpp
    AI/Tools/ToolCompact.cpp
    AI/Tools/ToolDispatch.cpp
    AI/Tools/ToolFilesystemTools.cpp
    AI/Tools/ToolResolve.cpp
    AI/Tools/ToolSchemas.cpp
    AI/Tools/ToolScriptTools.cpp
    AI/Tools/ToolSupport.cpp
    AI/Tools/ToolTileTools.cpp
    AI/Assistant.cpp
    AI/Attachments.cpp
    AI/DocSearch.cpp
    AI/Redactor.cpp
    AI/SseEventReader.cpp
    AI/ContextBuilder.cpp
    AI/Conversation.cpp
    AI/Conversation/AsyncToolRunner.cpp
    AI/Conversation/AutoVerifier.cpp
    AI/Conversation/ChatDigest.cpp
    AI/Conversation/HelpFetcher.cpp
    AI/Conversation/MetaToolRunner.cpp
    AI/Conversation/ToolTurnRunner.cpp
    AI/Conversation/HistorySurgery.cpp
    AI/Conversation/MetaToolCatalog.cpp
    AI/Conversation/ReplyAssembly.cpp
    AI/Conversation/TokenBudget.cpp
    AI/ChatStore.cpp
    AI/SentinelProbe.cpp
    AI/MemoryStore.cpp
    AI/SkillRouter.cpp
    AI/Providers/Provider.cpp
    AI/Providers/ProviderJson.cpp
    AI/Providers/ThinkTagSplitter.cpp
    AI/Providers/AnthropicProvider.cpp
    AI/Providers/AnthropicReply.cpp
    AI/Providers/OpenAICompatibleProvider.cpp
    AI/Providers/OpenAIProvider.cpp
    AI/Providers/OpenAIReply.cpp
    AI/Providers/GeminiProvider.cpp
    AI/Providers/GeminiReply.cpp
    AI/Providers/LocalProvider.cpp
  )

  if(WIN32)
    target_sources(SerialStudioUi PRIVATE Misc/ShortcutGenerator_Windows.cpp)
  elseif(APPLE)
    target_sources(SerialStudioUi PRIVATE Misc/ShortcutGenerator_macOS.cpp)
  elseif(UNIX)
    target_sources(SerialStudioUi PRIVATE Misc/ShortcutGenerator_Linux.cpp)
  endif()
endif()

#---------------------------------------------------------------------------------------------------
# Platform window decorations
#---------------------------------------------------------------------------------------------------
#
# Windows and Linux share the client-side-decoration pair; macOS gets the Objective-C++ NSWindow
# translation unit instead, which cannot join a unity TU.
#
#---------------------------------------------------------------------------------------------------

if(WIN32)
  target_sources(
    SerialStudioUi PRIVATE

    Platform/CSD.cpp
    Platform/NativeWindow_CSD.cpp
    Platform/CSD.h
  )
elseif(APPLE)
  target_sources(SerialStudioUi PRIVATE Platform/NativeWindow_macOS.mm)

  set_source_files_properties(Platform/NativeWindow_macOS.mm
    PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON
  )
elseif(UNIX)
  target_sources(
    SerialStudioUi PRIVATE

    Platform/CSD.cpp
    Platform/NativeWindow_CSD.cpp
    Platform/CSD.h
  )
endif()

#---------------------------------------------------------------------------------------------------
# Include roots -- the layer graph
#---------------------------------------------------------------------------------------------------
#
# This partition keeps its own relative include root plus the roots of the layers below it that
# it may include (spec 0077). Nothing from app/src and nothing sideways: scripts/layer-verify.py
# fails on an include outside the graph and on a root or a link this list does not justify. The
# commercial token's generated guards header arrives through SerialStudio::Core.
#
#---------------------------------------------------------------------------------------------------

target_include_directories(
  SerialStudioUi PUBLIC

  ${CMAKE_SOURCE_DIR}/core/Ui
  ${CMAKE_SOURCE_DIR}/core/Pipeline
  ${CMAKE_SOURCE_DIR}/core/Devices
  ${CMAKE_SOURCE_DIR}/core/Storage
  ${CMAKE_SOURCE_DIR}/core/Api
)

# kissfft is the real-FFT plan behind FFTPlot and the waterfall spectrogram.
target_link_libraries(
  SerialStudioUi PUBLIC

  ${QT_LIBS}

  SerialStudio::Core
  SerialStudio::Pipeline
  SerialStudio::Devices
  SerialStudio::Storage
  SerialStudio::Api

  kissfft
  luajit
  QCodeEditor
)

# QJoysticks (with SDL3 static inside it) reads the joysticks that drive output controls; like
# those controls it exists in Pro builds only (spec 0140).
if(BUILD_COMMERCIAL)
  target_link_libraries(SerialStudioUi PRIVATE QJoysticks)
endif()

if(MSVC)
  target_compile_options(SerialStudioUi PRIVATE /W4)
endif()

if(BUILD_COMMERCIAL AND PRODUCTION_OPTIMIZATION)
  set_target_properties(SerialStudioUi PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
  )
endif()

if(SS_UNITY_BUILD)
  set_target_properties(SerialStudioUi PROPERTIES
    UNITY_BUILD ON
    UNITY_BUILD_BATCH_SIZE ${SS_UNITY_BATCH_SIZE}
  )

  if(MSVC)
    target_compile_options(SerialStudioUi PRIVATE /bigobj)
  endif()
endif()

# UI/Alarms/AlarmAnnunciator.h embeds IO::Audio::SoundPlayer by value, which carries miniaudio structs
# whose layout depends on the MA_* switches; the define set must match SerialStudioDevices exactly.
ss_apply_miniaudio_definitions(SerialStudioUi)

if(COMMAND serial_studio_harden)
  serial_studio_harden(SerialStudioUi)
endif()
