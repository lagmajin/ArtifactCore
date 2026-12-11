module;

#include <QWidget>
#include <QPointF>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QBrush>
#include <QCursor>
#include <QElapsedTimer>
#include <QColor>
#include <vector>
#include <cmath>

#include <iostream>
#include <vector>
#include <string>
#include <map>
#include <unordered_map>
#include <set>
#include <unordered_set>
#include <memory>
#include <algorithm>
#include <cmath>
#include <functional>
#include <optional>
#include <utility>
#include <array>
#include <mutex>
#include <thread>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <type_traits>
#include <variant>
#include <any>
#include <atomic>
#include <condition_variable>
#include <queue>
#include <deque>
#include <list>
#include <tuple>
#include <numeric>
#include <regex>
#include <random>
module Core.UI.RotoMaskEditor;

import Core.Mask.RotoMask;

namespace ArtifactCore {

namespace {

constexpr qreal kVertexHandleHalfSize = 5.0;
constexpr qreal kTangentHandleRadius = 4.0;

QString rotoEditModeLabel(RotoEditMode mode)
{
    switch (mode) {
    case RotoEditMode::Select:
        return QStringLiteral("Select");
    case RotoEditMode::Draw:
        return QStringLiteral("Draw");
    case RotoEditMode::Edit:
        return QStringLiteral("Edit");
    case RotoEditMode::Delete:
        return QStringLiteral("Delete");
    }
    return QStringLiteral("Draw");
}

QRectF centeredSquare(const QPointF& center, qreal halfSize)
{
    return QRectF(center.x() - halfSize, center.y() - halfSize,
                  halfSize * 2.0, halfSize * 2.0);
}

} // namespace

// ============================================================================
// RotoMaskEditor::Impl
// ============================================================================

class RotoMaskEditor::Impl {
public:
    RotoMask* mask = nullptr;
    double currentTime = 0.0;
    
    RotoEditMode editMode = RotoEditMode::Draw;
    RotoMask::Interpolation defaultInterpolation = RotoMask::Interpolation::Bezier;
    
    // 表示設定
    bool showGrid = true;
    int gridSize = 20;
    double zoom = 1.0;
    QPointF pan{0, 0};
    
    // 選択状態
    RotoSelection selection;
    
    // ドラッグ状態
    enum class DragKind {
        None,
        Vertex,
        InTangent,
        OutTangent
    };
    bool isDragging = false;
    DragKind dragKind = DragKind::None;
    QPointF dragStartPos;
    QPointF dragOriginalValue;
    QPointF dragOriginalInTangent;
    QPointF dragOriginalOutTangent;

    // 描画中の新しい頂点位置（ドラッグでタンジェントを引くペン操作用）
    bool isDrawing = false;
    QPointF lastDrawPos;
    RotoMask::VertexID drawVertexId = -1;
    QPointF drawPressPos;

    // オニオンスキン
    bool onionSkinEnabled = false;
    double onionPrevTime = 0.0;
    double onionNextTime = 0.0;

    // AE-style shortcut grammar state
    QElapsedTimer shortcutTimer;
    int lastShortcutKey = 0;
    
    // アンドゥ用履歴（簡易実装）
    std::vector<RotoMask> undoStack;
    std::vector<RotoMask> redoStack;
    int maxUndoCount = 50;
    
    // 表示色
    QColor pathColor{255, 255, 255};
    QColor vertexColor{0, 200, 255};
    QColor selectedVertexColor{255, 200, 0};
    QColor tangentColor{100, 255, 100};
    QColor tangentLineColor{100, 100, 100};
    QColor gridColor{50, 50, 50};
    
    void saveUndoState() {
        if (mask) {
            undoStack.push_back(mask->clone());
            if (static_cast<int>(undoStack.size()) > maxUndoCount) {
                undoStack.erase(undoStack.begin());
            }
            redoStack.clear();
        }
    }
    
    std::vector<RotoVertex> getCurrentVertices() const {
        if (!mask) return {};
        return mask->sampleVertices(currentTime);
    }
};

// ============================================================================
// RotoMaskEditor 実装
// ============================================================================

RotoMaskEditor::RotoMaskEditor(QWidget* parent)
    : QWidget(parent)
    , impl_(new Impl())
{
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::CrossCursor);
    impl_->shortcutTimer.start();
}

