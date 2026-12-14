module;
#include <utility>
#include "../Define/DllExportMacro.hpp"
#include <QString>
#include <QStringList>
#include <QVariant>
#include <wobjectdefs.h>

export module Application.AppSettings;

import Artifact.Grid.System;

namespace ArtifactCore {

export struct AppSettingsChangedEvent {};

export class LIBRARY_DLL_API ArtifactAppSettings : public QObject {
    W_OBJECT(ArtifactAppSettings)
public:
    static ArtifactAppSettings* instance();

    // --- General Settings ---
    QString defaultFontFamily() const;
    void setDefaultFontFamily(const QString& family);

    int autoSaveIntervalMinutes() const;
    void setAutoSaveIntervalMinutes(int minutes);

    bool autoSaveEnabled() const;
    void setAutoSaveEnabled(bool enable);

    int undoHistoryLimit() const;
    void setUndoHistoryLimit(int entries);
    int undoMemoryLimitMB() const;
    void setUndoMemoryLimitMB(int megabytes);

    int projectWorkingColorSpaceIndex() const;
    void setProjectWorkingColorSpaceIndex(int index);

    bool loadLastProjectOnStartup() const;
    void setLoadLastProjectOnStartup(bool enable);

    QStringList recentProjectPaths() const;
    void setRecentProjectPaths(const QStringList& paths);

    QStringList recentContentsViewerSourcePaths() const;
    void setRecentContentsViewerSourcePaths(const QStringList& paths);
    QString lastContentsViewerSourcePath() const;
    void setLastContentsViewerSourcePath(const QString& path);
    int contentsViewerCompareWipePercent() const;
    void setContentsViewerCompareWipePercent(int percent);
    bool contentsViewerCompareSidesSwapped() const;
    void setContentsViewerCompareSidesSwapped(bool swapped);
    QString contentsViewerCompareSourceAPath() const;
    void setContentsViewerCompareSourceAPath(const QString& path);
    QString contentsViewerCompareSourceBPath() const;
    void setContentsViewerCompareSourceBPath(const QString& path);
    int contentsViewerAssignment() const;
    void setContentsViewerAssignment(int assignment);

    int menuBarFontScalePercent() const;
    void setMenuBarFontScalePercent(int percent);

    int dockTabFontPointSize() const;
    void setDockTabFontPointSize(int pointSize);
    bool layerCacheEnabled() const;
    void setLayerCacheEnabled(bool enable);

    // --- Language ---
    // Empty string means "follow the system locale".
    QString appLanguageCode() const;
    void setAppLanguageCode(const QString& code);

