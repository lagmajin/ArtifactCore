module;
#include <functional>
#include <string>
#include <vector>
//#include <mutex>
//#include <thread>
//#include <queue>
export module Script.Python.CoreAPI;

import Script.Python.Engine;

export namespace ArtifactCore {

/**
 * @brief Registers ArtifactCore's built-in utility functions into Python.
 * These are stateless, underlying engine capabilities (Math, Color, DSP, System).
 * 
 * Usage in Python:
 *   import artifact.core
 *   artifact.core.math.distance([0,0], [10,10])
 *   artifact.core.color.hsv_to_rgb(0.5, 1.0, 1.0)
 *   artifact.core.dsp.db_to_linear(-6.0)
 */
class CorePythonAPI {
public:
    // Application bridge arguments are encoded as individual JSON values so
    // Python bools, numbers, lists, and mappings retain their types.
    using CompositionBridge = std::function<std::string(
        const std::string&, const std::vector<std::string>&)>;

    static void registerAll();
    static void setCompositionBridge(CompositionBridge bridge);

private:
    static void registerMathAPI();
    static void registerColorAPI();
    static void registerDSPAPI();
    static void registerSystemAPI();
    static void registerCompositionAPI();
};

} // namespace ArtifactCore