RotoMaskEditor::~RotoMaskEditor() {
    delete impl_;
}

// ========================================
// マスク設定
// ========================================

void RotoMaskEditor::setMask(RotoMask* mask) {
    impl_->mask = mask;
    impl_->undoStack.clear();
    impl_->redoStack.clear();
    update();
}

RotoMask* RotoMaskEditor::mask() const {
    return impl_->mask;
}

void RotoMaskEditor::setCurrentTime(double time) {
    impl_->currentTime = time;
    update();
}

double RotoMaskEditor::currentTime() const {
    return impl_->currentTime;
}

void RotoMaskEditor::setOnionSkin(bool enabled, double previousTime, double nextTime) {
    impl_->onionSkinEnabled = enabled;
    impl_->onionPrevTime = previousTime;
    impl_->onionNextTime = nextTime;
    update();
}

bool RotoMaskEditor::onionSkinEnabled() const {
    return impl_->onionSkinEnabled;
}

double RotoMaskEditor::onionPreviousTime() const {
    return impl_->onionPrevTime;
}

double RotoMaskEditor::onionNextTime() const {
    return impl_->onionNextTime;
}

// ========================================
// 編集モード
// ========================================

void RotoMaskEditor::setEditMode(RotoEditMode mode) {
    impl_->editMode = mode;
    setCursor(mode == RotoEditMode::Draw ? Qt::CrossCursor : Qt::ArrowCursor);
    setProperty("artifactRotoEditMode", rotoEditModeLabel(mode));
    setProperty("artifactRotoEditModeText", rotoEditModeLabel(mode));
    Q_EMIT editModeChanged(mode);
    update();
}

RotoEditMode RotoMaskEditor::editMode() const {
    return impl_->editMode;
}

void RotoMaskEditor::setDefaultInterpolation(RotoMask::Interpolation interp) {
    impl_->defaultInterpolation = interp;
}

// ========================================
// 表示設定
// ========================================

void RotoMaskEditor::setShowGrid(bool show) {
    impl_->showGrid = show;
    update();
}

bool RotoMaskEditor::showGrid() const {
    return impl_->showGrid;
}

void RotoMaskEditor::setGridSize(int size) {
    impl_->gridSize = size;
    update();
}

int RotoMaskEditor::gridSize() const {
    return impl_->gridSize;
}

void RotoMaskEditor::setZoom(double zoom) {
    impl_->zoom = std::clamp(zoom, 0.1, 20.0);
    Q_EMIT zoomChanged(impl_->zoom);
    update();
}

double RotoMaskEditor::zoom() const {
    return impl_->zoom;
}

void RotoMaskEditor::setPan(const QPointF& pan) {
    impl_->pan = pan;
    update();
}

QPointF RotoMaskEditor::pan() const {
    return impl_->pan;
}

// ========================================
// 選択
// ========================================

RotoSelection RotoMaskEditor::selection() const {
    return impl_->selection;
}

void RotoMaskEditor::clearSelection() {
    impl_->selection = RotoSelection();
    Q_EMIT selectionChanged(impl_->selection);
    update();
}

void RotoMaskEditor::selectVertex(int vertexIndex) {
    impl_->selection.type = SelectionType::Vertex;
    impl_->selection.vertexIndex = vertexIndex;
    Q_EMIT selectionChanged(impl_->selection);
    update();
}

// ========================================
// 座標変換
// ========================================

QPointF RotoMaskEditor::screenToMask(const QPointF& screenPos) const {
    return (screenPos - impl_->pan) / impl_->zoom;
}

QPointF RotoMaskEditor::maskToScreen(const QPointF& maskPos) const {
    return maskPos * impl_->zoom + impl_->pan;
}

// ========================================
// 操作
// ========================================

