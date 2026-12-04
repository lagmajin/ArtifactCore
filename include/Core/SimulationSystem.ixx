export module ArtifactCore.Core.Simulation;

import Memory.SharedPtr;
import Core.ArtifactString;
import Container.NamedVector;
import Container.Debug;

export namespace ArtifactCore {

    /**
     * @brief Base interface for all time-based simulation systems
     */
    class ISimulationSystem {
    public:
        virtual ~ISimulationSystem() = default;
        
        virtual void update(double deltaTime) = 0;
        virtual void reset() = 0;
        
        virtual const String& getName() const = 0;
        virtual void setPaused(bool paused) = 0;
        virtual bool isPaused() const = 0;
    };

    /**
     * @brief Manager for multiple simulation systems
     */
    class SimulationManager {
    public:
        static SimulationManager& instance() {
            static SimulationManager inst;
            return inst;
        }

        void addSystem(SharedPtr<ISimulationSystem> system) {
            systems_.append(system);
        }

        void update(double deltaTime) {
            for (auto& system : systems_) {
                if (!system->isPaused()) {
                    system->update(deltaTime);
                }
            }
        }

        void resetAll() {
            for (auto& system : systems_) {
                system->reset();
            }
        }

    private:
        NamedVector<SharedPtr<ISimulationSystem>> systems_{
            makeNamedVector<SharedPtr<ISimulationSystem>>(ContainerName{"SimulationSystems"})};
    };

}
