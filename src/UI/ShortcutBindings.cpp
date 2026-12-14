module;
#include <QKeySequence>
#include <QKeyEvent>
#include <QJsonObject>
#include <array>
#include <cstddef>
#include <QString>
#include <utility>

module UI.ShortcutBindings;

namespace ArtifactCore {

namespace {

bool hasOverride(const std::array<bool, static_cast<std::size_t>(ShortcutId::Count)>& overrideSet,
                 ShortcutId id)
{
    return overrideSet[static_cast<std::size_t>(id)];
}

QKeySequence eventSequence(const QKeyEvent* event)
{
    if (!event) {
        return {};
    }

    return QKeySequence(event->key() | event->modifiers());
}

QString shortcutIdKey(ShortcutId id)
{
    switch (id) {
    case ShortcutId::Undo:
        return QStringLiteral("Undo");
    case ShortcutId::Redo:
        return QStringLiteral("Redo");
    case ShortcutId::SelectionTool:
        return QStringLiteral("SelectionTool");
    case ShortcutId::HandTool:
        return QStringLiteral("HandTool");
    case ShortcutId::ZoomTool:
        return QStringLiteral("ZoomTool");
    case ShortcutId::RotateTool:
        return QStringLiteral("RotateTool");
    case ShortcutId::AnchorPointTool:
        return QStringLiteral("AnchorPointTool");
    case ShortcutId::PlaybackToggle:
        return QStringLiteral("PlaybackToggle");
    case ShortcutId::TimelineCopySelectedKeyframes:
        return QStringLiteral("TimelineCopySelectedKeyframes");
    case ShortcutId::TimelinePasteKeyframesAtPlayhead:
        return QStringLiteral("TimelinePasteKeyframesAtPlayhead");
    case ShortcutId::TimelineSelectAllKeyframes:
        return QStringLiteral("TimelineSelectAllKeyframes");
    case ShortcutId::TimelineAddKeyframeAtPlayhead:
        return QStringLiteral("TimelineAddKeyframeAtPlayhead");
    case ShortcutId::TimelineRemoveKeyframeAtPlayhead:
        return QStringLiteral("TimelineRemoveKeyframeAtPlayhead");
    case ShortcutId::TimelineCleanKeyframes:
        return QStringLiteral("TimelineCleanKeyframes");
    case ShortcutId::TimelineJumpToFirstKeyframe:
        return QStringLiteral("TimelineJumpToFirstKeyframe");
    case ShortcutId::TimelineJumpToLastKeyframe:
        return QStringLiteral("TimelineJumpToLastKeyframe");
    case ShortcutId::TimelineJumpToNextKeyframe:
        return QStringLiteral("TimelineJumpToNextKeyframe");
    case ShortcutId::TimelineJumpToPreviousKeyframe:
        return QStringLiteral("TimelineJumpToPreviousKeyframe");
    case ShortcutId::LayerDeleteSelected:
        return QStringLiteral("LayerDeleteSelected");
    case ShortcutId::TimelineSplitLayerAtPlayhead:
        return QStringLiteral("TimelineSplitLayerAtPlayhead");
    case ShortcutId::TimelineZoomIn:
        return QStringLiteral("TimelineZoomIn");
    case ShortcutId::TimelineZoomOut:
        return QStringLiteral("TimelineZoomOut");
    case ShortcutId::TimelineZoomReset:
        return QStringLiteral("TimelineZoomReset");
    case ShortcutId::TimelineEaseIn:
        return QStringLiteral("TimelineEaseIn");
    case ShortcutId::TimelineEaseOut:
        return QStringLiteral("TimelineEaseOut");
    case ShortcutId::TimelineEaseInOut:
        return QStringLiteral("TimelineEaseInOut");
    case ShortcutId::TimelineToggleCurveEditor:
        return QStringLiteral("TimelineToggleCurveEditor");
    case ShortcutId::TimelineToggleGraphMode:
        return QStringLiteral("TimelineToggleGraphMode");
    case ShortcutId::TimelineSelectionTool:
        return QStringLiteral("TimelineSelectionTool");
    case ShortcutId::TimelineHandTool:
        return QStringLiteral("TimelineHandTool");
    case ShortcutId::TimelineZoomTool:
        return QStringLiteral("TimelineZoomTool");
    case ShortcutId::TimelineRotateTool:
        return QStringLiteral("TimelineRotateTool");
    case ShortcutId::TimelineSlideTool:
        return QStringLiteral("TimelineSlideTool");
    case ShortcutId::TimelineAddMarker:
        return QStringLiteral("TimelineAddMarker");
    case ShortcutId::TimelineNextMarker:
        return QStringLiteral("TimelineNextMarker");
    case ShortcutId::TimelinePreviousMarker:
        return QStringLiteral("TimelinePreviousMarker");
    case ShortcutId::ContentsViewerFit:
        return QStringLiteral("ContentsViewerFit");
    case ShortcutId::ContentsViewerReset:
        return QStringLiteral("ContentsViewerReset");
    case ShortcutId::ContentsViewerCompareSwap:
        return QStringLiteral("ContentsViewerCompareSwap");
    case ShortcutId::ContentsViewerAssignCompareA:
        return QStringLiteral("ContentsViewerAssignCompareA");
    case ShortcutId::ContentsViewerAssignCompareB:
        return QStringLiteral("ContentsViewerAssignCompareB");
    case ShortcutId::ContentsViewerViewer1:
        return QStringLiteral("ContentsViewerViewer1");
    case ShortcutId::ContentsViewerViewer2:
        return QStringLiteral("ContentsViewerViewer2");
    case ShortcutId::ContentsViewerViewer3:
        return QStringLiteral("ContentsViewerViewer3");
    case ShortcutId::ContentsViewerViewer4:
        return QStringLiteral("ContentsViewerViewer4");
    case ShortcutId::ProjectExpandAll:
        return QStringLiteral("ProjectExpandAll");
    case ShortcutId::ProjectCollapseAll:
        return QStringLiteral("ProjectCollapseAll");
    case ShortcutId::ProjectFocusSearch:
        return QStringLiteral("ProjectFocusSearch");
    case ShortcutId::ProjectRenameSelected:
        return QStringLiteral("ProjectRenameSelected");
    case ShortcutId::ProjectDeleteSelected:
        return QStringLiteral("ProjectDeleteSelected");
    case ShortcutId::AnimationAddKeyframe:
        return QStringLiteral("AnimationAddKeyframe");
    case ShortcutId::AnimationRemoveKeyframe:
        return QStringLiteral("AnimationRemoveKeyframe");
    case ShortcutId::AnimationSelectAllKeyframes:
        return QStringLiteral("AnimationSelectAllKeyframes");
    case ShortcutId::AnimationCopyKeyframes:
        return QStringLiteral("AnimationCopyKeyframes");
    case ShortcutId::AnimationPasteKeyframes:
        return QStringLiteral("AnimationPasteKeyframes");
    case ShortcutId::AnimationLinearInterpolation:
        return QStringLiteral("AnimationLinearInterpolation");
    case ShortcutId::AnimationHoldInterpolation:
        return QStringLiteral("AnimationHoldInterpolation");
    case ShortcutId::AnimationBezierInterpolation:
        return QStringLiteral("AnimationBezierInterpolation");
    case ShortcutId::AnimationEaseIn:
        return QStringLiteral("AnimationEaseIn");
    case ShortcutId::AnimationEaseOut:
        return QStringLiteral("AnimationEaseOut");
    case ShortcutId::AnimationEaseInOut:
        return QStringLiteral("AnimationEaseInOut");
    case ShortcutId::AnimationShowGraphEditor:
        return QStringLiteral("AnimationShowGraphEditor");
    case ShortcutId::AnimationToggleValueGraph:
        return QStringLiteral("AnimationToggleValueGraph");
    case ShortcutId::AnimationToggleVelocityGraph:
        return QStringLiteral("AnimationToggleVelocityGraph");
    case ShortcutId::AnimationGoToNextKeyframe:
        return QStringLiteral("AnimationGoToNextKeyframe");
    case ShortcutId::AnimationGoToPreviousKeyframe:
        return QStringLiteral("AnimationGoToPreviousKeyframe");
    case ShortcutId::AnimationGoToFirstKeyframe:
        return QStringLiteral("AnimationGoToFirstKeyframe");
    case ShortcutId::AnimationGoToLastKeyframe:
        return QStringLiteral("AnimationGoToLastKeyframe");
    case ShortcutId::EffectShowInspector:
        return QStringLiteral("EffectShowInspector");
    case ShortcutId::CompositionCreate:
        return QStringLiteral("CompositionCreate");
    case ShortcutId::CompositionColor:
        return QStringLiteral("CompositionColor");
    case ShortcutId::ViewZoomIn:
        return QStringLiteral("ViewZoomIn");
    case ShortcutId::ViewZoomOut:
        return QStringLiteral("ViewZoomOut");
    case ShortcutId::ViewDefaultZoom:
        return QStringLiteral("ViewDefaultZoom");
    case ShortcutId::ViewFitToScreen:
        return QStringLiteral("ViewFitToScreen");
    case ShortcutId::ViewShowGrid:
        return QStringLiteral("ViewShowGrid");
    case ShortcutId::ViewSnapToGrid:
        return QStringLiteral("ViewSnapToGrid");
    case ShortcutId::ViewShowGuides:
        return QStringLiteral("ViewShowGuides");
    case ShortcutId::ViewSnapToGuides:
        return QStringLiteral("ViewSnapToGuides");
    case ShortcutId::ViewShowRulers:
        return QStringLiteral("ViewShowRulers");
    case ShortcutId::ViewSecondaryPreview:
        return QStringLiteral("ViewSecondaryPreview");
    case ShortcutId::ViewToggleXRay:
        return QStringLiteral("ViewToggleXRay");
    case ShortcutId::ViewToggleIsolation:
        return QStringLiteral("ViewToggleIsolation");
    case ShortcutId::RenderAddCurrentToQueue:
        return QStringLiteral("RenderAddCurrentToQueue");
    case ShortcutId::RenderShowQueue:
        return QStringLiteral("RenderShowQueue");
    case ShortcutId::RenderShowManager:
        return QStringLiteral("RenderShowManager");
    case ShortcutId::RenderSettings:
        return QStringLiteral("RenderSettings");
    case ShortcutId::RenderStart:
        return QStringLiteral("RenderStart");
    case ShortcutId::LayerCreateSolid:
        return QStringLiteral("LayerCreateSolid");
    case ShortcutId::LayerCreateNull:
        return QStringLiteral("LayerCreateNull");
    case ShortcutId::LayerCreateAdjust:
        return QStringLiteral("LayerCreateAdjust");
    case ShortcutId::LayerCreateText:
        return QStringLiteral("LayerCreateText");
    case ShortcutId::LayerCreateLayerCycleForward:
        return QStringLiteral("LayerCreateLayerCycleForward");
    case ShortcutId::LayerCreateLayerCycleReverse:
        return QStringLiteral("LayerCreateLayerCycleReverse");
    case ShortcutId::LayerCreateShapeCycleForward:
        return QStringLiteral("LayerCreateShapeCycleForward");
    case ShortcutId::LayerCreateShapeCycleReverse:
        return QStringLiteral("LayerCreateShapeCycleReverse");
    case ShortcutId::LayerDuplicate:
        return QStringLiteral("LayerDuplicate");
    case ShortcutId::LayerRename:
        return QStringLiteral("LayerRename");
    case ShortcutId::LayerDelete:
        return QStringLiteral("LayerDelete");
    case ShortcutId::LayerBringToFront:
        return QStringLiteral("LayerBringToFront");
    case ShortcutId::LayerBringForward:
        return QStringLiteral("LayerBringForward");
    case ShortcutId::LayerSendBackward:
        return QStringLiteral("LayerSendBackward");
    case ShortcutId::LayerSendToBack:
        return QStringLiteral("LayerSendToBack");
    case ShortcutId::LayerAlignLeft:
        return QStringLiteral("LayerAlignLeft");
    case ShortcutId::LayerAlignHCenter:
        return QStringLiteral("LayerAlignHCenter");
    case ShortcutId::LayerAlignRight:
        return QStringLiteral("LayerAlignRight");
    case ShortcutId::LayerAlignTop:
        return QStringLiteral("LayerAlignTop");
    case ShortcutId::LayerAlignVCenter:
        return QStringLiteral("LayerAlignVCenter");
    case ShortcutId::LayerAlignBottom:
        return QStringLiteral("LayerAlignBottom");
    case ShortcutId::LayerDistributeHCenter:
        return QStringLiteral("LayerDistributeHCenter");
    case ShortcutId::LayerDistributeVCenter:
        return QStringLiteral("LayerDistributeVCenter");
    case ShortcutId::LayerDistributeSpacing:
        return QStringLiteral("LayerDistributeSpacing");
    case ShortcutId::ImportPlacementNextSizeMode:
        return QStringLiteral("ImportPlacementNextSizeMode");
    case ShortcutId::ImportPlacementPreviousSizeMode:
        return QStringLiteral("ImportPlacementPreviousSizeMode");
    case ShortcutId::ImportPlacementConfirm:
        return QStringLiteral("ImportPlacementConfirm");
    case ShortcutId::ImportPlacementCancel:
        return QStringLiteral("ImportPlacementCancel");
    case ShortcutId::ImportPlacementReset:
        return QStringLiteral("ImportPlacementReset");
    case ShortcutId::ViewUndo:
        return QStringLiteral("ViewUndo");
    case ShortcutId::ViewRedo:
        return QStringLiteral("ViewRedo");
    case ShortcutId::WorkCursorPlace:
        return QStringLiteral("WorkCursorPlace");
    case ShortcutId::WorkCursorCenter:
        return QStringLiteral("WorkCursorCenter");
    case ShortcutId::WorkCursorClear:
        return QStringLiteral("WorkCursorClear");
    case ShortcutId::ViewToggleCameraFrustum:
        return QStringLiteral("ViewToggleCameraFrustum");
    case ShortcutId::PrCopyClip:
        return QStringLiteral("PrCopyClip");
    case ShortcutId::PrCutClip:
        return QStringLiteral("PrCutClip");
    case ShortcutId::PrPasteClip:
        return QStringLiteral("PrPasteClip");
    case ShortcutId::PrSlipClip:
        return QStringLiteral("PrSlipClip");
    case ShortcutId::PrSlideClip:
        return QStringLiteral("PrSlideClip");
    case ShortcutId::PrShuttleReverse:
        return QStringLiteral("PrShuttleReverse");
    case ShortcutId::PrShuttleForward:
        return QStringLiteral("PrShuttleForward");
    case ShortcutId::PrSetInPoint:
        return QStringLiteral("PrSetInPoint");
    case ShortcutId::PrSetOutPoint:
        return QStringLiteral("PrSetOutPoint");
    case ShortcutId::PrPause: return QStringLiteral("PrPause");
    case ShortcutId::PrSeekToStart: return QStringLiteral("PrSeekToStart");
    case ShortcutId::PrSeekToEnd: return QStringLiteral("PrSeekToEnd");
    case ShortcutId::PrRippleDelete: return QStringLiteral("PrRippleDelete");
    case ShortcutId::PrAddCrossfade: return QStringLiteral("PrAddCrossfade");
    case ShortcutId::PrAddDipToBlack: return QStringLiteral("PrAddDipToBlack");
    case ShortcutId::PrAddWipeLeft: return QStringLiteral("PrAddWipeLeft");
    case ShortcutId::PrAddWipeRight: return QStringLiteral("PrAddWipeRight");
    case ShortcutId::PrShowHelp: return QStringLiteral("PrShowHelp");
    case ShortcutId::PrZoomInAlt: return QStringLiteral("PrZoomInAlt");
    case ShortcutId::CompositionViewportMoveGizmo:
        return QStringLiteral("CompositionViewportMoveGizmo");
    case ShortcutId::CompositionViewportRotateGizmo:
        return QStringLiteral("CompositionViewportRotateGizmo");
    case ShortcutId::CompositionViewportScaleGizmo:
        return QStringLiteral("CompositionViewportScaleGizmo");
    case ShortcutId::TimelineFocusSearch:
        return QStringLiteral("TimelineFocusSearch");
    case ShortcutId::TimelineClearSearch:
        return QStringLiteral("TimelineClearSearch");
    case ShortcutId::ProjectClearSearch:
        return QStringLiteral("ProjectClearSearch");
    case ShortcutId::CompositionImmersiveExit:
        return QStringLiteral("CompositionImmersiveExit");
    case ShortcutId::ProjectRefresh:
        return QStringLiteral("ProjectRefresh");
    case ShortcutId::ViewDetachedTasks:
        return QStringLiteral("ViewDetachedTasks");
    case ShortcutId::ViewToggleMagnifier:
        return QStringLiteral("ViewToggleMagnifier");
    case ShortcutId::CompositionViewportPieMenu:
        return QStringLiteral("CompositionViewportPieMenu");
    case ShortcutId::ViewBoxZoom:
        return QStringLiteral("ViewBoxZoom");
    case ShortcutId::ViewTumblePivotUnderCursor:
        return QStringLiteral("ViewTumblePivotUnderCursor");
    case ShortcutId::ViewInteractiveRenderRegion:
        return QStringLiteral("ViewInteractiveRenderRegion");
    case ShortcutId::ViewToggleLayerTypeFilter:
        return QStringLiteral("ViewToggleLayerTypeFilter");
    case ShortcutId::ViewToggleClippingWarnings:
        return QStringLiteral("ViewToggleClippingWarnings");
    case ShortcutId::ExpressionComplete:
        return QStringLiteral("ExpressionComplete");
    case ShortcutId::ExpressionFind:
        return QStringLiteral("ExpressionFind");
    case ShortcutId::ExpressionReplace:
        return QStringLiteral("ExpressionReplace");
    case ShortcutId::ExpressionFindNext:
        return QStringLiteral("ExpressionFindNext");
    case ShortcutId::ExpressionFindPrevious:
        return QStringLiteral("ExpressionFindPrevious");
    case ShortcutId::ExpressionFindClose:
        return QStringLiteral("ExpressionFindClose");
    case ShortcutId::ExpressionFontSizeIncrease:
        return QStringLiteral("ExpressionFontSizeIncrease");
    case ShortcutId::ExpressionFontSizeDecrease:
        return QStringLiteral("ExpressionFontSizeDecrease");
    case ShortcutId::ExpressionFontSizeReset:
        return QStringLiteral("ExpressionFontSizeReset");
    case ShortcutId::ExpressionToggleLineNumbers:
        return QStringLiteral("ExpressionToggleLineNumbers");
    case ShortcutId::ExpressionToggleWordWrap:
        return QStringLiteral("ExpressionToggleWordWrap");
    case ShortcutId::ProjectRevealInExplorer:
        return QStringLiteral("ProjectRevealInExplorer");
    case ShortcutId::LayerEditorFitToViewport:
        return QStringLiteral("LayerEditorFitToViewport");
    case ShortcutId::LayerEditorResetView:
        return QStringLiteral("LayerEditorResetView");
    case ShortcutId::LayerEditorZoom100:
        return QStringLiteral("LayerEditorZoom100");
    case ShortcutId::LayerEditorZoomIn:
        return QStringLiteral("LayerEditorZoomIn");
    case ShortcutId::LayerEditorZoomOut:
        return QStringLiteral("LayerEditorZoomOut");
    case ShortcutId::LayerEditorPanLeft:
        return QStringLiteral("LayerEditorPanLeft");
    case ShortcutId::LayerEditorPanRight:
        return QStringLiteral("LayerEditorPanRight");
    case ShortcutId::LayerEditorPanUp:
        return QStringLiteral("LayerEditorPanUp");
    case ShortcutId::LayerEditorPanDown:
        return QStringLiteral("LayerEditorPanDown");
    case ShortcutId::LayerEditorToggleVisible:
        return QStringLiteral("LayerEditorToggleVisible");
    case ShortcutId::LayerEditorToggleLock:
        return QStringLiteral("LayerEditorToggleLock");
    case ShortcutId::LayerEditorToggleSolo:
        return QStringLiteral("LayerEditorToggleSolo");
    case ShortcutId::LayerEditorToggleProportional:
        return QStringLiteral("LayerEditorToggleProportional");
    case ShortcutId::LayerEditorUndoView:
        return QStringLiteral("LayerEditorUndoView");
    case ShortcutId::LayerEditorRedoView:
        return QStringLiteral("LayerEditorRedoView");
    case ShortcutId::LayerEditorSurfaceEdit:
        return QStringLiteral("LayerEditorSurfaceEdit");
    case ShortcutId::LayerEditorSurfaceInspect:
        return QStringLiteral("LayerEditorSurfaceInspect");
    case ShortcutId::LayerEditorSurfaceImpact:
        return QStringLiteral("LayerEditorSurfaceImpact");
    case ShortcutId::LayerEditorDisplayColor:
        return QStringLiteral("LayerEditorDisplayColor");
    case ShortcutId::LayerEditorDisplayAlpha:
        return QStringLiteral("LayerEditorDisplayAlpha");
    case ShortcutId::LayerEditorDisplayMask:
        return QStringLiteral("LayerEditorDisplayMask");
    case ShortcutId::LayerEditorDisplayWireframe:
        return QStringLiteral("LayerEditorDisplayWireframe");
    case ShortcutId::LayerEditorModalGrab:
        return QStringLiteral("LayerEditorModalGrab");
    case ShortcutId::LayerEditorModalRotate:
        return QStringLiteral("LayerEditorModalRotate");
    case ShortcutId::LayerEditorModalScale:
        return QStringLiteral("LayerEditorModalScale");
    case ShortcutId::LayerEditorModalInset:
        return QStringLiteral("LayerEditorModalInset");
    case ShortcutId::LayerEditorShapeExtrude:
        return QStringLiteral("LayerEditorShapeExtrude");
    case ShortcutId::LayerEditorShapeToggleClosed:
        return QStringLiteral("LayerEditorShapeToggleClosed");
    case ShortcutId::LayerEditorShapeSelectAll:
        return QStringLiteral("LayerEditorShapeSelectAll");
    case ShortcutId::TimelineFindNext:
        return QStringLiteral("TimelineFindNext");
    case ShortcutId::TimelineFindPrevious:
        return QStringLiteral("TimelineFindPrevious");
    case ShortcutId::TimelineFindNextEnter:
        return QStringLiteral("TimelineFindNextEnter");
    case ShortcutId::TimelineFindNextEnterPad:
        return QStringLiteral("TimelineFindNextEnterPad");
    case ShortcutId::TimelineFindPreviousEnter:
        return QStringLiteral("TimelineFindPreviousEnter");
    case ShortcutId::TimelineFindPreviousEnterPad:
        return QStringLiteral("TimelineFindPreviousEnterPad");
    case ShortcutId::WorkspaceDefaultMode:
        return QStringLiteral("WorkspaceDefaultMode");
    case ShortcutId::WorkspaceAnimationMode:
        return QStringLiteral("WorkspaceAnimationMode");
    case ShortcutId::WorkspaceCompositingMode:
        return QStringLiteral("WorkspaceCompositingMode");
    case ShortcutId::WorkspaceAudioMode:
        return QStringLiteral("WorkspaceAudioMode");
    case ShortcutId::CommandPaletteToggle:
        return QStringLiteral("CommandPaletteToggle");
    case ShortcutId::FocusModeToggle:
        return QStringLiteral("FocusModeToggle");
    case ShortcutId::FocusModeExit:
        return QStringLiteral("FocusModeExit");
    case ShortcutId::DockImmersiveToggle:
        return QStringLiteral("DockImmersiveToggle");
    case ShortcutId::FocusReviewPlayToggle:
        return QStringLiteral("FocusReviewPlayToggle");
    case ShortcutId::FocusReviewStepPrevious:
        return QStringLiteral("FocusReviewStepPrevious");
    case ShortcutId::FocusReviewStepNext:
        return QStringLiteral("FocusReviewStepNext");
    case ShortcutId::CurveEditorToggleBufferCurve:
        return QStringLiteral("CurveEditorToggleBufferCurve");
    case ShortcutId::CurveEditorToggleNormalizedView:
        return QStringLiteral("CurveEditorToggleNormalizedView");
    case ShortcutId::CurveEditorFrameSelection:
        return QStringLiteral("CurveEditorFrameSelection");
    case ShortcutId::CurveEditorSelectAllKeys:
        return QStringLiteral("CurveEditorSelectAllKeys");
    case ShortcutId::CurveEditorClearSelection:
        return QStringLiteral("CurveEditorClearSelection");
    case ShortcutId::CurveEditorSetKeyValuePrompt:
        return QStringLiteral("CurveEditorSetKeyValuePrompt");
    case ShortcutId::CurveEditorSetKeyFramePrompt:
        return QStringLiteral("CurveEditorSetKeyFramePrompt");
    case ShortcutId::CurveEditorDeleteKeys:
        return QStringLiteral("CurveEditorDeleteKeys");
    case ShortcutId::CurveEditorDeleteKeysBackspace:
        return QStringLiteral("CurveEditorDeleteKeysBackspace");
    case ShortcutId::CurveEditorDeleteKeysX:
        return QStringLiteral("CurveEditorDeleteKeysX");
    case ShortcutId::CurveEditorCopyKeys:
        return QStringLiteral("CurveEditorCopyKeys");
    case ShortcutId::CurveEditorPasteKeys:
        return QStringLiteral("CurveEditorPasteKeys");
    case ShortcutId::CurveEditorCloneKeys:
        return QStringLiteral("CurveEditorCloneKeys");
    case ShortcutId::LayerDeleteSelectedBackspace:
        return QStringLiteral("LayerDeleteSelectedBackspace");
    case ShortcutId::TimelineSetWorkAreaStart:
        return QStringLiteral("TimelineSetWorkAreaStart");
    case ShortcutId::TimelineSetWorkAreaEnd:
        return QStringLiteral("TimelineSetWorkAreaEnd");
    case ShortcutId::Count:
        break;
    }
    return QStringLiteral("Shortcut");
}

} // namespace

ShortcutBindings::ShortcutBindings()
{
    resetToDefaults();
}

ShortcutBindings& ShortcutBindings::instance()
{
    static ShortcutBindings bindings;
    return bindings;
}

QString shortcutDisplayName(ShortcutId id)
{
    switch (id) {
    case ShortcutId::Undo:
        return QStringLiteral("Undo");
    case ShortcutId::Redo:
        return QStringLiteral("Redo");
    case ShortcutId::SelectionTool:
        return QStringLiteral("Selection Tool");
    case ShortcutId::HandTool:
        return QStringLiteral("Hand Tool");
    case ShortcutId::ZoomTool:
        return QStringLiteral("Zoom Tool");
    case ShortcutId::RotateTool:
        return QStringLiteral("Rotate Tool");
    case ShortcutId::AnchorPointTool:
        return QStringLiteral("Anchor Tool");
    case ShortcutId::PlaybackToggle:
        return QStringLiteral("Playback Toggle");
    case ShortcutId::TimelineCopySelectedKeyframes:
        return QStringLiteral("Timeline Copy Selected Keyframes");
    case ShortcutId::TimelinePasteKeyframesAtPlayhead:
        return QStringLiteral("Timeline Paste Keyframes at Playhead");
    case ShortcutId::TimelineSelectAllKeyframes:
        return QStringLiteral("Timeline Select All Keyframes");
    case ShortcutId::TimelineAddKeyframeAtPlayhead:
        return QStringLiteral("Timeline Add Keyframe at Playhead");
    case ShortcutId::TimelineRemoveKeyframeAtPlayhead:
        return QStringLiteral("Timeline Remove Keyframe at Playhead");
    case ShortcutId::TimelineCleanKeyframes:
        return QStringLiteral("Timeline Clean Keyframes");
    case ShortcutId::TimelineJumpToFirstKeyframe:
        return QStringLiteral("Timeline Jump to First Keyframe");
    case ShortcutId::TimelineJumpToLastKeyframe:
        return QStringLiteral("Timeline Jump to Last Keyframe");
    case ShortcutId::TimelineJumpToNextKeyframe:
        return QStringLiteral("Timeline Jump to Next Keyframe");
    case ShortcutId::TimelineJumpToPreviousKeyframe:
        return QStringLiteral("Timeline Jump to Previous Keyframe");
    case ShortcutId::LayerDeleteSelected:
        return QStringLiteral("Delete Selected Layers");
    case ShortcutId::TimelineSplitLayerAtPlayhead:
        return QStringLiteral("Split Layer at Playhead");
    case ShortcutId::TimelineZoomIn:
        return QStringLiteral("Timeline Zoom In");
    case ShortcutId::TimelineZoomOut:
        return QStringLiteral("Timeline Zoom Out");
    case ShortcutId::TimelineZoomReset:
        return QStringLiteral("Timeline Zoom Reset");
    case ShortcutId::TimelineEaseIn:
        return QStringLiteral("Timeline Ease In");
    case ShortcutId::TimelineEaseOut:
        return QStringLiteral("Timeline Ease Out");
    case ShortcutId::TimelineEaseInOut:
        return QStringLiteral("Timeline Ease In/Out");
    case ShortcutId::TimelineToggleCurveEditor:
        return QStringLiteral("Timeline Toggle Curve Editor");
    case ShortcutId::TimelineToggleGraphMode:
        return QStringLiteral("Timeline Toggle Graph Mode");
    case ShortcutId::TimelineSelectionTool:
        return QStringLiteral("Timeline Selection Tool");
    case ShortcutId::TimelineHandTool:
        return QStringLiteral("Timeline Hand Tool");
    case ShortcutId::TimelineZoomTool:
        return QStringLiteral("Timeline Zoom Tool");
    case ShortcutId::TimelineRotateTool:
        return QStringLiteral("Timeline Rotate Tool");
    case ShortcutId::TimelineSlideTool:
        return QStringLiteral("Timeline Slide Tool");
    case ShortcutId::TimelineAddMarker:
        return QStringLiteral("Timeline Add Marker");
    case ShortcutId::TimelineNextMarker:
        return QStringLiteral("Timeline Next Marker");
    case ShortcutId::TimelinePreviousMarker:
        return QStringLiteral("Timeline Previous Marker");
    case ShortcutId::ContentsViewerFit:
        return QStringLiteral("Contents Viewer Fit");
    case ShortcutId::ContentsViewerReset:
        return QStringLiteral("Contents Viewer Reset");
    case ShortcutId::ContentsViewerCompareSwap:
        return QStringLiteral("Contents Viewer Compare Swap");
    case ShortcutId::ContentsViewerAssignCompareA:
        return QStringLiteral("Contents Viewer Assign Compare A");
    case ShortcutId::ContentsViewerAssignCompareB:
        return QStringLiteral("Contents Viewer Assign Compare B");
    case ShortcutId::ContentsViewerViewer1:
        return QStringLiteral("Contents Viewer 1");
    case ShortcutId::ContentsViewerViewer2:
        return QStringLiteral("Contents Viewer 2");
    case ShortcutId::ContentsViewerViewer3:
        return QStringLiteral("Contents Viewer 3");
    case ShortcutId::ContentsViewerViewer4:
        return QStringLiteral("Contents Viewer 4");
    case ShortcutId::ProjectExpandAll:
        return QStringLiteral("Project Expand All");
    case ShortcutId::ProjectCollapseAll:
        return QStringLiteral("Project Collapse All");
    case ShortcutId::ProjectFocusSearch:
        return QStringLiteral("Project Focus Search");
    case ShortcutId::ProjectRenameSelected:
        return QStringLiteral("Project Rename Selected");
    case ShortcutId::ProjectDeleteSelected:
        return QStringLiteral("Project Delete Selected");
    case ShortcutId::AnimationAddKeyframe:
        return QStringLiteral("Animation Add Keyframe");
    case ShortcutId::AnimationRemoveKeyframe:
        return QStringLiteral("Animation Remove Keyframe");
    case ShortcutId::AnimationSelectAllKeyframes:
        return QStringLiteral("Animation Select All Keyframes");
    case ShortcutId::AnimationCopyKeyframes:
        return QStringLiteral("Animation Copy Keyframes");
    case ShortcutId::AnimationPasteKeyframes:
        return QStringLiteral("Animation Paste Keyframes");
    case ShortcutId::AnimationLinearInterpolation:
        return QStringLiteral("Animation Linear Interpolation");
    case ShortcutId::AnimationHoldInterpolation:
        return QStringLiteral("Animation Hold Interpolation");
    case ShortcutId::AnimationBezierInterpolation:
        return QStringLiteral("Animation Bezier Interpolation");
    case ShortcutId::AnimationEaseIn:
        return QStringLiteral("Animation Ease In");
    case ShortcutId::AnimationEaseOut:
        return QStringLiteral("Animation Ease Out");
    case ShortcutId::AnimationEaseInOut:
        return QStringLiteral("Animation Ease In/Out");
    case ShortcutId::AnimationShowGraphEditor:
        return QStringLiteral("Animation Show Graph Editor");
    case ShortcutId::AnimationToggleValueGraph:
        return QStringLiteral("Animation Toggle Value Graph");
    case ShortcutId::AnimationToggleVelocityGraph:
        return QStringLiteral("Animation Toggle Velocity Graph");
    case ShortcutId::AnimationGoToNextKeyframe:
        return QStringLiteral("Animation Go To Next Keyframe");
    case ShortcutId::AnimationGoToPreviousKeyframe:
        return QStringLiteral("Animation Go To Previous Keyframe");
    case ShortcutId::AnimationGoToFirstKeyframe:
        return QStringLiteral("Animation Go To First Keyframe");
    case ShortcutId::AnimationGoToLastKeyframe:
        return QStringLiteral("Animation Go To Last Keyframe");
    case ShortcutId::EffectShowInspector:
        return QStringLiteral("Effect Show Inspector");
    case ShortcutId::CompositionCreate:
        return QStringLiteral("Composition Create");
    case ShortcutId::CompositionColor:
        return QStringLiteral("Composition Color");
    case ShortcutId::ViewZoomIn:
        return QStringLiteral("View Zoom In");
    case ShortcutId::ViewZoomOut:
        return QStringLiteral("View Zoom Out");
    case ShortcutId::ViewDefaultZoom:
        return QStringLiteral("View Default Zoom");
    case ShortcutId::ViewFitToScreen:
        return QStringLiteral("View Fit To Screen");
    case ShortcutId::ViewShowGrid:
        return QStringLiteral("View Show Grid");
    case ShortcutId::ViewSnapToGrid:
        return QStringLiteral("View Snap To Grid");
    case ShortcutId::ViewShowGuides:
        return QStringLiteral("View Show Guides");
    case ShortcutId::ViewSnapToGuides:
        return QStringLiteral("View Snap To Guides");
    case ShortcutId::ViewShowRulers:
        return QStringLiteral("View Show Rulers");
    case ShortcutId::ViewSecondaryPreview:
        return QStringLiteral("View Secondary Preview");
    case ShortcutId::ViewToggleXRay:
        return QStringLiteral("View Toggle X-Ray");
    case ShortcutId::ViewToggleIsolation:
        return QStringLiteral("View Toggle Isolation");
    case ShortcutId::RenderAddCurrentToQueue:
        return QStringLiteral("Render Add Current To Queue");
    case ShortcutId::RenderShowQueue:
        return QStringLiteral("Render Show Queue");
    case ShortcutId::RenderShowManager:
        return QStringLiteral("Render Show Manager");
    case ShortcutId::RenderSettings:
        return QStringLiteral("Render Settings");
    case ShortcutId::RenderStart:
        return QStringLiteral("Render Start");
    case ShortcutId::LayerCreateSolid:
        return QStringLiteral("Layer Create Solid");
    case ShortcutId::LayerCreateNull:
        return QStringLiteral("Layer Create Null");
    case ShortcutId::LayerCreateAdjust:
        return QStringLiteral("Layer Create Adjust");
    case ShortcutId::LayerCreateText:
        return QStringLiteral("Layer Create Text");
    case ShortcutId::LayerCreateLayerCycleForward:
        return QStringLiteral("Layer Create Layer Cycle Forward");
    case ShortcutId::LayerCreateLayerCycleReverse:
        return QStringLiteral("Layer Create Layer Cycle Reverse");
    case ShortcutId::LayerCreateShapeCycleForward:
        return QStringLiteral("Layer Create Shape Cycle Forward");
    case ShortcutId::LayerCreateShapeCycleReverse:
        return QStringLiteral("Layer Create Shape Cycle Reverse");
    case ShortcutId::LayerDuplicate:
        return QStringLiteral("Layer Duplicate");
    case ShortcutId::LayerRename:
        return QStringLiteral("Layer Rename");
    case ShortcutId::LayerDelete:
        return QStringLiteral("Layer Delete");
    case ShortcutId::LayerBringToFront:
        return QStringLiteral("Layer Bring To Front");
    case ShortcutId::LayerBringForward:
        return QStringLiteral("Layer Bring Forward");
    case ShortcutId::LayerSendBackward:
        return QStringLiteral("Layer Send Backward");
    case ShortcutId::LayerSendToBack:
        return QStringLiteral("Layer Send To Back");
    case ShortcutId::LayerAlignLeft:
        return QStringLiteral("Layer Align Left");
    case ShortcutId::LayerAlignHCenter:
        return QStringLiteral("Layer Align HCenter");
    case ShortcutId::LayerAlignRight:
        return QStringLiteral("Layer Align Right");
    case ShortcutId::LayerAlignTop:
        return QStringLiteral("Layer Align Top");
    case ShortcutId::LayerAlignVCenter:
        return QStringLiteral("Layer Align VCenter");
    case ShortcutId::LayerAlignBottom:
        return QStringLiteral("Layer Align Bottom");
    case ShortcutId::LayerDistributeHCenter:
        return QStringLiteral("Layer Distribute HCenter");
    case ShortcutId::LayerDistributeVCenter:
        return QStringLiteral("Layer Distribute VCenter");
    case ShortcutId::LayerDistributeSpacing:
        return QStringLiteral("Layer Distribute Spacing");
    case ShortcutId::ImportPlacementNextSizeMode:
        return QStringLiteral("Import Placement Next Size Mode");
    case ShortcutId::ImportPlacementPreviousSizeMode:
        return QStringLiteral("Import Placement Previous Size Mode");
    case ShortcutId::ImportPlacementConfirm:
        return QStringLiteral("Import Placement Confirm");
    case ShortcutId::ImportPlacementCancel:
        return QStringLiteral("Import Placement Cancel");
    case ShortcutId::ImportPlacementReset:
        return QStringLiteral("Import Placement Reset");
    case ShortcutId::ViewUndo:
        return QStringLiteral("View Undo");
    case ShortcutId::ViewRedo:
        return QStringLiteral("View Redo");
    case ShortcutId::WorkCursorPlace:
        return QStringLiteral("Place Work Cursor");
    case ShortcutId::WorkCursorCenter:
        return QStringLiteral("Center Work Cursor");
    case ShortcutId::WorkCursorClear:
        return QStringLiteral("Clear Work Cursor");
    case ShortcutId::ViewToggleCameraFrustum:
        return QStringLiteral("View Toggle Camera Frustum");
    case ShortcutId::PrCopyClip:
        return QStringLiteral("Premiere Copy Clip");
    case ShortcutId::PrCutClip:
        return QStringLiteral("Premiere Cut Clip");
    case ShortcutId::PrPasteClip:
        return QStringLiteral("Premiere Paste Clip");
    case ShortcutId::PrSlipClip:
        return QStringLiteral("Premiere Slip Clip");
    case ShortcutId::PrSlideClip:
        return QStringLiteral("Premiere Slide Clip");
    case ShortcutId::PrShuttleReverse:
        return QStringLiteral("Premiere Shuttle Reverse");
    case ShortcutId::PrShuttleForward:
        return QStringLiteral("Premiere Shuttle Forward");
    case ShortcutId::PrSetInPoint:
        return QStringLiteral("Premiere Set In Point");
    case ShortcutId::PrSetOutPoint:
        return QStringLiteral("Premiere Set Out Point");
    case ShortcutId::PrPause: return QStringLiteral("Premiere Pause");
    case ShortcutId::PrSeekToStart: return QStringLiteral("Premiere Seek To Start");
    case ShortcutId::PrSeekToEnd: return QStringLiteral("Premiere Seek To End");
    case ShortcutId::PrRippleDelete: return QStringLiteral("Premiere Ripple Delete");
    case ShortcutId::PrAddCrossfade: return QStringLiteral("Premiere Add Crossfade");
    case ShortcutId::PrAddDipToBlack: return QStringLiteral("Premiere Add Dip To Black");
    case ShortcutId::PrAddWipeLeft: return QStringLiteral("Premiere Add Wipe Left");
    case ShortcutId::PrAddWipeRight: return QStringLiteral("Premiere Add Wipe Right");
    case ShortcutId::PrShowHelp: return QStringLiteral("Premiere Show Keyboard Shortcuts");
    case ShortcutId::PrZoomInAlt: return QStringLiteral("Premiere Timeline Zoom In (Alternate)");
    case ShortcutId::CompositionViewportMoveGizmo:
        return QStringLiteral("Composition Viewport Move Gizmo");
    case ShortcutId::CompositionViewportRotateGizmo:
        return QStringLiteral("Composition Viewport Rotate Gizmo");
    case ShortcutId::CompositionViewportScaleGizmo:
        return QStringLiteral("Composition Viewport Scale Gizmo");
    case ShortcutId::TimelineFocusSearch:
        return QStringLiteral("Timeline Focus Search");
    case ShortcutId::TimelineClearSearch:
        return QStringLiteral("Timeline Clear Search");
    case ShortcutId::ProjectClearSearch:
        return QStringLiteral("Project Clear Search");
    case ShortcutId::CompositionImmersiveExit:
        return QStringLiteral("Composition Immersive Exit");
    case ShortcutId::ProjectRefresh:
        return QStringLiteral("Project Refresh");
    case ShortcutId::ViewDetachedTasks:
        return QStringLiteral("View Detached Tasks");
    case ShortcutId::ViewToggleMagnifier:
        return QStringLiteral("View Toggle Magnifier");
    case ShortcutId::CompositionViewportPieMenu:
        return QStringLiteral("Composition Viewport Pie Menu");
    case ShortcutId::ViewBoxZoom:
        return QStringLiteral("View Box Zoom");
    case ShortcutId::ViewTumblePivotUnderCursor:
        return QStringLiteral("View Tumble Pivot Under Cursor");
    case ShortcutId::ViewInteractiveRenderRegion:
        return QStringLiteral("View Interactive Render Region");
    case ShortcutId::ViewToggleLayerTypeFilter:
        return QStringLiteral("View Toggle Layer Type Filter");
    case ShortcutId::ViewToggleClippingWarnings:
        return QStringLiteral("View Toggle Clipping Warnings");
    case ShortcutId::ExpressionComplete:
        return QStringLiteral("Expression Complete Suggestion");
    case ShortcutId::ExpressionFind:
        return QStringLiteral("Expression Find");
    case ShortcutId::ExpressionReplace:
        return QStringLiteral("Expression Replace");
    case ShortcutId::ExpressionFindNext:
        return QStringLiteral("Expression Find Next Match");
    case ShortcutId::ExpressionFindPrevious:
        return QStringLiteral("Expression Find Previous Match");
    case ShortcutId::ExpressionFindClose:
        return QStringLiteral("Expression Close Find Bar");
    case ShortcutId::ExpressionFontSizeIncrease:
        return QStringLiteral("Expression Increase Font Size");
    case ShortcutId::ExpressionFontSizeDecrease:
        return QStringLiteral("Expression Decrease Font Size");
    case ShortcutId::ExpressionFontSizeReset:
        return QStringLiteral("Expression Reset Font Size");
    case ShortcutId::ExpressionToggleLineNumbers:
        return QStringLiteral("Expression Toggle Line Numbers");
    case ShortcutId::ExpressionToggleWordWrap:
        return QStringLiteral("Expression Toggle Word Wrap");
    case ShortcutId::ProjectRevealInExplorer:
        return QStringLiteral("Project Reveal In Explorer");
    case ShortcutId::LayerEditorFitToViewport:
        return QStringLiteral("Layer Editor Fit To Viewport");
    case ShortcutId::LayerEditorResetView:
        return QStringLiteral("Layer Editor Reset View");
    case ShortcutId::LayerEditorZoom100:
        return QStringLiteral("Layer Editor Zoom 100%");
    case ShortcutId::LayerEditorZoomIn:
        return QStringLiteral("Layer Editor Zoom In");
    case ShortcutId::LayerEditorZoomOut:
        return QStringLiteral("Layer Editor Zoom Out");
    case ShortcutId::LayerEditorPanLeft:
        return QStringLiteral("Layer Editor Pan Left");
    case ShortcutId::LayerEditorPanRight:
        return QStringLiteral("Layer Editor Pan Right");
    case ShortcutId::LayerEditorPanUp:
        return QStringLiteral("Layer Editor Pan Up");
    case ShortcutId::LayerEditorPanDown:
        return QStringLiteral("Layer Editor Pan Down");
    case ShortcutId::LayerEditorToggleVisible:
        return QStringLiteral("Layer Editor Toggle Visibility");
    case ShortcutId::LayerEditorToggleLock:
        return QStringLiteral("Layer Editor Toggle Lock");
    case ShortcutId::LayerEditorToggleSolo:
        return QStringLiteral("Layer Editor Toggle Solo");
    case ShortcutId::LayerEditorToggleProportional:
        return QStringLiteral("Layer Editor Toggle Proportional Editing");
    case ShortcutId::LayerEditorUndoView:
        return QStringLiteral("Layer Editor Undo View");
    case ShortcutId::LayerEditorRedoView:
        return QStringLiteral("Layer Editor Redo View");
    case ShortcutId::LayerEditorSurfaceEdit:
        return QStringLiteral("Layer Editor Surface Edit");
    case ShortcutId::LayerEditorSurfaceInspect:
        return QStringLiteral("Layer Editor Surface Inspect");
    case ShortcutId::LayerEditorSurfaceImpact:
        return QStringLiteral("Layer Editor Surface Impact");
    case ShortcutId::LayerEditorDisplayColor:
        return QStringLiteral("Layer Editor Display Color");
    case ShortcutId::LayerEditorDisplayAlpha:
        return QStringLiteral("Layer Editor Display Alpha");
    case ShortcutId::LayerEditorDisplayMask:
        return QStringLiteral("Layer Editor Display Mask");
    case ShortcutId::LayerEditorDisplayWireframe:
        return QStringLiteral("Layer Editor Display Wireframe");
    case ShortcutId::LayerEditorModalGrab:
        return QStringLiteral("Layer Editor Grab");
    case ShortcutId::LayerEditorModalRotate:
        return QStringLiteral("Layer Editor Rotate");
    case ShortcutId::LayerEditorModalScale:
        return QStringLiteral("Layer Editor Scale");
    case ShortcutId::LayerEditorModalInset:
        return QStringLiteral("Layer Editor Inset");
    case ShortcutId::LayerEditorShapeExtrude:
        return QStringLiteral("Layer Editor Extrude Shape");
    case ShortcutId::LayerEditorShapeToggleClosed:
        return QStringLiteral("Layer Editor Toggle Path Closed");
    case ShortcutId::LayerEditorShapeSelectAll:
        return QStringLiteral("Layer Editor Select All Shape Vertices");
    case ShortcutId::TimelineFindNext:
        return QStringLiteral("Timeline Find Next");
    case ShortcutId::TimelineFindPrevious:
        return QStringLiteral("Timeline Find Previous");
    case ShortcutId::TimelineFindNextEnter:
        return QStringLiteral("Timeline Find Next (Enter)");
    case ShortcutId::TimelineFindNextEnterPad:
        return QStringLiteral("Timeline Find Next (Enter Pad)");
    case ShortcutId::TimelineFindPreviousEnter:
        return QStringLiteral("Timeline Find Previous (Enter)");
    case ShortcutId::TimelineFindPreviousEnterPad:
        return QStringLiteral("Timeline Find Previous (Enter Pad)");
    case ShortcutId::WorkspaceDefaultMode:
        return QStringLiteral("Workspace Default Mode");
    case ShortcutId::WorkspaceAnimationMode:
        return QStringLiteral("Workspace Animation Mode");
    case ShortcutId::WorkspaceCompositingMode:
        return QStringLiteral("Workspace Compositing Mode");
    case ShortcutId::WorkspaceAudioMode:
        return QStringLiteral("Workspace Audio Mode");
    case ShortcutId::CommandPaletteToggle:
        return QStringLiteral("Command Palette Toggle");
    case ShortcutId::FocusModeToggle:
        return QStringLiteral("Focus Mode Toggle");
    case ShortcutId::FocusModeExit:
        return QStringLiteral("Focus Mode Exit");
    case ShortcutId::DockImmersiveToggle:
        return QStringLiteral("Dock Immersive Toggle");
    case ShortcutId::FocusReviewPlayToggle:
        return QStringLiteral("Focus Review Play Toggle");
    case ShortcutId::FocusReviewStepPrevious:
        return QStringLiteral("Focus Review Step Previous");
    case ShortcutId::FocusReviewStepNext:
        return QStringLiteral("Focus Review Step Next");
    case ShortcutId::CurveEditorToggleBufferCurve:
        return QStringLiteral("Curve Editor Toggle Buffer Curve");
    case ShortcutId::CurveEditorToggleNormalizedView:
        return QStringLiteral("Curve Editor Toggle Normalized View");
    case ShortcutId::CurveEditorFrameSelection:
        return QStringLiteral("Curve Editor Frame Selection");
    case ShortcutId::CurveEditorSelectAllKeys:
        return QStringLiteral("Curve Editor Select All Keys");
    case ShortcutId::CurveEditorClearSelection:
        return QStringLiteral("Curve Editor Clear Selection");
    case ShortcutId::CurveEditorSetKeyValuePrompt:
        return QStringLiteral("Curve Editor Set Key Value Prompt");
    case ShortcutId::CurveEditorSetKeyFramePrompt:
        return QStringLiteral("Curve Editor Set Key Frame Prompt");
    case ShortcutId::CurveEditorDeleteKeys:
        return QStringLiteral("Curve Editor Delete Keys");
    case ShortcutId::CurveEditorDeleteKeysBackspace:
        return QStringLiteral("Curve Editor Delete Keys (Backspace)");
    case ShortcutId::CurveEditorDeleteKeysX:
        return QStringLiteral("Curve Editor Delete Keys (X)");
    case ShortcutId::CurveEditorCopyKeys:
        return QStringLiteral("Curve Editor Copy Keys");
    case ShortcutId::CurveEditorPasteKeys:
        return QStringLiteral("Curve Editor Paste Keys");
    case ShortcutId::CurveEditorCloneKeys:
        return QStringLiteral("Curve Editor Clone Keys");
    case ShortcutId::LayerDeleteSelectedBackspace:
        return QStringLiteral("Layer Delete Selected (Backspace)");
    case ShortcutId::TimelineSetWorkAreaStart:
        return QStringLiteral("Timeline Set Work Area Start");
    case ShortcutId::TimelineSetWorkAreaEnd:
        return QStringLiteral("Timeline Set Work Area End");
    case ShortcutId::Count:
        break;
    }
    return QStringLiteral("Shortcut");
}

std::array<ShortcutId, static_cast<std::size_t>(ShortcutId::Count)> allShortcutIds()
{
    return {
        ShortcutId::Undo,
        ShortcutId::Redo,
        ShortcutId::SelectionTool,
        ShortcutId::HandTool,
        ShortcutId::ZoomTool,
        ShortcutId::RotateTool,
        ShortcutId::AnchorPointTool,
        ShortcutId::PlaybackToggle,
        ShortcutId::TimelineCopySelectedKeyframes,
        ShortcutId::TimelinePasteKeyframesAtPlayhead,
        ShortcutId::TimelineSelectAllKeyframes,
        ShortcutId::TimelineAddKeyframeAtPlayhead,
        ShortcutId::TimelineRemoveKeyframeAtPlayhead,
        ShortcutId::TimelineCleanKeyframes,
        ShortcutId::TimelineJumpToFirstKeyframe,
        ShortcutId::TimelineJumpToLastKeyframe,
        ShortcutId::TimelineJumpToNextKeyframe,
        ShortcutId::TimelineJumpToPreviousKeyframe,
        ShortcutId::LayerDeleteSelected,
        ShortcutId::TimelineSplitLayerAtPlayhead,
        ShortcutId::TimelineZoomIn,
        ShortcutId::TimelineZoomOut,
        ShortcutId::TimelineZoomReset,
        ShortcutId::TimelineEaseIn,
        ShortcutId::TimelineEaseOut,
        ShortcutId::TimelineEaseInOut,
        ShortcutId::TimelineToggleCurveEditor,
        ShortcutId::TimelineToggleGraphMode,
        ShortcutId::TimelineSelectionTool,
        ShortcutId::TimelineHandTool,
        ShortcutId::TimelineZoomTool,
        ShortcutId::TimelineRotateTool,
        ShortcutId::TimelineSlideTool,
        ShortcutId::TimelineAddMarker,
        ShortcutId::TimelineNextMarker,
        ShortcutId::TimelinePreviousMarker,
        ShortcutId::ContentsViewerFit,
        ShortcutId::ContentsViewerReset,
        ShortcutId::ContentsViewerCompareSwap,
        ShortcutId::ContentsViewerAssignCompareA,
        ShortcutId::ContentsViewerAssignCompareB,
        ShortcutId::ContentsViewerViewer1,
        ShortcutId::ContentsViewerViewer2,
        ShortcutId::ContentsViewerViewer3,
        ShortcutId::ContentsViewerViewer4,
        ShortcutId::ProjectExpandAll,
        ShortcutId::ProjectCollapseAll,
        ShortcutId::ProjectFocusSearch,
        ShortcutId::ProjectRenameSelected,
        ShortcutId::ProjectDeleteSelected,
        ShortcutId::AnimationAddKeyframe,
        ShortcutId::AnimationRemoveKeyframe,
        ShortcutId::AnimationSelectAllKeyframes,
        ShortcutId::AnimationCopyKeyframes,
        ShortcutId::AnimationPasteKeyframes,
        ShortcutId::AnimationLinearInterpolation,
        ShortcutId::AnimationHoldInterpolation,
        ShortcutId::AnimationBezierInterpolation,
        ShortcutId::AnimationEaseIn,
        ShortcutId::AnimationEaseOut,
        ShortcutId::AnimationEaseInOut,
        ShortcutId::AnimationShowGraphEditor,
        ShortcutId::AnimationToggleValueGraph,
        ShortcutId::AnimationToggleVelocityGraph,
        ShortcutId::AnimationGoToNextKeyframe,
        ShortcutId::AnimationGoToPreviousKeyframe,
        ShortcutId::AnimationGoToFirstKeyframe,
        ShortcutId::AnimationGoToLastKeyframe,
        ShortcutId::EffectShowInspector,
        ShortcutId::CompositionCreate,
        ShortcutId::CompositionColor,
        ShortcutId::ViewZoomIn,
        ShortcutId::ViewZoomOut,
        ShortcutId::ViewDefaultZoom,
        ShortcutId::ViewFitToScreen,
        ShortcutId::ViewShowGrid,
        ShortcutId::ViewSnapToGrid,
        ShortcutId::ViewShowGuides,
        ShortcutId::ViewSnapToGuides,
        ShortcutId::ViewShowRulers,
        ShortcutId::ViewSecondaryPreview,
        ShortcutId::ViewToggleXRay,
        ShortcutId::ViewToggleIsolation,
        ShortcutId::RenderAddCurrentToQueue,
        ShortcutId::RenderShowQueue,
        ShortcutId::RenderShowManager,
        ShortcutId::RenderSettings,
        ShortcutId::RenderStart,
        ShortcutId::LayerCreateSolid,
        ShortcutId::LayerCreateNull,
        ShortcutId::LayerCreateAdjust,
        ShortcutId::LayerCreateText,
        ShortcutId::LayerCreateLayerCycleForward,
        ShortcutId::LayerCreateLayerCycleReverse,
        ShortcutId::LayerCreateShapeCycleForward,
        ShortcutId::LayerCreateShapeCycleReverse,
        ShortcutId::LayerDuplicate,
        ShortcutId::LayerRename,
        ShortcutId::LayerDelete,
        ShortcutId::LayerBringToFront,
        ShortcutId::LayerBringForward,
        ShortcutId::LayerSendBackward,
        ShortcutId::LayerSendToBack,
        ShortcutId::LayerAlignLeft,
        ShortcutId::LayerAlignHCenter,
        ShortcutId::LayerAlignRight,
        ShortcutId::LayerAlignTop,
        ShortcutId::LayerAlignVCenter,
        ShortcutId::LayerAlignBottom,
        ShortcutId::LayerDistributeHCenter,
        ShortcutId::LayerDistributeVCenter,
        ShortcutId::LayerDistributeSpacing,
        ShortcutId::ImportPlacementNextSizeMode,
        ShortcutId::ImportPlacementPreviousSizeMode,
        ShortcutId::ImportPlacementConfirm,
        ShortcutId::ImportPlacementCancel,
        ShortcutId::ImportPlacementReset,
        ShortcutId::ViewUndo,
        ShortcutId::ViewRedo,
        ShortcutId::WorkCursorPlace,
        ShortcutId::WorkCursorCenter,
        ShortcutId::WorkCursorClear,
        ShortcutId::ViewToggleCameraFrustum,
        ShortcutId::PrCopyClip,
        ShortcutId::PrCutClip,
        ShortcutId::PrPasteClip,
        ShortcutId::PrSlipClip,
        ShortcutId::PrSlideClip,
        ShortcutId::PrShuttleReverse,
        ShortcutId::PrShuttleForward,
        ShortcutId::PrSetInPoint,
        ShortcutId::PrSetOutPoint,
        ShortcutId::PrPause,
        ShortcutId::PrSeekToStart,
        ShortcutId::PrSeekToEnd,
        ShortcutId::PrRippleDelete,
        ShortcutId::PrAddCrossfade,
        ShortcutId::PrAddDipToBlack,
        ShortcutId::PrAddWipeLeft,
        ShortcutId::PrAddWipeRight,
        ShortcutId::PrShowHelp,
        ShortcutId::PrZoomInAlt,
        ShortcutId::CompositionViewportMoveGizmo,
        ShortcutId::CompositionViewportRotateGizmo,
        ShortcutId::CompositionViewportScaleGizmo,
        ShortcutId::TimelineFocusSearch,
        ShortcutId::TimelineClearSearch,
        ShortcutId::ProjectClearSearch,
        ShortcutId::CompositionImmersiveExit,
        ShortcutId::ProjectRefresh,
        ShortcutId::ViewDetachedTasks,
        ShortcutId::ViewToggleMagnifier,
        ShortcutId::CompositionViewportPieMenu,
        // These viewport IDs were appended after the original list. Keep them
        // in the persisted/settings enumeration as well as the runtime table.
        ShortcutId::ViewBoxZoom,
        ShortcutId::ViewTumblePivotUnderCursor,
        ShortcutId::ViewInteractiveRenderRegion,
        ShortcutId::ViewToggleLayerTypeFilter,
        ShortcutId::ViewToggleClippingWarnings,
        // Expression editor IDs, appended in the same order as the enum so the
        // ordinal-based row lookup in the settings table stays aligned.
        ShortcutId::ExpressionComplete,
        ShortcutId::ExpressionFind,
        ShortcutId::ExpressionReplace,
        ShortcutId::ExpressionFindNext,
        ShortcutId::ExpressionFindPrevious,
        ShortcutId::ExpressionFindClose,
        ShortcutId::ExpressionFontSizeIncrease,
        ShortcutId::ExpressionFontSizeDecrease,
        ShortcutId::ExpressionFontSizeReset,
        ShortcutId::ExpressionToggleLineNumbers,
        ShortcutId::ExpressionToggleWordWrap,
        ShortcutId::ProjectRevealInExplorer,
        // Layer Editor IDs, appended in enum order so the ordinal-based row
        // lookup in the settings table stays aligned.
        ShortcutId::LayerEditorFitToViewport,
        ShortcutId::LayerEditorResetView,
        ShortcutId::LayerEditorZoom100,
        ShortcutId::LayerEditorZoomIn,
        ShortcutId::LayerEditorZoomOut,
        ShortcutId::LayerEditorPanLeft,
        ShortcutId::LayerEditorPanRight,
        ShortcutId::LayerEditorPanUp,
        ShortcutId::LayerEditorPanDown,
        ShortcutId::LayerEditorToggleVisible,
        ShortcutId::LayerEditorToggleLock,
        ShortcutId::LayerEditorToggleSolo,
        ShortcutId::LayerEditorToggleProportional,
        ShortcutId::LayerEditorUndoView,
        ShortcutId::LayerEditorRedoView,
        ShortcutId::LayerEditorSurfaceEdit,
        ShortcutId::LayerEditorSurfaceInspect,
        ShortcutId::LayerEditorSurfaceImpact,
        ShortcutId::LayerEditorDisplayColor,
        ShortcutId::LayerEditorDisplayAlpha,
        ShortcutId::LayerEditorDisplayMask,
        ShortcutId::LayerEditorDisplayWireframe,
        ShortcutId::LayerEditorModalGrab,
        ShortcutId::LayerEditorModalRotate,
        ShortcutId::LayerEditorModalScale,
        ShortcutId::LayerEditorModalInset,
        ShortcutId::LayerEditorShapeExtrude,
        ShortcutId::LayerEditorShapeToggleClosed,
        ShortcutId::LayerEditorShapeSelectAll,
        ShortcutId::TimelineFindNext,
        ShortcutId::TimelineFindPrevious,
        ShortcutId::TimelineFindNextEnter,
        ShortcutId::TimelineFindNextEnterPad,
        ShortcutId::TimelineFindPreviousEnter,
        ShortcutId::TimelineFindPreviousEnterPad,
        ShortcutId::WorkspaceDefaultMode,
        ShortcutId::WorkspaceAnimationMode,
        ShortcutId::WorkspaceCompositingMode,
        ShortcutId::WorkspaceAudioMode,
        ShortcutId::CommandPaletteToggle,
        ShortcutId::FocusModeToggle,
        ShortcutId::FocusModeExit,
        ShortcutId::DockImmersiveToggle,
        ShortcutId::FocusReviewPlayToggle,
        ShortcutId::FocusReviewStepPrevious,
        ShortcutId::FocusReviewStepNext,
        ShortcutId::CurveEditorToggleBufferCurve,
        ShortcutId::CurveEditorToggleNormalizedView,
        ShortcutId::CurveEditorFrameSelection,
        ShortcutId::CurveEditorSelectAllKeys,
        ShortcutId::CurveEditorClearSelection,
        ShortcutId::CurveEditorSetKeyValuePrompt,
        ShortcutId::CurveEditorSetKeyFramePrompt,
        ShortcutId::CurveEditorDeleteKeys,
        ShortcutId::CurveEditorDeleteKeysBackspace,
        ShortcutId::CurveEditorDeleteKeysX,
        ShortcutId::CurveEditorCopyKeys,
        ShortcutId::CurveEditorPasteKeys,
        ShortcutId::CurveEditorCloneKeys,
        ShortcutId::LayerDeleteSelectedBackspace,
        ShortcutId::TimelineSetWorkAreaStart,
        ShortcutId::TimelineSetWorkAreaEnd,
    };
}

void ShortcutBindings::resetToDefaults()
{
    overrideSet_.fill(false);
    overrides_.fill(QKeySequence());
    defaults_[index(ShortcutId::Undo)] = QKeySequence::Undo;
    defaults_[index(ShortcutId::Redo)] = QKeySequence::Redo;
    defaults_[index(ShortcutId::SelectionTool)] = QKeySequence(Qt::Key_V);
    defaults_[index(ShortcutId::HandTool)] = QKeySequence(Qt::Key_H);
    defaults_[index(ShortcutId::ZoomTool)] = QKeySequence(Qt::Key_Z);
    defaults_[index(ShortcutId::RotateTool)] = QKeySequence(Qt::Key_W);
    defaults_[index(ShortcutId::AnchorPointTool)] = QKeySequence(Qt::Key_Y);
    defaults_[index(ShortcutId::PlaybackToggle)] = QKeySequence(Qt::Key_Space);
    defaults_[index(ShortcutId::CompositionViewportPieMenu)] =
        QKeySequence(Qt::Key_Tab);
    // P0-1 Box zoom: Houdini-style modifier + drag. UI resolves the
    // modifier via ShortcutBindings::matches(); no fixed-key fallback.
    defaults_[index(ShortcutId::ViewBoxZoom)] =
        QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_B);
    // P0-2 Tumble pivot under cursor. Space is shared with PlaybackToggle
    // (Space alone); the Z modifier makes it a distinct binding.
    defaults_[index(ShortcutId::ViewTumblePivotUnderCursor)] =
        QKeySequence(Qt::Key_Z);
    // P0-3a Interactive Render Region toggle. The default begins a marquee
    // on the next mouse press; a release without movement clears.
    defaults_[index(ShortcutId::ViewInteractiveRenderRegion)] =
        QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_R);
    // P0-4 Toggle Layer Type Filter palette entry. The default is empty
    // (no shortcut) because the menu is the primary surface for per-
    // category selection; users can bind this to a key if they want it.
    defaults_[index(ShortcutId::ViewToggleLayerTypeFilter)] =
        QKeySequence();
    // P1-10 toggle false-color clipping warnings in the focused viewport.
    defaults_[index(ShortcutId::ViewToggleClippingWarnings)] =
        QKeySequence(Qt::CTRL | Qt::ALT | Qt::SHIFT | Qt::Key_E);
    defaults_[index(ShortcutId::TimelineCopySelectedKeyframes)] = QKeySequence(Qt::CTRL | Qt::Key_C);
    defaults_[index(ShortcutId::TimelinePasteKeyframesAtPlayhead)] = QKeySequence(Qt::CTRL | Qt::Key_V);
    defaults_[index(ShortcutId::TimelineSelectAllKeyframes)] = QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_A);
    defaults_[index(ShortcutId::TimelineAddKeyframeAtPlayhead)] = QKeySequence(Qt::Key_Insert);
    defaults_[index(ShortcutId::TimelineRemoveKeyframeAtPlayhead)] = QKeySequence(Qt::Key_Backspace);
    defaults_[index(ShortcutId::TimelineCleanKeyframes)] = QKeySequence(Qt::CTRL | Qt::Key_Delete);
    defaults_[index(ShortcutId::TimelineJumpToFirstKeyframe)] = QKeySequence(Qt::CTRL | Qt::Key_Home);
    defaults_[index(ShortcutId::TimelineJumpToLastKeyframe)] = QKeySequence(Qt::CTRL | Qt::Key_End);
    defaults_[index(ShortcutId::TimelineJumpToNextKeyframe)] = QKeySequence(Qt::CTRL | Qt::Key_PageDown);
    defaults_[index(ShortcutId::TimelineJumpToPreviousKeyframe)] = QKeySequence(Qt::CTRL | Qt::Key_PageUp);
    defaults_[index(ShortcutId::LayerDeleteSelected)] = QKeySequence(QKeySequence::Delete);
    defaults_[index(ShortcutId::TimelineSplitLayerAtPlayhead)] = QKeySequence(Qt::ALT | Qt::Key_S);
    defaults_[index(ShortcutId::TimelineZoomIn)] = QKeySequence(Qt::CTRL | Qt::Key_Equal);
    defaults_[index(ShortcutId::TimelineZoomOut)] = QKeySequence(Qt::CTRL | Qt::Key_Minus);
    defaults_[index(ShortcutId::TimelineZoomReset)] = QKeySequence(Qt::CTRL | Qt::Key_0);
    defaults_[index(ShortcutId::TimelineEaseIn)] = QKeySequence(Qt::SHIFT | Qt::Key_F9);
    defaults_[index(ShortcutId::TimelineEaseOut)] = QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F9);
    defaults_[index(ShortcutId::TimelineEaseInOut)] = QKeySequence(Qt::Key_F9);
    defaults_[index(ShortcutId::TimelineToggleCurveEditor)] = QKeySequence(Qt::CTRL | Qt::Key_G);
    defaults_[index(ShortcutId::TimelineToggleGraphMode)] = QKeySequence(Qt::Key_Tab);
    defaults_[index(ShortcutId::TimelineSelectionTool)] = QKeySequence(Qt::Key_V);
    defaults_[index(ShortcutId::TimelineHandTool)] = QKeySequence(Qt::Key_H);
    defaults_[index(ShortcutId::TimelineZoomTool)] = QKeySequence(Qt::Key_Z);
    defaults_[index(ShortcutId::TimelineRotateTool)] = QKeySequence(Qt::Key_R);
    defaults_[index(ShortcutId::TimelineSlideTool)] = QKeySequence(Qt::Key_S);
    defaults_[index(ShortcutId::TimelineAddMarker)] = QKeySequence(Qt::Key_M);
    defaults_[index(ShortcutId::TimelineNextMarker)] = QKeySequence(Qt::SHIFT | Qt::Key_M);
    defaults_[index(ShortcutId::TimelinePreviousMarker)] = QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_M);
    defaults_[index(ShortcutId::ContentsViewerFit)] = QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_0);
    defaults_[index(ShortcutId::ContentsViewerReset)] = QKeySequence(Qt::CTRL | Qt::Key_0);
    defaults_[index(ShortcutId::ContentsViewerCompareSwap)] = QKeySequence(Qt::Key_Tab);
    defaults_[index(ShortcutId::ContentsViewerAssignCompareA)] = QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_A);
    defaults_[index(ShortcutId::ContentsViewerAssignCompareB)] = QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_B);
    defaults_[index(ShortcutId::ContentsViewerViewer1)] = QKeySequence(Qt::CTRL | Qt::Key_1);
    defaults_[index(ShortcutId::ContentsViewerViewer2)] = QKeySequence(Qt::CTRL | Qt::Key_2);
    defaults_[index(ShortcutId::ContentsViewerViewer3)] = QKeySequence(Qt::CTRL | Qt::Key_3);
    defaults_[index(ShortcutId::ContentsViewerViewer4)] = QKeySequence(Qt::CTRL | Qt::Key_4);
    defaults_[index(ShortcutId::ProjectExpandAll)] = QKeySequence(Qt::Key_Asterisk);
    defaults_[index(ShortcutId::ProjectCollapseAll)] = QKeySequence(Qt::SHIFT | Qt::Key_Asterisk);
    defaults_[index(ShortcutId::ProjectFocusSearch)] = QKeySequence::Find;
    defaults_[index(ShortcutId::ProjectRenameSelected)] = QKeySequence(Qt::Key_F2);
    defaults_[index(ShortcutId::ProjectDeleteSelected)] = QKeySequence::Delete;
    defaults_[index(ShortcutId::AnimationAddKeyframe)] = QKeySequence(Qt::ALT | Qt::SHIFT | Qt::Key_K);
    defaults_[index(ShortcutId::AnimationRemoveKeyframe)] = QKeySequence(Qt::ALT | Qt::Key_K);
    defaults_[index(ShortcutId::AnimationSelectAllKeyframes)] = QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_A);
    defaults_[index(ShortcutId::AnimationCopyKeyframes)] = QKeySequence(Qt::CTRL | Qt::Key_C);
    defaults_[index(ShortcutId::AnimationPasteKeyframes)] = QKeySequence(Qt::CTRL | Qt::Key_V);
    defaults_[index(ShortcutId::AnimationLinearInterpolation)] = QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_1);
    defaults_[index(ShortcutId::AnimationHoldInterpolation)] = QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_5);
    defaults_[index(ShortcutId::AnimationBezierInterpolation)] = QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_6);
    defaults_[index(ShortcutId::AnimationEaseIn)] = QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_2);
    defaults_[index(ShortcutId::AnimationEaseOut)] = QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_3);
    defaults_[index(ShortcutId::AnimationEaseInOut)] = QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_4);
    defaults_[index(ShortcutId::AnimationShowGraphEditor)] = QKeySequence(Qt::SHIFT | Qt::Key_F3);
    defaults_[index(ShortcutId::AnimationToggleValueGraph)] = QKeySequence(Qt::ALT | Qt::Key_G);
    defaults_[index(ShortcutId::AnimationToggleVelocityGraph)] = QKeySequence(Qt::ALT | Qt::SHIFT | Qt::Key_G);
    defaults_[index(ShortcutId::AnimationGoToNextKeyframe)] = QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_K);
    defaults_[index(ShortcutId::AnimationGoToPreviousKeyframe)] = QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_J);
    defaults_[index(ShortcutId::AnimationGoToFirstKeyframe)] = QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Home);
    defaults_[index(ShortcutId::AnimationGoToLastKeyframe)] = QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_End);
    defaults_[index(ShortcutId::EffectShowInspector)] = QKeySequence(Qt::Key_F3);
    defaults_[index(ShortcutId::CompositionCreate)] = QKeySequence(Qt::CTRL | Qt::Key_N);
    defaults_[index(ShortcutId::CompositionColor)] = QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_B);
    defaults_[index(ShortcutId::ViewZoomIn)] = QKeySequence(Qt::CTRL | Qt::Key_Equal);
    defaults_[index(ShortcutId::ViewZoomOut)] = QKeySequence(Qt::CTRL | Qt::Key_Minus);
    defaults_[index(ShortcutId::ViewDefaultZoom)] = QKeySequence(Qt::CTRL | Qt::Key_Slash);
    defaults_[index(ShortcutId::ViewFitToScreen)] = QKeySequence(Qt::SHIFT | Qt::Key_Slash);
    defaults_[index(ShortcutId::ViewShowGrid)] = QKeySequence(QStringLiteral("Ctrl+'"));
    defaults_[index(ShortcutId::ViewSnapToGrid)] = QKeySequence(QStringLiteral("Ctrl+Shift+'"));
    defaults_[index(ShortcutId::ViewShowGuides)] = QKeySequence(QStringLiteral("Ctrl+;"));
    defaults_[index(ShortcutId::ViewSnapToGuides)] = QKeySequence(QStringLiteral("Ctrl+Shift+;"));
    defaults_[index(ShortcutId::ViewShowRulers)] = QKeySequence(QStringLiteral("Ctrl+R"));
    defaults_[index(ShortcutId::ViewSecondaryPreview)] = QKeySequence(Qt::Key_F12);
    defaults_[index(ShortcutId::ViewToggleXRay)] = QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_X);
    defaults_[index(ShortcutId::ViewToggleIsolation)] = QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_I);
    defaults_[index(ShortcutId::ViewToggleCameraFrustum)] = QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_O);
    defaults_[index(ShortcutId::CompositionViewportMoveGizmo)] = QKeySequence(Qt::Key_G);
    defaults_[index(ShortcutId::CompositionViewportRotateGizmo)] = QKeySequence(Qt::Key_R);
    defaults_[index(ShortcutId::CompositionViewportScaleGizmo)] = QKeySequence(Qt::Key_S);
    defaults_[index(ShortcutId::TimelineFocusSearch)] = QKeySequence(Qt::CTRL | Qt::Key_F);
    defaults_[index(ShortcutId::TimelineClearSearch)] = QKeySequence(Qt::CTRL | Qt::Key_K);
    defaults_[index(ShortcutId::ProjectClearSearch)] = QKeySequence(Qt::CTRL | Qt::Key_K);
    defaults_[index(ShortcutId::CompositionImmersiveExit)] = QKeySequence(Qt::Key_Escape);
    defaults_[index(ShortcutId::ProjectRefresh)] = QKeySequence(Qt::Key_F5);
    defaults_[index(ShortcutId::PrCopyClip)] = QKeySequence::Copy;
    defaults_[index(ShortcutId::PrCutClip)] = QKeySequence::Cut;
    defaults_[index(ShortcutId::PrPasteClip)] = QKeySequence::Paste;
    defaults_[index(ShortcutId::PrSlipClip)] = QKeySequence(Qt::Key_S);
    defaults_[index(ShortcutId::PrSlideClip)] = QKeySequence(Qt::Key_D);
    defaults_[index(ShortcutId::PrShuttleReverse)] = QKeySequence(Qt::Key_J);
    defaults_[index(ShortcutId::PrShuttleForward)] = QKeySequence(Qt::Key_L);
    defaults_[index(ShortcutId::PrSetInPoint)] = QKeySequence(Qt::Key_I);
    defaults_[index(ShortcutId::PrSetOutPoint)] = QKeySequence(Qt::Key_O);
    defaults_[index(ShortcutId::PrPause)] = QKeySequence(Qt::Key_K);
    defaults_[index(ShortcutId::PrSeekToStart)] = QKeySequence(Qt::Key_Home);
    defaults_[index(ShortcutId::PrSeekToEnd)] = QKeySequence(Qt::Key_End);
    defaults_[index(ShortcutId::PrRippleDelete)] = QKeySequence(Qt::SHIFT | Qt::Key_Delete);
    defaults_[index(ShortcutId::PrAddCrossfade)] = QKeySequence(Qt::Key_T);
    defaults_[index(ShortcutId::PrAddDipToBlack)] = QKeySequence(Qt::SHIFT | Qt::Key_T);
    defaults_[index(ShortcutId::PrAddWipeLeft)] = QKeySequence(Qt::Key_W);
    defaults_[index(ShortcutId::PrAddWipeRight)] = QKeySequence(Qt::SHIFT | Qt::Key_W);
    defaults_[index(ShortcutId::PrShowHelp)] = QKeySequence(Qt::SHIFT | Qt::Key_Slash);
    defaults_[index(ShortcutId::PrZoomInAlt)] = QKeySequence(Qt::Key_Equal);
    defaults_[index(ShortcutId::RenderAddCurrentToQueue)] = QKeySequence(Qt::CTRL | Qt::Key_M);
    defaults_[index(ShortcutId::RenderShowQueue)] = QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_R);
    defaults_[index(ShortcutId::RenderShowManager)] = QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_R);
    defaults_[index(ShortcutId::RenderSettings)] = QKeySequence(Qt::CTRL | Qt::Key_K);
    defaults_[index(ShortcutId::RenderStart)] = QKeySequence(Qt::Key_F12);
    defaults_[index(ShortcutId::LayerCreateSolid)] = QKeySequence(Qt::CTRL | Qt::Key_Y);
    defaults_[index(ShortcutId::LayerCreateNull)] = QKeySequence(Qt::CTRL | Qt::ALT | Qt::SHIFT | Qt::Key_Y);
    defaults_[index(ShortcutId::LayerCreateAdjust)] = QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Y);
    defaults_[index(ShortcutId::LayerCreateText)] = QKeySequence(Qt::CTRL | Qt::ALT | Qt::SHIFT | Qt::Key_T);
    defaults_[index(ShortcutId::LayerCreateLayerCycleForward)] = QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_N);
    defaults_[index(ShortcutId::LayerCreateLayerCycleReverse)] = QKeySequence(Qt::CTRL | Qt::ALT | Qt::SHIFT | Qt::Key_N);
    defaults_[index(ShortcutId::LayerCreateShapeCycleForward)] = QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_S);
    defaults_[index(ShortcutId::LayerCreateShapeCycleReverse)] = QKeySequence(Qt::CTRL | Qt::ALT | Qt::SHIFT | Qt::Key_S);
    defaults_[index(ShortcutId::LayerDuplicate)] = QKeySequence(Qt::CTRL | Qt::Key_D);
    defaults_[index(ShortcutId::LayerRename)] = QKeySequence(Qt::Key_F2);
    defaults_[index(ShortcutId::LayerDelete)] = QKeySequence(Qt::Key_Delete);
    defaults_[index(ShortcutId::LayerBringToFront)] = QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_BracketRight);
    defaults_[index(ShortcutId::LayerBringForward)] = QKeySequence(Qt::CTRL | Qt::Key_BracketRight);
    defaults_[index(ShortcutId::LayerSendBackward)] = QKeySequence(Qt::CTRL | Qt::Key_BracketLeft);
    defaults_[index(ShortcutId::LayerSendToBack)] = QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_BracketLeft);
    defaults_[index(ShortcutId::LayerAlignLeft)] = QKeySequence(Qt::ALT | Qt::Key_1);
    defaults_[index(ShortcutId::LayerAlignHCenter)] = QKeySequence(Qt::ALT | Qt::Key_2);
    defaults_[index(ShortcutId::LayerAlignRight)] = QKeySequence(Qt::ALT | Qt::Key_3);
    defaults_[index(ShortcutId::LayerAlignTop)] = QKeySequence(Qt::ALT | Qt::Key_4);
    defaults_[index(ShortcutId::LayerAlignVCenter)] = QKeySequence(Qt::ALT | Qt::Key_5);
    defaults_[index(ShortcutId::LayerAlignBottom)] = QKeySequence(Qt::ALT | Qt::Key_6);
    defaults_[index(ShortcutId::LayerDistributeHCenter)] = QKeySequence(Qt::ALT | Qt::SHIFT | Qt::Key_2);
    defaults_[index(ShortcutId::LayerDistributeVCenter)] = QKeySequence(Qt::ALT | Qt::SHIFT | Qt::Key_5);
    defaults_[index(ShortcutId::LayerDistributeSpacing)] = QKeySequence(Qt::ALT | Qt::SHIFT | Qt::Key_S);
    defaults_[index(ShortcutId::ImportPlacementNextSizeMode)] = QKeySequence(Qt::Key_S);
    defaults_[index(ShortcutId::ImportPlacementPreviousSizeMode)] = QKeySequence(Qt::SHIFT | Qt::Key_S);
    defaults_[index(ShortcutId::ImportPlacementConfirm)] = QKeySequence(Qt::Key_Return);
    defaults_[index(ShortcutId::ImportPlacementCancel)] = QKeySequence(Qt::Key_Escape);
    defaults_[index(ShortcutId::ImportPlacementReset)] = QKeySequence(Qt::Key_R);
    defaults_[index(ShortcutId::ViewUndo)] = QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z);
    defaults_[index(ShortcutId::ViewRedo)] = QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Y);
    defaults_[index(ShortcutId::WorkCursorPlace)] = QKeySequence(Qt::ALT | Qt::Key_C);
    defaults_[index(ShortcutId::WorkCursorCenter)] = QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_C);
    defaults_[index(ShortcutId::WorkCursorClear)] = QKeySequence(Qt::ALT | Qt::SHIFT | Qt::Key_C);
    defaults_[index(ShortcutId::ViewToggleMagnifier)] = QKeySequence(Qt::ALT | Qt::Key_Z);

    // Panel.ExpressionEditor. These default to the conventional editor keys.
    // Ctrl+F/Ctrl+H/F3/Shift+F3/Alt+L/Alt+Z are unused app-wide, and
    // Ctrl+= / Ctrl+- / Ctrl+0 are shared with Workspace.Timeline zoom — legal
    // because bindings only conflict inside the same context and the
    // expression editor consumes them on its own focused text control.
    defaults_[index(ShortcutId::ExpressionComplete)] = QKeySequence(Qt::Key_Tab);
    defaults_[index(ShortcutId::ExpressionFind)] = QKeySequence(Qt::CTRL | Qt::Key_F);
    defaults_[index(ShortcutId::ExpressionReplace)] = QKeySequence(Qt::CTRL | Qt::Key_H);
    defaults_[index(ShortcutId::ExpressionFindNext)] = QKeySequence(Qt::Key_F3);
    defaults_[index(ShortcutId::ExpressionFindPrevious)] =
        QKeySequence(Qt::SHIFT | Qt::Key_F3);
    // Escape closes the find bar. It is only consumed while the find bar is
    // open, so it never shadows the cancel path of any other surface.
    defaults_[index(ShortcutId::ExpressionFindClose)] = QKeySequence(Qt::Key_Escape);
    defaults_[index(ShortcutId::ExpressionFontSizeIncrease)] =
        QKeySequence(Qt::CTRL | Qt::Key_Equal);
    defaults_[index(ShortcutId::ExpressionFontSizeDecrease)] =
        QKeySequence(Qt::CTRL | Qt::Key_Minus);
    defaults_[index(ShortcutId::ExpressionFontSizeReset)] = QKeySequence(Qt::CTRL | Qt::Key_0);
    defaults_[index(ShortcutId::ExpressionToggleLineNumbers)] = QKeySequence(Qt::ALT | Qt::Key_L);
    defaults_[index(ShortcutId::ExpressionToggleWordWrap)] = QKeySequence(Qt::ALT | Qt::Key_Z);
    // Keep this unbound by default; R is reserved for the standard rotate
    // operation and already has other context-sensitive assignments.
    defaults_[index(ShortcutId::ProjectRevealInExplorer)] = QKeySequence();
    // Layer Editor. These reproduce the fixed keys that previously lived in
    // LayerEditorViewKeyInputController / LayerEditorKeyInputController, so
    // migrating to these IDs must not change what the panel does by default.
    // Context is the Layer Solo View, so key overlap with composition-view
    // bindings is intentional and resolved by widget focus.
    defaults_[index(ShortcutId::LayerEditorFitToViewport)] = QKeySequence(Qt::Key_F);
    defaults_[index(ShortcutId::LayerEditorResetView)] = QKeySequence(Qt::Key_R);
    defaults_[index(ShortcutId::LayerEditorZoom100)] = QKeySequence(Qt::Key_1);
    defaults_[index(ShortcutId::LayerEditorZoomIn)] = QKeySequence(Qt::Key_Plus);
    defaults_[index(ShortcutId::LayerEditorZoomOut)] = QKeySequence(Qt::Key_Minus);
    defaults_[index(ShortcutId::LayerEditorPanLeft)] = QKeySequence(Qt::Key_Left);
    defaults_[index(ShortcutId::LayerEditorPanRight)] = QKeySequence(Qt::Key_Right);
    defaults_[index(ShortcutId::LayerEditorPanUp)] = QKeySequence(Qt::Key_Up);
    defaults_[index(ShortcutId::LayerEditorPanDown)] = QKeySequence(Qt::Key_Down);
    defaults_[index(ShortcutId::LayerEditorToggleVisible)] = QKeySequence(Qt::ALT | Qt::Key_V);
    defaults_[index(ShortcutId::LayerEditorToggleLock)] = QKeySequence(Qt::ALT | Qt::Key_L);
    defaults_[index(ShortcutId::LayerEditorToggleSolo)] = QKeySequence(Qt::ALT | Qt::Key_S);
    defaults_[index(ShortcutId::LayerEditorToggleProportional)] = QKeySequence(Qt::Key_O);
    defaults_[index(ShortcutId::LayerEditorUndoView)] = QKeySequence(Qt::CTRL | Qt::Key_Z);
    defaults_[index(ShortcutId::LayerEditorRedoView)] =
        QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z, Qt::CTRL | Qt::Key_Y);
    defaults_[index(ShortcutId::LayerEditorSurfaceEdit)] = QKeySequence(Qt::ALT | Qt::Key_1);
    defaults_[index(ShortcutId::LayerEditorSurfaceInspect)] = QKeySequence(Qt::ALT | Qt::Key_2);
    defaults_[index(ShortcutId::LayerEditorSurfaceImpact)] = QKeySequence(Qt::ALT | Qt::Key_3);
    defaults_[index(ShortcutId::LayerEditorDisplayColor)] = QKeySequence(Qt::ALT | Qt::Key_C);
    defaults_[index(ShortcutId::LayerEditorDisplayAlpha)] = QKeySequence(Qt::ALT | Qt::Key_A);
    defaults_[index(ShortcutId::LayerEditorDisplayMask)] = QKeySequence(Qt::ALT | Qt::Key_M);
    defaults_[index(ShortcutId::LayerEditorDisplayWireframe)] = QKeySequence(Qt::ALT | Qt::Key_W);
    defaults_[index(ShortcutId::LayerEditorModalGrab)] = QKeySequence(Qt::Key_G);
    defaults_[index(ShortcutId::LayerEditorModalRotate)] = QKeySequence(Qt::Key_R);
    defaults_[index(ShortcutId::LayerEditorModalScale)] = QKeySequence(Qt::Key_S);
    defaults_[index(ShortcutId::LayerEditorModalInset)] = QKeySequence(Qt::Key_I);
    defaults_[index(ShortcutId::LayerEditorShapeExtrude)] = QKeySequence(Qt::Key_E);
    defaults_[index(ShortcutId::LayerEditorShapeToggleClosed)] = QKeySequence(Qt::Key_F);
    defaults_[index(ShortcutId::LayerEditorShapeSelectAll)] = QKeySequence(Qt::Key_A);
    defaults_[index(ShortcutId::TimelineFindNext)] = QKeySequence(Qt::Key_F3);
    defaults_[index(ShortcutId::TimelineFindPrevious)] =
        QKeySequence(Qt::SHIFT | Qt::Key_F3);
    defaults_[index(ShortcutId::TimelineFindNextEnter)] =
        QKeySequence(Qt::Key_Return);
    defaults_[index(ShortcutId::TimelineFindNextEnterPad)] =
        QKeySequence(Qt::Key_Enter);
    defaults_[index(ShortcutId::TimelineFindPreviousEnter)] =
        QKeySequence(Qt::SHIFT | Qt::Key_Return);
    defaults_[index(ShortcutId::TimelineFindPreviousEnterPad)] =
        QKeySequence(Qt::SHIFT | Qt::Key_Enter);
    defaults_[index(ShortcutId::WorkspaceDefaultMode)] =
        QKeySequence(Qt::CTRL | Qt::Key_1);
    defaults_[index(ShortcutId::WorkspaceAnimationMode)] =
        QKeySequence(Qt::CTRL | Qt::Key_2);
    defaults_[index(ShortcutId::WorkspaceCompositingMode)] =
        QKeySequence(Qt::CTRL | Qt::Key_3);
    defaults_[index(ShortcutId::WorkspaceAudioMode)] =
        QKeySequence(Qt::CTRL | Qt::Key_4);
    defaults_[index(ShortcutId::CommandPaletteToggle)] =
        QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_P);
    defaults_[index(ShortcutId::FocusModeToggle)] =
        QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F);
    defaults_[index(ShortcutId::FocusModeExit)] = QKeySequence(Qt::Key_Escape);
    defaults_[index(ShortcutId::DockImmersiveToggle)] =
        QKeySequence(Qt::SHIFT | Qt::Key_Space);
    defaults_[index(ShortcutId::FocusReviewPlayToggle)] =
        QKeySequence(Qt::Key_Space);
    defaults_[index(ShortcutId::FocusReviewStepPrevious)] =
        QKeySequence(Qt::Key_Left);
    defaults_[index(ShortcutId::FocusReviewStepNext)] =
        QKeySequence(Qt::Key_Right);
    defaults_[index(ShortcutId::CurveEditorToggleBufferCurve)] =
        QKeySequence(Qt::Key_B);
    defaults_[index(ShortcutId::CurveEditorToggleNormalizedView)] =
        QKeySequence(Qt::Key_N);
    defaults_[index(ShortcutId::CurveEditorFrameSelection)] =
        QKeySequence(Qt::Key_F);
    defaults_[index(ShortcutId::CurveEditorSelectAllKeys)] =
        QKeySequence(Qt::Key_A);
    defaults_[index(ShortcutId::CurveEditorClearSelection)] =
        QKeySequence(Qt::Key_Escape);
    defaults_[index(ShortcutId::CurveEditorSetKeyValuePrompt)] =
        QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_V);
    defaults_[index(ShortcutId::CurveEditorSetKeyFramePrompt)] =
        QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_F);
    defaults_[index(ShortcutId::CurveEditorDeleteKeys)] =
        QKeySequence(Qt::Key_Delete);
    defaults_[index(ShortcutId::CurveEditorDeleteKeysBackspace)] =
        QKeySequence(Qt::Key_Backspace);
    defaults_[index(ShortcutId::CurveEditorDeleteKeysX)] =
        QKeySequence(Qt::Key_X);
    defaults_[index(ShortcutId::CurveEditorCopyKeys)] = QKeySequence(Qt::Key_C);
    defaults_[index(ShortcutId::CurveEditorPasteKeys)] = QKeySequence(Qt::Key_V);
    defaults_[index(ShortcutId::CurveEditorCloneKeys)] =
        QKeySequence(Qt::SHIFT | Qt::Key_D);
    defaults_[index(ShortcutId::LayerDeleteSelectedBackspace)] =
        QKeySequence(Qt::Key_Backspace);
    // B/N follow the AE work-area convention; I/O stay with the in/out
    // point actions, which the input operator resolves first in the
    // timeline context (the previous I/O defaults here were unreachable).
    defaults_[index(ShortcutId::TimelineSetWorkAreaStart)] =
        QKeySequence(Qt::Key_B);
    defaults_[index(ShortcutId::TimelineSetWorkAreaEnd)] =
        QKeySequence(Qt::Key_N);

    overrides_.fill(QKeySequence());
}

