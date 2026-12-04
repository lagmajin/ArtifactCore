module;
#include <algorithm>
#include <vector>
#include <QObject>
#include <QString>
#include <wobjectdefs.h>
#include <wobjectimpl.h>
#include "../Define/DllExportMacro.hpp"

export module UI.SelectionManager;

import Utils.Id;
import Event.Bus;

export namespace ArtifactCore {

struct SelectionManagerActiveCompositionChangedEvent {
    Id id;
};

struct SelectionManagerLayerSelectionChangedEvent {
    std::vector<Id> ids;
};

struct SelectionManagerAssetSelectionChangedEvent {
    std::vector<Id> ids;
};

/**
 * @brief Singleton to manage global selection state.
 * Syncs between Project View, Timeline, and Inspector.
 */
class LIBRARY_DLL_API SelectionManager : public QObject {
    W_OBJECT(SelectionManager)
private:
    Id activeCompositionId_;
    std::vector<Id> selectedLayerIds_;
    std::vector<Id> selectedAssetIds_;

public:
    static SelectionManager& instance() {
        static SelectionManager s;
        return s;
    }

    // Composition
    void setActiveComposition(const Id& id) {
        if (activeCompositionId_ != id) {
            activeCompositionId_ = id;
            globalEventBus().publish<
                SelectionManagerActiveCompositionChangedEvent>({id});
        }
    }
    Id activeComposition() const { return activeCompositionId_; }

    // Layers
    void selectLayers(const std::vector<Id>& ids) {
        selectedLayerIds_ = ids;
        globalEventBus().publish<SelectionManagerLayerSelectionChangedEvent>(
            {ids});
    }
    void clearLayerSelection() {
        selectedLayerIds_.clear();
        globalEventBus().publish<SelectionManagerLayerSelectionChangedEvent>(
            {std::vector<Id>{}});
    }
    const std::vector<Id>& selectedLayers() const { return selectedLayerIds_; }
    bool isLayerSelected(const Id& id) const {
        return std::find(selectedLayerIds_.begin(), selectedLayerIds_.end(), id) != selectedLayerIds_.end();
    }

    // Assets
    void selectAssets(const std::vector<Id>& ids) {
        selectedAssetIds_ = ids;
        globalEventBus().publish<SelectionManagerAssetSelectionChangedEvent>(
            {ids});
    }
    const std::vector<Id>& selectedAssets() const { return selectedAssetIds_; }

};

W_OBJECT_IMPL(SelectionManager)

}