    // --- Composition View Defaults ---
    float compositionCheckerboardSize() const;
    void setCompositionCheckerboardSize(float size);
    Artifact::Grid::GridSettings compositionGridSettings() const;
    void setCompositionGridSettings(const Artifact::Grid::GridSettings& settings);
    int compositionBackgroundMode() const;
    void setCompositionBackgroundMode(int mode);
    bool compositionShowGrid() const;
    void setCompositionShowGrid(bool enable);
    bool compositionShowGuides() const;
    void setCompositionShowGuides(bool enable);
    bool compositionShowSafeMargins() const;
    void setCompositionShowSafeMargins(bool enable);
    bool compositionShowAnchorCenterOverlay() const;
    void setCompositionShowAnchorCenterOverlay(bool enable);
    bool compositionShowCameraFrustumOverlay() const;
    void setCompositionShowCameraFrustumOverlay(bool enable);
    bool compositionShowMotionPathOverlay() const;
    void setCompositionShowMotionPathOverlay(bool enable);
    int compositionViewNavigatorPresentation() const;
    void setCompositionViewNavigatorPresentation(int presentation);
    bool compositionShowDensityHeatmapOverlay() const;
    void setCompositionShowDensityHeatmapOverlay(bool enable);
    bool compositionShowGizmoDuringDrag() const;
    void setCompositionShowGizmoDuringDrag(bool enable);
    bool timelineAllowOverscroll() const;
    void setTimelineAllowOverscroll(bool enable);
    bool timelineAutoKeyEnabled() const;
    void setTimelineAutoKeyEnabled(bool enable);
    QString timelineAutoKeyScopeText() const;
    void setTimelineAutoKeyScopeText(const QString& value);
    bool timelineGhostingEnabled() const;
    void setTimelineGhostingEnabled(bool enable);
    int timelineGhostingFrameCount() const;
    void setTimelineGhostingFrameCount(int count);
    int timelineGhostingOpacity() const;
    void setTimelineGhostingOpacity(int percent);
    QString timelineKeyingSetModeText() const;
    void setTimelineKeyingSetModeText(const QString& value);
    QStringList timelineCustomKeyingSetPropertyPaths() const;
    void setTimelineCustomKeyingSetPropertyPaths(const QStringList& paths);
    bool timelineShyActive() const;
    void setTimelineShyActive(bool enable);
    bool timelineGraphEditorActive() const;
    void setTimelineGraphEditorActive(bool enable);
    QString timelineGraphEditorModeText() const;
    void setTimelineGraphEditorModeText(const QString& value);
    bool timelineMotionBlurActive() const;
    void setTimelineMotionBlurActive(bool enable);
    double timelineMotionBlurShutterAngle() const;
    void setTimelineMotionBlurShutterAngle(double degrees);
    int timelineMotionBlurSampleCount() const;
    void setTimelineMotionBlurSampleCount(int count);
    double timelineMotionBlurShutterPhase() const;
    void setTimelineMotionBlurShutterPhase(double degrees);
    int timelineMotionBlurShutterShape() const;
    void setTimelineMotionBlurShutterShape(int shape);
    double timelineMotionBlurTrapezoidPlateau() const;
    void setTimelineMotionBlurTrapezoidPlateau(double fraction);
    int compositionAntiAliasingMode() const;
    void setCompositionAntiAliasingMode(int mode);
    bool timelineFrameBlendingActive() const;
    void setTimelineFrameBlendingActive(bool enable);

    // --- Accessibility Settings ---
    QString accessibilityHandedness() const;
    void setAccessibilityHandedness(const QString& value);
    QString accessibilityDialogButtonAlignment() const;
    void setAccessibilityDialogButtonAlignment(const QString& value);
    bool accessibilityPreferLargeTargets() const;
    void setAccessibilityPreferLargeTargets(bool enable);
    bool accessibilityPreferHighContrastHints() const;
    void setAccessibilityPreferHighContrastHints(bool enable);
    int accessibilityFontScalePercent() const;
    void setAccessibilityFontScalePercent(int percent);
    QString accessibilityColorDeficiencyMode() const;
    void setAccessibilityColorDeficiencyMode(const QString& mode);
    bool accessibilityReduceHoverDependency() const;
    void setAccessibilityReduceHoverDependency(bool enable);
    bool accessibilityStickyKeysEnabled() const;
    void setAccessibilityStickyKeysEnabled(bool enable);
    QString accessibilityStickyKeysMode() const;
    void setAccessibilityStickyKeysMode(const QString& mode);
    bool accessibilitySingleHandModeEnabled() const;
    void setAccessibilitySingleHandModeEnabled(bool enable);
    bool accessibilityViewportMagnifierEnabled() const;
    void setAccessibilityViewportMagnifierEnabled(bool enable);
    int accessibilityViewportMagnifierScale() const;
    void setAccessibilityViewportMagnifierScale(int scale);
    bool accessibilityViewportMagnifierFollowCursor() const;
    void setAccessibilityViewportMagnifierFollowCursor(bool follow);

