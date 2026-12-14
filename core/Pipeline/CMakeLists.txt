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
# SerialStudioPipeline -- the acquisition and project layer (spec 0076)
#---------------------------------------------------------------------------------------------------
#
# The hotpath and everything that configures it: the frame reader and the pipeline host thread,
# the stream worker, the parsers (JS, Lua, Native), the project model and its editors, the frame
# builder with its block stager and publisher, the data tables and the DSP helpers.
#
# The rest of IO/ -- the drivers, DeviceManager, ConnectionManager -- is NOT here: it lives in
# SerialStudio::Devices. What stays is the part that runs on IO::PipelineHost's processing thread.
#
# Headers ride along with their sources so AUTOMOC sees the Q_OBJECT classes; the same entries were
# removed from the executable's HEADERS list, or moc would run twice and the link would fail on
# duplicate staticMetaObject symbols.
#
# A strict layer since spec 0077: it includes only itself and Core and Protocols, and the include
# roots and links below say exactly that. scripts/layer-verify.py fails on an include, an
# include root or a link outside that graph.
#
#---------------------------------------------------------------------------------------------------

qt_add_library(
  SerialStudioPipeline STATIC

  Platform/AppPlatform.cpp
  AppState.cpp
  IO/PipelineHost.cpp
  IO/StreamWorker.cpp
  IO/StreamWorkerPool.cpp
  IO/FrameReader.cpp
  DataModel/Scripting/ControlScript.cpp
  DataModel/Scripting/ControlScriptWorker.cpp
  DataModel/Scripting/MacroWorker.cpp
  DataModel/Scripting/MacroRunner.cpp
  DataModel/Scripting/FrameParser.cpp
  DataModel/Scripting/ParserTemplateCatalog.cpp
  DataModel/Scripting/ReplayRowCodec.cpp
  DataModel/Scripting/LineFormat.cpp
  DataModel/Scripting/JsonLeafScanner.cpp
  DataModel/Scripting/ScriptDeviceWait.cpp
  DataModel/Scripting/ScriptResult.cpp
  DataModel/Scripting/ScriptCells.cpp
  DataModel/Scripting/LuaCellCollector.cpp
  DataModel/Scripting/JsCellCollector.cpp
  DataModel/Scripting/FrameParserPipeline.cpp
  DataModel/Scripting/JsScriptEngine.cpp
  DataModel/Scripting/JsWatchdog.cpp
  DataModel/Scripting/JsWatchdogThread.cpp
  DataModel/Scripting/LuaScriptEngine.cpp
  DataModel/Scripting/LuaCompat.cpp
  DataModel/Scripting/LuaMigration.cpp
  DataModel/Scripting/LuaDeadlineHook.cpp
  DataModel/Scripting/LuaMemoryBudget.cpp
  DataModel/Scripting/ScriptDryRun.cpp
  DataModel/Scripting/InertScriptSurface.cpp
  DataModel/Scripting/TransmitScriptCheck.cpp
  DataModel/Scripting/TransmitScriptEnvironment.cpp
  DataModel/Scripting/ExpressionTransform.cpp
  DataModel/Scripting/ChecksumApi.cpp
  DataModel/Scripting/DashboardApi.cpp
  DataModel/Scripting/DeviceWriteApi.cpp
  DataModel/Scripting/ScriptApiCall.cpp
  DataModel/Scripting/ScriptTemplates.cpp
  DataModel/Scripting/CFrameParser.cpp
  DataModel/Filters/DatasetFilter.cpp
  DataModel/Filters/FilterRegistry.cpp
  DataModel/Filters/SmoothingFilters.cpp
  DataModel/Filters/FrequencyFilters.cpp
  DataModel/Filters/EstimationFilters.cpp
  DataModel/Filters/ControlFilters.cpp
  DataModel/Scripting/NativeTemplates/NativeTemplate.cpp
  DataModel/Scripting/NativeTemplates/NativeTemplateRegistry.cpp
  DataModel/Scripting/NativeTemplates/TextTemplates.cpp
  DataModel/Scripting/NativeTemplates/BinaryTemplates.cpp
  DataModel/Scripting/NativeTemplates/WireLatchTemplates.cpp
  DataModel/Scripting/NativeTemplates/MultiFrameTemplates.cpp
  DataModel/Scripting/NativeTemplates/NativeTemplateSupport.cpp
  DataModel/Scripting/NativeTemplates/BinaryPackedStruct.cpp
  DataModel/Scripting/NativeTemplates/BinaryFieldLayout.cpp
  DataModel/Scripting/NativeTemplates/BinaryJustFloat.cpp
  DataModel/Scripting/NativeTemplates/BinaryRaw.cpp
  DataModel/Scripting/NativeTemplates/BinaryHex.cpp
  DataModel/Scripting/NativeTemplates/BinaryBase64.cpp
  DataModel/Scripting/NativeTemplates/BinaryTlv.cpp
  DataModel/Scripting/NativeTemplates/BinaryCobs.cpp
  DataModel/Scripting/NativeTemplates/BinarySlip.cpp
  DataModel/Scripting/NativeTemplates/BinaryUbx.cpp
  DataModel/Scripting/NativeTemplates/BinarySirf.cpp
  DataModel/Scripting/NativeTemplates/BinaryMavlink.cpp
  DataModel/Scripting/NativeTemplates/BinaryNmea2000.cpp
  DataModel/Scripting/NativeTemplates/BinaryRtcm.cpp
  DataModel/Scripting/NativeTemplates/BinaryModbus.cpp
  DataModel/Scripting/NativeTemplates/BinaryMessagePack.cpp
  DataModel/Scripting/NativeTemplates/TextDelimited.cpp
  DataModel/Scripting/NativeTemplates/TextLineValues.cpp
  DataModel/Scripting/NativeTemplates/TextFixedWidth.cpp
  DataModel/Scripting/NativeTemplates/TextKeyValue.cpp
  DataModel/Scripting/NativeTemplates/TextIniConfig.cpp
  DataModel/Scripting/NativeTemplates/TextAtCommands.cpp
  DataModel/Scripting/NativeTemplates/TextNmea0183.cpp
  DataModel/Scripting/NativeTemplates/TextUrlEncoded.cpp
  DataModel/Scripting/NativeTemplates/TextJsonData.cpp
  DataModel/Scripting/NativeTemplates/TextXmlData.cpp
  DataModel/Scripting/NativeTemplates/TextYamlData.cpp
  DataModel/Scripting/NativeTemplates/MultiFrameBatchedSensor.cpp
  DataModel/Scripting/NativeTemplates/MultiFrameTimeSeries2d.cpp
  DataModel/Editors/EditorFormatting.cpp
  DataModel/Editors/ScriptTemplateCatalog.cpp
  DataModel/Editors/CodeFormatter.cpp
  DataModel/ProjectModel.cpp
  DataModel/Project/ProjectHistory.cpp
  DataModel/Project/PropertyHooks.cpp
  DataModel/Project/ProjectPersistence.cpp
  DataModel/Project/ProjectPresentation.cpp
  DataModel/Project/ProjectLoader.cpp
  DataModel/Project/ProjectMerge.cpp
  DataModel/Project/ProjectSealing.cpp
  DataModel/Project/ProjectFolders.cpp
  DataModel/Project/ProjectWorkspaceProfiles.cpp
  DataModel/Project/ProjectWorkspaces.cpp
  DataModel/Project/ProjectWorkspaceRefs.cpp
  DataModel/Project/ProjectFixedLayouts.cpp
  DataModel/Project/QuickPlotProject.cpp
  DataModel/Project/DeviceDeclaration.cpp
  DataModel/Project/DeclarationWatch.cpp
  DataModel/Project/DeclaredControls.cpp
  DataModel/Project/ProjectTables.cpp
  DataModel/Project/ProjectSources.cpp
  DataModel/Project/ProjectEntities.cpp
  DataModel/Project/ProjectOutputWidgets.cpp
  DataModel/Project/ProjectReparent.cpp
  DataModel/Project/ProjectBulkOps.cpp
  DataModel/Project/WorkspaceKeys.cpp
  DataModel/Importers/ProtoImporter.cpp
  DataModel/Importers/ProtoLexer.cpp
  DataModel/Importers/ProtoParser.cpp
  DataModel/ExportStructure.cpp
  DataModel/FrameBuilder.cpp
  DataModel/ReplayPlaybackEngine.cpp
  DataModel/CachedFlag.cpp
  DataModel/FrameBuilder/BlockPublisher.cpp
  DataModel/FrameBuilder/BuilderFlagAudit.cpp
  DataModel/FrameBuilder/BuilderSupport.cpp
  DataModel/FrameBuilder/BlockStager.cpp
  DataModel/FrameBuilder/SessionAnnouncer.cpp
  DataModel/FrameBuilder/DatasetFilterBank.cpp
  DataModel/FrameBuilder/ExternalWiring.cpp
  DataModel/FrameBuilder/ReplayIngest.cpp
  DataModel/FrameBuilder/ShortFrameWatch.cpp
  DataModel/FrameBuilder/LatestFrameTap.cpp
  DataModel/FrameBuilder/QuickPlotBuilder.cpp
  DataModel/FrameBuilder/QuickPlotFormatState.cpp
  DataModel/FrameBuilder/TableSnapshotChannel.cpp
  DataModel/FrameBuilder/TableScriptBridge.cpp
  DataModel/FrameBuilder/TransformCompiler.cpp
  DataModel/FrameBuilder/TransformSupport.cpp
  DataModel/FrameBuilder/TransformDispatch.cpp
  DataModel/FramePoolPolicy.cpp
  Misc/PasswordHash.cpp
  DataModel/TextCodec.cpp
  DataModel/ActionBytes.cpp
  DataModel/WidgetResolution.cpp
  DataModel/DataTable.cpp
  DataModel/RowFilterProxy.cpp
  DataModel/NotificationCenter.cpp
  Platform/AppPlatform.h
  AppState.h
  IO/PipelineHost.h
  IO/StreamWorker.h
  IO/StreamWorkerPool.h
  IO/FrameReader.h
  DataModel/Scripting/FrameParser.h
  DataModel/Scripting/ParserTemplateCatalog.h
  DataModel/Scripting/ReplayRowCodec.h
  DataModel/Scripting/LineFormat.h
  DataModel/Scripting/JsonLeafScanner.h
  DataModel/Scripting/ScriptReferenceScan.h
  DataModel/Scripting/ScriptDeviceWait.h
  DataModel/Scripting/ScriptFrameShaping.h
  DataModel/Scripting/ScriptResult.h
  DataModel/Scripting/ScriptCells.h
  DataModel/Scripting/LuaCellCollector.h
  DataModel/Scripting/JsCellCollector.h
  DataModel/Scripting/TableApiScan.h
  DataModel/Scripting/ControlScript.h
  DataModel/Scripting/ControlScriptWorker.h
  DataModel/Scripting/MacroWorker.h
  DataModel/Scripting/MacroRunner.h
  DataModel/Scripting/FrameParserPipeline.h
  DataModel/Scripting/IScriptEngine.h
  DataModel/Scripting/JsScriptEngine.h
  DataModel/Scripting/JsWatchdog.h
  DataModel/Scripting/JsWatchdogThread.h
  DataModel/Scripting/LuaScriptEngine.h
  DataModel/Scripting/LuaCompat.h
  DataModel/Scripting/LuaCompatJIT.h
  DataModel/Scripting/LuaMigration.h
  DataModel/Scripting/LuaDeadlineHook.h
  DataModel/Scripting/LuaMemoryBudget.h
  DataModel/Scripting/ScriptDryRun.h
  DataModel/Scripting/InertScriptSurface.h
  DataModel/Scripting/TransmitScriptCheck.h
  DataModel/Scripting/TransmitScriptEnvironment.h
  DataModel/Scripting/ExpressionTransform.h
  DataModel/Scripting/ChecksumApi.h
  DataModel/Scripting/DashboardApi.h
  DataModel/Scripting/DeviceWriteApi.h
  DataModel/IDashboardControl.h
  DataModel/IDashboardFrames.h
  DataModel/PipelineModules.h
  DataModel/PipelineModules.cpp
  DataModel/IReplayPlotSink.h
  DataModel/Scripting/ScriptApiCall.h
  DataModel/Scripting/ScriptTemplates.h
  DataModel/Scripting/CFrameParser.h
  DataModel/Filters/DatasetFilter.h
  DataModel/Filters/FilterRegistry.h
  DataModel/Filters/SmoothingFilters.h
  DataModel/Filters/FrequencyFilters.h
  DataModel/Filters/EstimationFilters.h
  DataModel/Filters/ControlFilters.h
  DataModel/Scripting/NativeTemplates/NativeTemplate.h
  DataModel/Scripting/NativeTemplates/NativeTemplateSupport.h
  DataModel/Scripting/NativeTemplates/BinaryPackedStruct.h
  DataModel/Scripting/NativeTemplates/BinaryFieldLayout.h
  DataModel/Scripting/NativeTemplates/BinaryJustFloat.h
  DataModel/Scripting/NativeTemplates/BinaryRaw.h
  DataModel/Scripting/NativeTemplates/BinaryHex.h
  DataModel/Scripting/NativeTemplates/BinaryBase64.h
  DataModel/Scripting/NativeTemplates/BinaryTlv.h
  DataModel/Scripting/NativeTemplates/BinaryCobs.h
  DataModel/Scripting/NativeTemplates/BinarySlip.h
  DataModel/Scripting/NativeTemplates/BinaryUbx.h
  DataModel/Scripting/NativeTemplates/BinarySirf.h
  DataModel/Scripting/NativeTemplates/BinaryMavlink.h
  DataModel/Scripting/NativeTemplates/BinaryNmea2000.h
  DataModel/Scripting/NativeTemplates/BinaryRtcm.h
  DataModel/Scripting/NativeTemplates/BinaryModbus.h
  DataModel/Scripting/NativeTemplates/BinaryMessagePack.h
  DataModel/Scripting/NativeTemplates/TextDelimited.h
  DataModel/Scripting/NativeTemplates/TextLineValues.h
  DataModel/Scripting/NativeTemplates/TextFixedWidth.h
  DataModel/Scripting/NativeTemplates/TextKeyValue.h
  DataModel/Scripting/NativeTemplates/TextIniConfig.h
  DataModel/Scripting/NativeTemplates/TextAtCommands.h
  DataModel/Scripting/NativeTemplates/TextNmea0183.h
  DataModel/Scripting/NativeTemplates/TextUrlEncoded.h
  DataModel/Scripting/NativeTemplates/TextJsonData.h
  DataModel/Scripting/NativeTemplates/TextXmlData.h
  DataModel/Scripting/NativeTemplates/TextYamlData.h
  DataModel/Scripting/NativeTemplates/MultiFrameBatchedSensor.h
  DataModel/Scripting/NativeTemplates/MultiFrameTimeSeries2d.h
  DataModel/Editors/EditorFormatting.h
  DataModel/Editors/ScriptTemplateCatalog.h
  DataModel/Editors/CodeFormatter.h
  DataModel/ProjectModel.h
  DataModel/Project/ProjectHistory.h
  DataModel/Project/PropertyHooks.h
  DataModel/Generated/DatasetRegistry.h
  DataModel/Generated/DeclarationVocabulary.h
  DataModel/Project/ProjectPersistence.h
  DataModel/Project/ProjectPresentation.h
  DataModel/Project/ProjectLoader.h
  DataModel/Project/ProjectMerge.h
  DataModel/Project/ProjectSealing.h
  DataModel/Project/ProjectFolders.h
  DataModel/Project/ProjectWorkspaceProfiles.h
  DataModel/Project/ProjectWorkspaces.h
  DataModel/Project/ProjectWorkspaceRefs.h
  DataModel/Project/ProjectFixedLayouts.h
  DataModel/Project/QuickPlotProject.h
  DataModel/Project/DeviceDeclaration.h
  DataModel/Project/DeclarationWatch.h
  DataModel/Project/DeclaredControls.h
  DataModel/Project/ProjectTables.h
  DataModel/Project/ProjectSources.h
  DataModel/Project/ProjectEntities.h
  DataModel/Project/ProjectOutputWidgets.h
  DataModel/Project/ProjectReparent.h
  DataModel/Project/ProjectBulkOps.h
  DataModel/Project/ProjectNaming.h
  DataModel/Project/WorkspaceKeys.h
  DataModel/Project/EntityKinds.h
  DataModel/Importers/ProtoImporter.h
  DataModel/Importers/ProtoLexer.h
  DataModel/Importers/ProtoParser.h
  Misc/PasswordHash.h
  DataModel/TextCodec.h
  DataModel/ActionBytes.h
  DataModel/WidgetResolution.h
  DataModel/FrameBuilder.h
  DataModel/RepublishGate.h
  DataModel/CachedFlag.h
  DataModel/FrameBuilder/BlockPublisher.h
  DataModel/FrameBuilder/BuilderFlagAudit.h
  DataModel/FrameBuilder/BuilderSupport.h
  DataModel/FrameBuilder/BlockStager.h
  DataModel/FrameBuilder/SessionAnnouncer.h
  DataModel/FrameBuilder/DatasetFilterBank.h
  DataModel/FrameBuilder/ExternalWiring.h
  DataModel/FrameBuilder/ReplayIngest.h
  DataModel/FrameBuilder/ShortFrameWatch.h
  DataModel/FrameBuilder/LatestFrameTap.h
  DataModel/FrameBuilder/QuickPlotBuilder.h
  DataModel/FrameBuilder/QuickPlotFormatState.h
  DataModel/FrameBuilder/QuickPlotReaderFraming.h
  DataModel/FrameBuilder/TableSnapshotChannel.h
  DataModel/FrameBuilder/TableScriptBridge.h
  DataModel/FrameBuilder/TransformCompiler.h
  DataModel/FrameBuilder/TransformSupport.h
  DataModel/FrameBuilder/TransformDispatch.h
  DataModel/FramePoolPolicy.h
  DataModel/DataTable.h
  DataModel/RowFilterProxy.h
  DataModel/ExportStructure.h
  DataModel/ReplayPlaybackEngine.h
  DataModel/NotificationCenter.h
  DSP.h
  DSP/FixedQueue.h
  DSPDownsample.h
)