QKeySequence ShortcutBindings::defaultShortcut(ShortcutId id) const
{
    return defaults_[index(id)];
}

QKeySequence ShortcutBindings::shortcut(ShortcutId id) const
{
    const auto idx = index(id);
    const QKeySequence& overrideSeq = overrides_[idx];
    if (hasOverride(overrideSet_, id)) {
        return overrideSeq;
    }
    return defaults_[idx];
}

void ShortcutBindings::setShortcut(ShortcutId id, const QKeySequence& sequence)
{
    const auto idx = index(id);
    overrides_[idx] = sequence;
    overrideSet_[idx] = true;
    for (const auto& listener : changeListeners_) {
        if (listener) {
            listener(id);
        }
    }
}

std::size_t ShortcutBindings::addChangeListener(std::function<void(ShortcutId)> listener)
{
    const auto token = nextChangeListenerToken_++;
    changeListeners_.insert(token, std::move(listener));
    return token;
}

void ShortcutBindings::removeChangeListener(const std::size_t token)
{
    changeListeners_.remove(token);
}

QJsonObject ShortcutBindings::toJson() const
{
    QJsonObject json;
    json.insert(QStringLiteral("format"), QStringLiteral("Artifact.Shortcuts.v1"));

    QJsonObject shortcuts;
    for (const auto id : allShortcutIds()) {
        shortcuts.insert(shortcutIdKey(id), shortcut(id).toString(QKeySequence::PortableText));
    }
    json.insert(QStringLiteral("shortcuts"), shortcuts);
    return json;
}