    // --- Import / Preview Defaults ---
    QString importDefaultFrameRateText() const;
    void setImportDefaultFrameRateText(const QString& value);
    QString importColorSpaceText() const;
    void setImportColorSpaceText(const QString& value);
    QString importAudioSampleRateText() const;
    void setImportAudioSampleRateText(const QString& value);
    bool importAutoDetectAlpha() const;
    void setImportAutoDetectAlpha(bool enable);
    bool importInterpretFootage() const;
    void setImportInterpretFootage(bool enable);
    QString importFieldOrderText() const;
    void setImportFieldOrderText(const QString& value);
    int importStillImageDurationSeconds() const;
    void setImportStillImageDurationSeconds(int seconds);
    bool importCreateCompositionOnImport() const;
    void setImportCreateCompositionOnImport(bool enable);

    // --- Project Defaults ---
    int projectDefaultCompositionWidth() const;
    void setProjectDefaultCompositionWidth(int width);
    int projectDefaultCompositionHeight() const;
    void setProjectDefaultCompositionHeight(int height);
    double projectDefaultCompositionFrameRate() const;
    void setProjectDefaultCompositionFrameRate(double fps);
    QString projectDefaultCompositionBackgroundColor() const;
    void setProjectDefaultCompositionBackgroundColor(const QString& value);
    QString projectDefaultWorkspaceModeText() const;
    void setProjectDefaultWorkspaceModeText(const QString& value);
    QString creationDefaultsJson() const;
    void setCreationDefaultsJson(const QString& json);

    QString previewQualityText() const;
    void setPreviewQualityText(const QString& value);
    int previewResolutionPercent() const;
    void setPreviewResolutionPercent(int percent);
    bool previewEnableRamCache() const;
    void setPreviewEnableRamCache(bool enable);
    int previewCacheSizeMB() const;
    void setPreviewCacheSizeMB(int value);
    bool previewEnableDiskCache() const;
    void setPreviewEnableDiskCache(bool enable);
    bool previewGenerateThumbnails() const;
    void setPreviewGenerateThumbnails(bool enable);
    QString previewThumbnailQualityText() const;
    void setPreviewThumbnailQualityText(const QString& value);
    bool previewEnableGpuAcceleration() const;
    void setPreviewEnableGpuAcceleration(bool enable);
    QString previewGpuDeviceText() const;
    void setPreviewGpuDeviceText(const QString& value);

    // --- UI Settings ---
    QString themeName() const;
    void setThemeName(const QString& theme);
    QString uiAccentColor() const;
    void setUiAccentColor(const QString& color);
    int uiFontPointSize() const;
    void setUiFontPointSize(int pointSize);
    QString themePresetPath() const;
    void setThemePresetPath(const QString& path);

    // --- Render Settings ---
    int renderThreadCount() const;
    void setRenderThreadCount(int count);
    bool toolbarShowGrid() const;
    void setToolbarShowGrid(bool enable);
    bool toolbarShowGuide() const;
    void setToolbarShowGuide(bool enable);

    // --- Render Farm Settings ---
    bool farmEnabled() const;
    void setFarmEnabled(bool enable);
    int farmWorkerCount() const;
    void setFarmWorkerCount(int count);
    int farmRetryMaxAttempts() const;
    void setFarmRetryMaxAttempts(int attempts);
    int farmRetryInitialBackoffMs() const;
    void setFarmRetryInitialBackoffMs(int ms);
    int farmRetryMaxBackoffMs() const;
    void setFarmRetryMaxBackoffMs(int ms);
    unsigned short farmRpcPort() const;
    void setFarmRpcPort(unsigned short port);
    bool farmAllowRemote() const;
    void setFarmAllowRemote(bool allow);

    // --- Runtime States (Not persisted) ---
    bool isSafeMode() const;
    void setSafeMode(bool enable);

    // --- Persistence ---
    void sync();

    ~ArtifactAppSettings();

private:
    ArtifactAppSettings();

    class Impl;
    Impl* impl_;
};

} // namespace ArtifactCore