add_library(SerialStudio::Pipeline ALIAS SerialStudioPipeline)

#---------------------------------------------------------------------------------------------------
# Pro importers
#---------------------------------------------------------------------------------------------------

if(BUILD_COMMERCIAL)
  target_sources(
    SerialStudioPipeline PRIVATE

    DataModel/Importers/AxisTicks.h
    DataModel/Importers/ImporterCommon.h
    DataModel/Importers/DBCImporter.h
    DataModel/Importers/DBCMultiplexing.h
    DataModel/Importers/ModbusRegisterMap.h
    DataModel/Importers/ModbusMapImporter.h
    DataModel/Importers/DBCImporter.cpp
    DataModel/Importers/DBCMultiplexing.cpp
    DataModel/Importers/ModbusRegisterMap.cpp
    DataModel/Importers/ModbusMapImporter.cpp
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
  SerialStudioPipeline PUBLIC

  ${CMAKE_SOURCE_DIR}/core/Pipeline
)

# luajit is the Lua parser and transform engine; QCodeEditor backs every embedded script editor
# under DataModel/Editors/.
target_link_libraries(
  SerialStudioPipeline PUBLIC

  ${QT_LIBS}

  SerialStudio::Core
  SerialStudio::Protocols

  luajit
  QCodeEditor
)


if(MSVC)
  target_compile_options(SerialStudioPipeline PRIVATE /W4)
endif()

if(BUILD_COMMERCIAL AND PRODUCTION_OPTIMIZATION)
  set_target_properties(SerialStudioPipeline PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
  )
endif()

if(SS_UNITY_BUILD)
  set_target_properties(SerialStudioPipeline PROPERTIES
    UNITY_BUILD ON
    UNITY_BUILD_BATCH_SIZE ${SS_UNITY_BATCH_SIZE}
  )

  if(MSVC)
    target_compile_options(SerialStudioPipeline PRIVATE /bigobj)
  endif()
endif()

if(COMMAND serial_studio_harden)
  serial_studio_harden(SerialStudioPipeline)
endif()