bool ShortcutBindings::loadFromJson(const QJsonObject& json)
{
    const QJsonObject shortcuts = json.value(QStringLiteral("shortcuts")).toObject();
    bool hasRecognizedShortcut = false;
    for (const auto id : allShortcutIds()) {
        const QString key = shortcutIdKey(id);
        if (shortcuts.contains(key)) {
            hasRecognizedShortcut = true;
            break;
        }
    }

    if (!hasRecognizedShortcut) {
        return false;
    }

    // Validate the complete recognized payload before resetting any live
    // bindings. A malformed value must not partially replace user state.
    for (const auto id : allShortcutIds()) {
        const QString key = shortcutIdKey(id);
        if (shortcuts.contains(key) && !shortcuts.value(key).isString()) {
            return false;
        }
    }

    resetToDefaults();

    for (const auto id : allShortcutIds()) {
        const QString key = shortcutIdKey(id);
        const auto value = shortcuts.value(key);
        if (!value.isString()) {
            continue;
        }
        const QKeySequence sequence(value.toString(), QKeySequence::PortableText);
        setShortcut(id, sequence);
    }

    return true;
}

bool ShortcutBindings::matches(const QKeyEvent* event, ShortcutId id) const
{
    if (!event || event->isAutoRepeat()) {
        return false;
    }

    const auto idx = index(id);
    const QKeySequence& overrideSeq = overrides_[idx];
    if (hasOverride(overrideSet_, id)) {
        return eventSequence(event) == overrideSeq;
    }

    switch (id) {
    case ShortcutId::Undo:
        return event->matches(QKeySequence::Undo);
    case ShortcutId::Redo:
        return event->matches(QKeySequence::Redo);
    default:
        return eventSequence(event) == defaults_[idx];
    }
}

