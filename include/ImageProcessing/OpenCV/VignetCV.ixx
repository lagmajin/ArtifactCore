module;
#include <utility>
#include "../../Define/DllExportMacro.hpp"
#include <opencv2/core/mat.hpp>
export module ImageProcessing:Vignette;


export namespace ArtifactCore {

 LIBRARY_DLL_API cv::Mat vignetteEffect(const cv::Mat& input);

}