void RotoMaskEditor::deleteSelectedVertex() {
    if (!impl_->mask || impl_->selection.type != SelectionType::Vertex) return;
    
    impl_->saveUndoState();
    
    auto ids = impl_->mask->vertexIDs();
    if (impl_->selection.vertexIndex >= 0 && 
        impl_->selection.vertexIndex < static_cast<int>(ids.size())) {
        impl_->mask->removeVertex(ids[impl_->selection.vertexIndex]);
    }
    
    clearSelection();
    Q_EMIT maskChanged();
    update();
}

void RotoMaskEditor::clearAllVertices() {
    if (!impl_->mask) return;
    
    impl_->saveUndoState();
    impl_->mask->clearVertices();
    clearSelection();
    Q_EMIT maskChanged();
    update();
}

void RotoMaskEditor::undo() {
    if (impl_->undoStack.empty()) return;
    
    if (impl_->mask) {
        impl_->redoStack.push_back(impl_->mask->clone());
    }
    
    *impl_->mask = impl_->undoStack.back();
    impl_->undoStack.pop_back();
    
    Q_EMIT maskChanged();
    update();
}

void RotoMaskEditor::redo() {
    if (impl_->redoStack.empty()) return;
    
    if (impl_->mask) {
        impl_->undoStack.push_back(impl_->mask->clone());
    }
    
    *impl_->mask = impl_->redoStack.back();
    impl_->redoStack.pop_back();
    
    Q_EMIT maskChanged();
    update();
}

// ========================================
// 描画
// ========================================

void RotoMaskEditor::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);
    
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::TextAntialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    
    // 背景
    painter.fillRect(rect(), QColor(30, 30, 30));
    
    // グリッド
    if (impl_->showGrid) {
        drawGrid(painter);
    }

    // オニオンスキン（前後フレームのゴースト。現在のパスより下に描く）
    if (impl_->onionSkinEnabled && impl_->mask) {
        drawPathAtTime(painter, impl_->onionPrevTime, QColor(255, 140, 60, 110), 1.25);
        drawPathAtTime(painter, impl_->onionNextTime, QColor(80, 180, 255, 110), 1.25);
    }

    // パス
    drawPath(painter);
    
    // 制御点
    drawTangents(painter);
    
    // 頂点
    drawVertices(painter);
    
    // 選択ハイライト
    drawSelection(painter);
}

void RotoMaskEditor::drawGrid(QPainter& painter) {
    painter.setPen(QPen(impl_->gridColor, 1));
    
    double scaledGrid = impl_->gridSize * impl_->zoom;
    
    // 縦線
    double startX = std::fmod(impl_->pan.x(), scaledGrid);
    for (double x = startX; x < width(); x += scaledGrid) {
        painter.drawLine(static_cast<int>(x), 0, static_cast<int>(x), height());
    }
    
    // 横線
    double startY = std::fmod(impl_->pan.y(), scaledGrid);
    for (double y = startY; y < height(); y += scaledGrid) {
        painter.drawLine(0, static_cast<int>(y), width(), static_cast<int>(y));
    }
}

void RotoMaskEditor::drawPath(QPainter& painter) {
    drawPathAtTime(painter, impl_->currentTime, impl_->pathColor, 2.25);
}