bool ShortcutBindings::matchesInContext(const QKeyEvent* event, ShortcutId id,
                                          const QString& activeContext) const
{
    if (!matches(event, id)) {
        return false;
    }
    const QString context = shortcutContext(id);
    return context == QStringLiteral("Global") || context == activeContext;
}

QString ShortcutBindings::shortcutText(ShortcutId id) const
{
    return shortcut(id).toString(QKeySequence::NativeText);
}

QString ShortcutBindings::shortcutContext(ShortcutId id) const
{
    const int value = static_cast<int>(id);
    if (id == ShortcutId::Undo || id == ShortcutId::Redo) return QStringLiteral("Global");
    if (id == ShortcutId::ProjectClearSearch || id == ShortcutId::ProjectRefresh ||
        id == ShortcutId::ProjectRevealInExplorer)
        return QStringLiteral("Workspace.Project");
    if (id == ShortcutId::TimelineFocusSearch || id == ShortcutId::TimelineClearSearch)
        return QStringLiteral("Workspace.Timeline");
    if (id == ShortcutId::CompositionImmersiveExit) return QStringLiteral("Viewport.Composition");
    if (value >= static_cast<int>(ShortcutId::SelectionTool) &&
        value <= static_cast<int>(ShortcutId::AnchorPointTool))
        return QStringLiteral("Viewport.Composition");
    if (id == ShortcutId::PlaybackToggle) return QStringLiteral("Global");
    if (id == ShortcutId::LayerDeleteSelected ||
        id == ShortcutId::LayerDeleteSelectedBackspace)
        return QStringLiteral("Global");
    if (value >= static_cast<int>(ShortcutId::TimelineCopySelectedKeyframes) &&
        value <= static_cast<int>(ShortcutId::TimelinePreviousMarker))
        return QStringLiteral("Workspace.Timeline");
    if (value >= static_cast<int>(ShortcutId::ContentsViewerFit) &&
        value <= static_cast<int>(ShortcutId::ContentsViewerViewer4))
        return QStringLiteral("Panel.ContentsViewer");
    if (value >= static_cast<int>(ShortcutId::ProjectExpandAll) &&
        value <= static_cast<int>(ShortcutId::ProjectDeleteSelected))
        return QStringLiteral("Workspace.Project");
    if (value >= static_cast<int>(ShortcutId::AnimationAddKeyframe) &&
        value <= static_cast<int>(ShortcutId::AnimationGoToLastKeyframe))
        return QStringLiteral("Workspace.Timeline");
    if (id == ShortcutId::EffectShowInspector) return QStringLiteral("Panel.Inspector");
    if (id == ShortcutId::CompositionCreate || id == ShortcutId::CompositionColor)
        return QStringLiteral("Workspace.Composition");
    if (value >= static_cast<int>(ShortcutId::ViewZoomIn) &&
        value <= static_cast<int>(ShortcutId::ViewToggleIsolation))
        return QStringLiteral("Viewport.Composition");
    if (value >= static_cast<int>(ShortcutId::RenderAddCurrentToQueue) &&
        value <= static_cast<int>(ShortcutId::RenderStart))
        return QStringLiteral("Workspace.Render");
    if (value >= static_cast<int>(ShortcutId::LayerCreateSolid) &&
        value <= static_cast<int>(ShortcutId::LayerDistributeSpacing))
        return QStringLiteral("Panel.LayerTree");
    if (value >= static_cast<int>(ShortcutId::ImportPlacementNextSizeMode) &&
        value <= static_cast<int>(ShortcutId::ImportPlacementReset))
        return QStringLiteral("Modal.Import");
    if (value >= static_cast<int>(ShortcutId::ViewUndo) &&
        value <= static_cast<int>(ShortcutId::ViewToggleCameraFrustum))
        return QStringLiteral("Viewport.Composition");
    if (id == ShortcutId::CompositionViewportMoveGizmo ||
        id == ShortcutId::CompositionViewportRotateGizmo ||
        id == ShortcutId::CompositionViewportScaleGizmo)
        return QStringLiteral("Viewport.Composition");
    if (id == ShortcutId::ViewDetachedTasks)
        return QStringLiteral("Panel.DetachedTasks");
    if (id >= ShortcutId::ViewToggleMagnifier &&
        id <= ShortcutId::ViewToggleClippingWarnings)
        return QStringLiteral("Viewport.Composition");
    if (id >= ShortcutId::ExpressionComplete &&
        id <= ShortcutId::ExpressionToggleWordWrap)
        return QStringLiteral("Panel.ExpressionEditor");
    if (id >= ShortcutId::LayerEditorFitToViewport &&
        id <= ShortcutId::LayerEditorShapeSelectAll)
        return QStringLiteral("Panel.LayerEditor");
    if (id >= ShortcutId::WorkspaceDefaultMode &&
        id <= ShortcutId::WorkspaceAudioMode)
        return QStringLiteral("Global");
    if (id == ShortcutId::CommandPaletteToggle)
        return QStringLiteral("Global");
    if (id >= ShortcutId::FocusModeToggle &&
        id <= ShortcutId::DockImmersiveToggle)
        return QStringLiteral("Global");
    if (id >= ShortcutId::FocusReviewPlayToggle &&
        id <= ShortcutId::FocusReviewStepNext)
        return QStringLiteral("Global");
    return QStringLiteral("Workspace.Timeline");
}

} // namespace ArtifactCore
