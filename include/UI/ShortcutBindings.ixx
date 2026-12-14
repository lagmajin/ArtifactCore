module;
#include <QKeyEvent>
#include <QKeySequence>
#include <QJsonObject>
#include <QHash>
#include <QString>
#include <cstddef>
#include <array>
#include <functional>

export module UI.ShortcutBindings;

export namespace ArtifactCore {

enum class ShortcutId {
    Undo = 0,
    Redo = 1,
    SelectionTool = 2,
    HandTool = 3,
    ZoomTool = 4,
    RotateTool = 5,
    AnchorPointTool = 6,
    PlaybackToggle = 7,
    TimelineCopySelectedKeyframes = 8,
    TimelinePasteKeyframesAtPlayhead = 9,
    TimelineSelectAllKeyframes = 10,
    TimelineAddKeyframeAtPlayhead = 11,
    TimelineRemoveKeyframeAtPlayhead = 12,
    TimelineCleanKeyframes = 13,
    TimelineJumpToFirstKeyframe = 14,
    TimelineJumpToLastKeyframe = 15,
    TimelineJumpToNextKeyframe = 16,
    TimelineJumpToPreviousKeyframe = 17,
    LayerDeleteSelected = 18,
    TimelineSplitLayerAtPlayhead = 19,
    TimelineZoomIn = 20,
    TimelineZoomOut = 21,
    TimelineZoomReset = 22,
    TimelineEaseIn = 23,
    TimelineEaseOut = 24,
    TimelineEaseInOut = 25,
    TimelineToggleCurveEditor = 26,
    TimelineToggleGraphMode = 27,
    TimelineSelectionTool = 28,
    TimelineHandTool = 29,
    TimelineZoomTool = 30,
    TimelineRotateTool = 31,
    TimelineSlideTool = 32,
    TimelineAddMarker = 33,
    TimelineNextMarker = 34,
    TimelinePreviousMarker = 35,
    ContentsViewerFit = 36,
    ContentsViewerReset = 37,
    ContentsViewerCompareSwap = 38,
    ContentsViewerAssignCompareA = 39,
    ContentsViewerAssignCompareB = 40,
    ContentsViewerViewer1 = 41,
    ContentsViewerViewer2 = 42,
    ContentsViewerViewer3 = 43,
    ContentsViewerViewer4 = 44,
    ProjectExpandAll = 45,
    ProjectCollapseAll = 46,
    ProjectFocusSearch = 47,
    ProjectRenameSelected = 48,
    ProjectDeleteSelected = 49,
    AnimationAddKeyframe = 50,
    AnimationRemoveKeyframe = 51,
    AnimationSelectAllKeyframes = 52,
    AnimationCopyKeyframes = 53,
    AnimationPasteKeyframes = 54,
    AnimationLinearInterpolation = 55,
    AnimationHoldInterpolation = 56,
    AnimationBezierInterpolation = 57,
    AnimationEaseIn = 58,
    AnimationEaseOut = 59,
    AnimationEaseInOut = 60,
    AnimationShowGraphEditor = 61,
    AnimationToggleValueGraph = 62,
    AnimationToggleVelocityGraph = 63,
    AnimationGoToNextKeyframe = 64,
    AnimationGoToPreviousKeyframe = 65,
    AnimationGoToFirstKeyframe = 66,
    AnimationGoToLastKeyframe = 67,
    EffectShowInspector = 68,
    CompositionCreate = 69,
    CompositionColor = 70,
    ViewZoomIn = 71,
    ViewZoomOut = 72,
    ViewDefaultZoom = 73,
    ViewFitToScreen = 74,
    ViewShowGrid = 75,
    ViewSnapToGrid = 76,
    ViewShowGuides = 77,
    ViewSnapToGuides = 78,
    ViewShowRulers = 79,
    ViewSecondaryPreview = 80,
    ViewToggleXRay = 81,
    ViewToggleIsolation = 82,
    RenderAddCurrentToQueue = 83,
    RenderShowQueue = 84,
    RenderShowManager = 85,
    RenderSettings = 86,
    RenderStart = 87,
    LayerCreateSolid = 88,
    LayerCreateNull = 89,
    LayerCreateAdjust = 90,
    LayerCreateText = 91,
    LayerCreateLayerCycleForward = 92,
    LayerCreateLayerCycleReverse = 93,
    LayerCreateShapeCycleForward = 94,
    LayerCreateShapeCycleReverse = 95,
    LayerDuplicate = 96,
    LayerRename = 97,
    LayerDelete = 98,
    LayerBringToFront = 99,
    LayerBringForward = 100,
    LayerSendBackward = 101,
    LayerSendToBack = 102,
    LayerAlignLeft = 103,
    LayerAlignHCenter = 104,
    LayerAlignRight = 105,
    LayerAlignTop = 106,
    LayerAlignVCenter = 107,
    LayerAlignBottom = 108,
    LayerDistributeHCenter = 109,
    LayerDistributeVCenter = 110,
    LayerDistributeSpacing = 111,
    ImportPlacementNextSizeMode = 112,
    ImportPlacementPreviousSizeMode = 113,
    ImportPlacementConfirm = 114,
    ImportPlacementCancel = 115,
    ImportPlacementReset = 116,
    ViewUndo = 117,
    ViewRedo = 118,
    WorkCursorPlace = 119,
    WorkCursorCenter = 120,
    WorkCursorClear = 121,
    ViewToggleCameraFrustum = 122,
    PrCopyClip = 123,
    PrCutClip = 124,
    PrPasteClip = 125,
    PrSlipClip = 126,
    PrSlideClip = 127,
    PrShuttleReverse = 128,
    PrShuttleForward = 129,
    PrSetInPoint = 130,
    PrSetOutPoint = 131,
    PrPause = 132,
    PrSeekToStart = 133,
    PrSeekToEnd = 134,
    PrRippleDelete = 135,
    PrAddCrossfade = 136,
    PrAddDipToBlack = 137,
    PrAddWipeLeft = 138,
    PrAddWipeRight = 139,
    PrShowHelp = 140,
    PrZoomInAlt = 141,
    CompositionViewportMoveGizmo = 142,
    CompositionViewportRotateGizmo = 143,
    CompositionViewportScaleGizmo = 144,
    TimelineFocusSearch = 145,
    TimelineClearSearch = 146,
    ProjectClearSearch = 147,
    CompositionImmersiveExit = 148,
    ProjectRefresh = 149,
    ViewDetachedTasks = 150,
    ViewToggleMagnifier = 151,
    CompositionViewportPieMenu = 152,
    ViewBoxZoom = 153,
    ViewTumblePivotUnderCursor = 154,
    ViewInteractiveRenderRegion = 155,
    ViewToggleLayerTypeFilter = 156,
    ViewToggleClippingWarnings = 157,
    // Expression editor (Panel.ExpressionEditor). Appended after the original
    // list so the persisted ordinals above stay stable.
    ExpressionComplete = 158,
    ExpressionFind = 159,
    ExpressionReplace = 160,
    ExpressionFindNext = 161,
    ExpressionFindPrevious = 162,
    ExpressionFindClose = 163,
    ExpressionFontSizeIncrease = 164,
    ExpressionFontSizeDecrease = 165,
    ExpressionFontSizeReset = 166,
    ExpressionToggleLineNumbers = 167,
    ExpressionToggleWordWrap = 168,
    // Project View (Workspace.Project). Appended after the original list so the
    // persisted ordinals above stay stable.
    ProjectRevealInExplorer = 169,
    // Layer Editor (Layer Solo View). These were fixed keys inside
    // LayerEditor*InputController; they are registered here so the panel obeys
    // the same user-editable binding contract as the composition viewport.
    LayerEditorFitToViewport = 170,
    LayerEditorResetView = 171,
    LayerEditorZoom100 = 172,
    LayerEditorZoomIn = 173,
    LayerEditorZoomOut = 174,
    LayerEditorPanLeft = 175,
    LayerEditorPanRight = 176,
    LayerEditorPanUp = 177,
    LayerEditorPanDown = 178,
    LayerEditorToggleVisible = 179,
    LayerEditorToggleLock = 180,
    LayerEditorToggleSolo = 181,
    LayerEditorToggleProportional = 182,
    LayerEditorUndoView = 183,
    LayerEditorRedoView = 184,
    LayerEditorSurfaceEdit = 185,
    LayerEditorSurfaceInspect = 186,
    LayerEditorSurfaceImpact = 187,
    LayerEditorDisplayColor = 188,
    LayerEditorDisplayAlpha = 189,
    LayerEditorDisplayMask = 190,
    LayerEditorDisplayWireframe = 191,
    // Modal transform inside the Layer Editor. G/R/S are Blender-reserved
    // semantics, so they stay the defaults but are still editable.
    LayerEditorModalGrab = 192,
    LayerEditorModalRotate = 193,
    LayerEditorModalScale = 194,
    LayerEditorModalInset = 195,
    LayerEditorShapeExtrude = 196,
    LayerEditorShapeToggleClosed = 197,
    LayerEditorShapeSelectAll = 198,
    // Timeline search navigation. Appended after the original list so the
    // persisted ordinals above stay stable.
    TimelineFindNext = 199,
    TimelineFindPrevious = 200,
    TimelineFindNextEnter = 201,
    TimelineFindNextEnterPad = 202,
    TimelineFindPreviousEnter = 203,
    TimelineFindPreviousEnterPad = 204,
    // Workspace mode quick switch. Appended after the original list so the
    // persisted ordinals above stay stable.
    WorkspaceDefaultMode = 205,
    WorkspaceAnimationMode = 206,
    WorkspaceCompositingMode = 207,
    WorkspaceAudioMode = 208,
    // Command palette toggle. Appended after the original list so the
    // persisted ordinals above stay stable.
    CommandPaletteToggle = 209,
    // Focus mode / immersive dock toggles. Appended after the original
    // list so the persisted ordinals above stay stable.
    FocusModeToggle = 210,
    FocusModeExit = 211,
    DockImmersiveToggle = 212,
    // Focus-mode review transport. Appended after the original list so
    // the persisted ordinals above stay stable.
    FocusReviewPlayToggle = 213,
    FocusReviewStepPrevious = 214,
    FocusReviewStepNext = 215,
    // Curve editor view/selection toggles. Appended after the original
    // list so the persisted ordinals above stay stable.
    CurveEditorToggleBufferCurve = 216,
    CurveEditorToggleNormalizedView = 217,
    CurveEditorFrameSelection = 218,
    CurveEditorSelectAllKeys = 219,
    CurveEditorClearSelection = 220,
    CurveEditorSetKeyValuePrompt = 221,
    CurveEditorSetKeyFramePrompt = 222,
    CurveEditorDeleteKeys = 223,
    CurveEditorDeleteKeysBackspace = 224,
    CurveEditorDeleteKeysX = 225,
    CurveEditorCopyKeys = 226,
    CurveEditorPasteKeys = 227,
    CurveEditorCloneKeys = 228,
    // Backspace variant of layer deletion. Appended after the original
    // list so the persisted ordinals above stay stable.
    LayerDeleteSelectedBackspace = 229,
    // Timeline work-area in/out. Appended after the original list so the
    // persisted ordinals above stay stable.
    TimelineSetWorkAreaStart = 230,
    TimelineSetWorkAreaEnd = 231,
    Count = 232
};

QString shortcutDisplayName(ShortcutId id);
std::array<ShortcutId, static_cast<std::size_t>(ShortcutId::Count)> allShortcutIds();

class ShortcutBindings {
public:
    static ShortcutBindings& instance();