void RotoMaskEditor::drawPathAtTime(QPainter& painter, double time,
                                    const QColor& color, double width) {
    if (!impl_->mask) return;

    auto vertices = impl_->mask->sampleVertices(time);
    if (vertices.empty()) return;

    // パスを構築
    QPainterPath path;
    auto screenPos = maskToScreen(vertices[0].position);
    path.moveTo(screenPos);

    int n = static_cast<int>(vertices.size());
    int segments = impl_->mask->isClosed() ? n : n - 1;

    for (int i = 0; i < segments; ++i) {
        const auto& v0 = vertices[i];
        const auto& v1 = vertices[(i + 1) % n];

        QPointF p1 = maskToScreen(v0.position + v0.outTangent);
        QPointF p2 = maskToScreen(v1.position + v1.inTangent);
        QPointF p3 = maskToScreen(v1.position);

        path.cubicTo(p1, p2, p3);
    }

    painter.setPen(QPen(color, width, Qt::SolidLine,
                        Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(path);
}

void RotoMaskEditor::drawVertices(QPainter& painter) {
    if (!impl_->mask) return;
    
    auto vertices = impl_->getCurrentVertices();
    
    for (int i = 0; i < static_cast<int>(vertices.size()); ++i) {
        QPointF screenPos = maskToScreen(vertices[i].position);
        
        bool isSelected = (impl_->selection.type == SelectionType::Vertex && 
                          impl_->selection.vertexIndex == i);
        
        const QRectF box = centeredSquare(screenPos, kVertexHandleHalfSize);
        const QColor color = isSelected ? impl_->selectedVertexColor : impl_->vertexColor;
        painter.setPen(QPen(Qt::black, 2.0, Qt::SolidLine,
                            Qt::SquareCap, Qt::MiterJoin));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(box.adjusted(0.5, 0.5, -0.5, -0.5));
        painter.setPen(QPen(color, 1.2, Qt::SolidLine,
                            Qt::SquareCap, Qt::MiterJoin));
        painter.drawRect(box);
    }
}

void RotoMaskEditor::drawTangents(QPainter& painter) {
    if (!impl_->mask) return;
    
    auto vertices = impl_->getCurrentVertices();
    
    for (int i = 0; i < static_cast<int>(vertices.size()); ++i) {
        const auto& v = vertices[i];
        QPointF vertexScreen = maskToScreen(v.position);
        
        // 入力タンジェント
        if (!v.inTangent.isNull()) {
            QPointF inScreen = maskToScreen(v.position + v.inTangent);
            painter.setPen(QPen(impl_->tangentLineColor, 1, Qt::DashLine));
            painter.drawLine(vertexScreen, inScreen);
            
            painter.setPen(QPen(Qt::black, 1.0, Qt::SolidLine,
                                Qt::SquareCap, Qt::MiterJoin));
            painter.setBrush(QBrush(impl_->tangentColor));
            painter.drawEllipse(inScreen, kTangentHandleRadius, kTangentHandleRadius);
        }
        
        // 出力タンジェント
        if (!v.outTangent.isNull()) {
            QPointF outScreen = maskToScreen(v.position + v.outTangent);
            painter.setPen(QPen(impl_->tangentLineColor, 1, Qt::DashLine));
            painter.drawLine(vertexScreen, outScreen);
            
            painter.setPen(QPen(Qt::black, 1.0, Qt::SolidLine,
                                Qt::SquareCap, Qt::MiterJoin));
            painter.setBrush(QBrush(impl_->tangentColor));
            painter.drawEllipse(outScreen, kTangentHandleRadius, kTangentHandleRadius);
        }
    }
}

void RotoMaskEditor::drawSelection(QPainter& painter) {
    // 選択頂点のハイライト（すでにdrawVerticesで処理）
    Q_UNUSED(painter);
}

// ========================================
// マウスイベント
// ========================================

void RotoMaskEditor::mousePressEvent(QMouseEvent* event) {
    QPointF maskPos = screenToMask(event->position());
    
    switch (impl_->editMode) {
        case RotoEditMode::Draw: {
            if (!impl_->mask) break;

            // 3頂点以上ある状態で先頭頂点をクリックしたら追加せずパスを閉じる（ペン操作）
            auto idsBefore = impl_->mask->vertexIDs();
            if (!impl_->mask->isClosed() && idsBefore.size() >= 3) {
                const QPointF firstScreen = maskToScreen(
                    impl_->mask->vertexPosition(idsBefore.front(), impl_->currentTime));
                const QRectF firstBox = centeredSquare(firstScreen, kVertexHandleHalfSize + 2.0);
                if (firstBox.contains(event->position())) {
                    impl_->saveUndoState();
                    impl_->mask->setClosed(true);
                    selectVertex(0);
                    Q_EMIT maskChanged();
                    break;
                }
            }

            impl_->saveUndoState();

            // 新しい頂点を追加
            int id = impl_->mask->addVertex(maskPos);
            impl_->mask->setPositionInterpolation(id, impl_->defaultInterpolation);

            // 前の頂点があれば、その出力タンジェントを自動設定
            // （ただしドラッグで引いたタンジェントは上書きしない）
            auto ids = impl_->mask->vertexIDs();
            if (ids.size() >= 2) {
                int prevId = ids[ids.size() - 2];
                QPointF prevPos = impl_->mask->vertexPosition(prevId, impl_->currentTime);
                QPointF dir = maskPos - prevPos;
                double len = std::sqrt(dir.x() * dir.x() + dir.y() * dir.y());
                if (len > 0.1) {
                    dir /= len;
                    if (impl_->mask->outTangent(prevId, impl_->currentTime).isNull()) {
                        impl_->mask->setOutTangent(prevId, dir * len * 0.3, impl_->currentTime);
                    }
                    impl_->mask->setInTangent(id, -dir * len * 0.3, impl_->currentTime);
                }
            }

            // ボタンを押したままドラッグすると滑らかなタンジェントを引く
            impl_->isDrawing = true;
            impl_->drawVertexId = id;
            impl_->drawPressPos = maskPos;
            impl_->lastDrawPos = maskPos;

            selectVertex(static_cast<int>(ids.size()) - 1);
            Q_EMIT vertexAdded(id);
            Q_EMIT maskChanged();
            break;
        }
        
        case RotoEditMode::Select:
        case RotoEditMode::Edit: {
            if (!impl_->mask) break;

            auto ids = impl_->mask->vertexIDs();
            // タンジェントハンドルを頂点より先に判定する（小さな当たり領域のため）
            const int outIdx = hitTestTangent(event->position(), true);
            const int inIdx = outIdx >= 0 ? -1 : hitTestTangent(event->position(), false);
            if (outIdx >= 0 || inIdx >= 0) {
                const bool isOut = outIdx >= 0;
                const int tangentIdx = isOut ? outIdx : inIdx;
                impl_->saveUndoState();
                impl_->selection.type = isOut ? SelectionType::OutTangent : SelectionType::InTangent;
                impl_->selection.vertexIndex = tangentIdx;
                Q_EMIT selectionChanged(impl_->selection);
                impl_->isDragging = true;
                impl_->dragKind = isOut ? Impl::DragKind::OutTangent : Impl::DragKind::InTangent;
                impl_->dragStartPos = maskPos;
                const auto vertexId = ids[static_cast<std::size_t>(tangentIdx)];
                impl_->dragOriginalValue = impl_->mask->vertexPosition(vertexId, impl_->currentTime);
                impl_->dragOriginalInTangent = impl_->mask->inTangent(vertexId, impl_->currentTime);
                impl_->dragOriginalOutTangent = impl_->mask->outTangent(vertexId, impl_->currentTime);
                break;
            }

            int vertexIdx = hitTestVertex(event->position());
            if (vertexIdx >= 0) {
                impl_->saveUndoState();
                selectVertex(vertexIdx);
                impl_->isDragging = true;
                impl_->dragKind = Impl::DragKind::Vertex;
                impl_->dragStartPos = maskPos;

                impl_->dragOriginalValue = impl_->mask->vertexPosition(
                    ids[static_cast<std::size_t>(vertexIdx)], impl_->currentTime);
            } else {
                clearSelection();
            }
            break;
        }
        
        case RotoEditMode::Delete: {
            int vertexIdx = hitTestVertex(event->position());
            if (vertexIdx >= 0) {
                impl_->selection.vertexIndex = vertexIdx;
                impl_->selection.type = SelectionType::Vertex;
                deleteSelectedVertex();
            }
            break;
        }
    }
    
    update();
}

void RotoMaskEditor::mouseMoveEvent(QMouseEvent* event) {
    if (!event) {
        return;
    }

    if (!impl_->isDragging) {
        const QPointF screenPos = event->position();
        if (!impl_->mask) {
            unsetCursor();
            update();
            return;
        }

        const bool overVertex = hitTestVertex(screenPos, kVertexHandleHalfSize + 2.0) >= 0;
        const bool overTangent =
            hitTestTangent(screenPos, true, kTangentHandleRadius + 2.0) >= 0 ||
            hitTestTangent(screenPos, false, kTangentHandleRadius + 2.0) >= 0;

        switch (impl_->editMode) {
            case RotoEditMode::Draw:
                setCursor(Qt::CrossCursor);
                break;
            case RotoEditMode::Delete:
                setCursor((overVertex || overTangent) ? Qt::ForbiddenCursor : Qt::ArrowCursor);
                break;
            case RotoEditMode::Select:
                setCursor((overVertex || overTangent) ? Qt::OpenHandCursor : Qt::ArrowCursor);
                break;
            case RotoEditMode::Edit:
                setCursor((overVertex || overTangent) ? Qt::SizeAllCursor : Qt::ArrowCursor);
                break;
        }
    } else {
        setCursor(Qt::ClosedHandCursor);
    }

    // 描画中にボタンを押したままドラッグしたら、新頂点のタンジェントを引く
    if (impl_->isDrawing && impl_->mask && impl_->drawVertexId >= 0 &&
        (event->buttons() & Qt::LeftButton) != 0) {
        const QPointF drawMaskPos = screenToMask(event->position());
        const QPointF drawDelta = drawMaskPos - impl_->drawPressPos;
        impl_->mask->setOutTangent(impl_->drawVertexId, drawDelta, impl_->currentTime);
        impl_->mask->setInTangent(impl_->drawVertexId, -drawDelta, impl_->currentTime);
        impl_->lastDrawPos = drawMaskPos;
        Q_EMIT maskChanged();
        update();
        return;
    }

    if (!impl_->isDragging || !impl_->mask) {
        update();
        return;
    }

    auto ids = impl_->mask->vertexIDs();
    if (impl_->selection.vertexIndex < 0 ||
        impl_->selection.vertexIndex >= static_cast<int>(ids.size())) {
        update();
        return;
    }
    const auto draggedId = ids[static_cast<std::size_t>(impl_->selection.vertexIndex)];

    // Undo保存はドラッグ開始時（mousePress）に1回だけ行う。ムーブ毎に保存すると
    // 履歴が中間位置で埋まり、1ドラッグを1つに戻せなくなる。
    QPointF maskPos = screenToMask(event->position());
    switch (impl_->dragKind) {
        case Impl::DragKind::Vertex: {
            QPointF delta = maskPos - impl_->dragStartPos;
            QPointF newPos = impl_->dragOriginalValue + delta;
            impl_->mask->setVertexPosition(draggedId, newPos, impl_->currentTime);
            break;
        }
        case Impl::DragKind::InTangent:
        case Impl::DragKind::OutTangent: {
            const bool isOut = impl_->dragKind == Impl::DragKind::OutTangent;
            const QPointF vertexPos = impl_->mask->vertexPosition(draggedId, impl_->currentTime);
            const QPointF newTangent = maskPos - vertexPos;
            if (isOut) {
                impl_->mask->setOutTangent(draggedId, newTangent, impl_->currentTime);
            } else {
                impl_->mask->setInTangent(draggedId, newTangent, impl_->currentTime);
            }
            // Shiftドラッグでは反対側ハンドルを、元の長さを保ったまま鏡像に追従させる
            if ((event->modifiers() & Qt::ShiftModifier) != 0) {
                const QPointF otherOriginal = isOut ? impl_->dragOriginalInTangent
                                                    : impl_->dragOriginalOutTangent;
                const double otherLength = std::hypot(otherOriginal.x(), otherOriginal.y());
                const double newLength = std::hypot(newTangent.x(), newTangent.y());
                QPointF mirrored;
                if (otherLength <= 0.0) {
                    mirrored = -newTangent;
                } else if (newLength <= 1.0e-9) {
                    mirrored = -otherOriginal;
                } else {
                    mirrored = -newTangent * (otherLength / newLength);
                }
                if (isOut) {
                    impl_->mask->setInTangent(draggedId, mirrored, impl_->currentTime);
                } else {
                    impl_->mask->setOutTangent(draggedId, mirrored, impl_->currentTime);
                }
            }
            break;
        }
        case Impl::DragKind::None:
            break;
    }

    Q_EMIT maskChanged();
    update();
}

void RotoMaskEditor::mouseReleaseEvent(QMouseEvent* event) {
    Q_UNUSED(event);
    impl_->isDragging = false;
    impl_->dragKind = Impl::DragKind::None;
    impl_->isDrawing = false;
    impl_->drawVertexId = -1;
}

void RotoMaskEditor::mouseDoubleClickEvent(QMouseEvent* event) {
    if (!impl_->mask) {
        return;
    }

    // Editモードでセグメント上をダブルクリックしたら、その位置に頂点を挿入する
    if (impl_->editMode == RotoEditMode::Edit) {
        const int segmentIndex = hitTestSegment(event->position());
        const bool onVertex = hitTestVertex(event->position()) >= 0;
        if (segmentIndex >= 0 && !onVertex) {
            auto ids = impl_->mask->vertexIDs();
            if (segmentIndex < static_cast<int>(ids.size())) {
                impl_->saveUndoState();
                const int newId = impl_->mask->insertVertexAfter(
                    ids[static_cast<std::size_t>(segmentIndex)],
                    screenToMask(event->position()));
                selectVertex(segmentIndex + 1);
                Q_EMIT vertexAdded(newId);
                Q_EMIT maskChanged();
                update();
                return;
            }
        }
    }

    // ダブルクリックでパスを閉じる（頂点が足りない場合は開いたままにする）
    if (impl_->mask->vertexCount() >= 3) {
        impl_->saveUndoState();
        impl_->mask->setClosed(true);
        Q_EMIT maskChanged();
    }
    update();
}

void RotoMaskEditor::keyPressEvent(QKeyEvent* event) {
    if (!event) {
        return;
    }

    const bool altPressed = (event->modifiers() & Qt::AltModifier) != 0;
    const bool ctrlPressed = (event->modifiers() & Qt::ControlModifier) != 0;
    const bool shiftPressed = (event->modifiers() & Qt::ShiftModifier) != 0;

    switch (event->key()) {
        case Qt::Key_Delete:
        case Qt::Key_Backspace:
            deleteSelectedVertex();
            break;
            
        case Qt::Key_Escape:
            clearSelection();
            break;
            
        case Qt::Key_Z:
            if (ctrlPressed) {
                if (shiftPressed) {
                    redo();
                } else {
                    undo();
                }
            }
            break;
            
        case Qt::Key_P:
            setEditMode(RotoEditMode::Draw);
            break;
            
        case Qt::Key_A:
            if (ctrlPressed) {
                // 全選択
                if (impl_->mask) {
                    // 実装簡略化
                }
            }
            break;

        case Qt::Key_M: {
            const qint64 elapsed = impl_->shortcutTimer.elapsed();
            const bool doubleM = impl_->lastShortcutKey == Qt::Key_M && elapsed >= 0 && elapsed <= 400;
            impl_->shortcutTimer.restart();
            impl_->lastShortcutKey = Qt::Key_M;

            if (doubleM) {
                setProperty("artifactMaskFocus", QStringLiteral("Mask Expansion"));
                setProperty("artifactMaskShortcut", QStringLiteral("MM"));
            } else {
                setProperty("artifactMaskFocus", QStringLiteral("Mask List"));
                setProperty("artifactMaskShortcut", QStringLiteral("M"));
            }
            update();
            break;
        }

        case Qt::Key_F:
            if (!ctrlPressed) {
                setProperty("artifactMaskFocus", QStringLiteral("Mask Feather"));
                setProperty("artifactMaskShortcut", QStringLiteral("F"));
                update();
            }
            break;

        case Qt::Key_T:
            if (!ctrlPressed) {
                setProperty("artifactMaskFocus", QStringLiteral("Mask Opacity"));
                setProperty("artifactMaskShortcut", QStringLiteral("T"));
                update();
            }
            break;

        case Qt::Key_V:
            if (altPressed) {
                setProperty("artifactMaskFocus", QStringLiteral("Vertex Tangents"));
                setProperty("artifactMaskShortcut", QStringLiteral("Alt+V"));
                update();
            } else {
                setEditMode(RotoEditMode::Select);
            }
            break;
    }
    
    QWidget::keyPressEvent(event);
}

void RotoMaskEditor::wheelEvent(QWheelEvent* event) {
    double delta = event->angleDelta().y() / 120.0;
    double factor = std::pow(1.1, delta);
    
    QPointF mousePos = event->position();
    QPointF beforeZoom = screenToMask(mousePos);
    
    setZoom(zoom() * factor);
    
    QPointF afterZoom = screenToMask(mousePos);
    setPan(pan() + (afterZoom - beforeZoom) * zoom());
}

// ========================================
// ヒットテスト
// ========================================

SelectionType RotoMaskEditor::hitTest(const QPointF& screenPos, int& outVertexIndex) {
    outVertexIndex = hitTestTangent(screenPos, true);
    if (outVertexIndex >= 0) {
        return SelectionType::OutTangent;
    }
    outVertexIndex = hitTestTangent(screenPos, false);
    if (outVertexIndex >= 0) {
        return SelectionType::InTangent;
    }
    outVertexIndex = hitTestVertex(screenPos);
    if (outVertexIndex >= 0) {
        return SelectionType::Vertex;
    }
    return SelectionType::None;
}

int RotoMaskEditor::hitTestSegment(const QPointF& screenPos, double threshold) {
    if (!impl_->mask) return -1;

    auto vertices = impl_->getCurrentVertices();
    const int n = static_cast<int>(vertices.size());
    if (n < 2) return -1;

    const int segments = impl_->mask->isClosed() ? n : n - 1;
    const double effectiveThreshold = threshold > 0.0 ? threshold : 8.0;
    int bestSegment = -1;
    double bestDistance = effectiveThreshold;

    constexpr int kSamplesPerSegment = 16;
    for (int i = 0; i < segments; ++i) {
        const auto& v0 = vertices[static_cast<std::size_t>(i)];
        const auto& v1 = vertices[static_cast<std::size_t>((i + 1) % n)];
        const QPointF cp0 = v0.position + v0.outTangent;
        const QPointF cp1 = v1.position + v1.inTangent;
        for (int s = 0; s <= kSamplesPerSegment; ++s) {
            const double t = static_cast<double>(s) / static_cast<double>(kSamplesPerSegment);
            const double u = 1.0 - t;
            const QPointF sampled = u * u * u * v0.position
                + 3.0 * u * u * t * cp0 + 3.0 * u * t * t * cp1 + t * t * t * v1.position;
            const QPointF delta = maskToScreen(sampled) - screenPos;
            const double distance = std::hypot(delta.x(), delta.y());
            if (distance < bestDistance) {
                bestDistance = distance;
                bestSegment = i;
            }
        }
    }
    return bestSegment;
}

int RotoMaskEditor::hitTestVertex(const QPointF& screenPos, double threshold) {
    if (!impl_->mask) return -1;
    
    auto vertices = impl_->getCurrentVertices();
    const double effectiveThreshold = threshold > 0.0 ? threshold : (kVertexHandleHalfSize + 2.0);
    
    for (int i = 0; i < static_cast<int>(vertices.size()); ++i) {
        QPointF vertexScreen = maskToScreen(vertices[i].position);
        const QRectF box = centeredSquare(vertexScreen, effectiveThreshold);

        if (box.contains(screenPos)) {
            return i;
        }
    }
    
    return -1;
}

int RotoMaskEditor::hitTestTangent(const QPointF& screenPos, bool isOutTangent, double threshold) {
    if (!impl_->mask) return -1;
    
    auto vertices = impl_->getCurrentVertices();
    
    for (int i = 0; i < static_cast<int>(vertices.size()); ++i) {
        const auto& v = vertices[i];
        QPointF tangent = isOutTangent ? v.outTangent : v.inTangent;
        
        if (tangent.isNull()) continue;
        
        QPointF tangentScreen = maskToScreen(v.position + tangent);
        const double effectiveThreshold = threshold > 0.0 ? threshold : (kTangentHandleRadius + 2.0);
        const QRectF box = centeredSquare(tangentScreen, effectiveThreshold);

        if (box.contains(screenPos)) {
            return i;
        }
    }
    
    return -1;
}

} // namespace ArtifactCore