    QKeySequence defaultShortcut(ShortcutId id) const;
    QKeySequence shortcut(ShortcutId id) const;
    void setShortcut(ShortcutId id, const QKeySequence& sequence);
    std::size_t addChangeListener(std::function<void(ShortcutId)> listener);
    void removeChangeListener(std::size_t token);
    void resetToDefaults();
    QJsonObject toJson() const;
    bool loadFromJson(const QJsonObject& json);

    bool matches(const QKeyEvent* event, ShortcutId id) const;
    bool matchesInContext(const QKeyEvent* event, ShortcutId id,
                          const QString& activeContext) const;
    QString shortcutText(ShortcutId id) const;
    QString shortcutContext(ShortcutId id) const;

private:
    ShortcutBindings();

    static constexpr std::size_t index(ShortcutId id) {
        return static_cast<std::size_t>(id);
    }

    std::array<QKeySequence, static_cast<std::size_t>(ShortcutId::Count)> defaults_{};
    std::array<QKeySequence, static_cast<std::size_t>(ShortcutId::Count)> overrides_{};
    std::array<bool, static_cast<std::size_t>(ShortcutId::Count)> overrideSet_{};
    QHash<std::size_t, std::function<void(ShortcutId)>> changeListeners_;
    std::size_t nextChangeListenerToken_ = 1;
};

} // namespace ArtifactCore
