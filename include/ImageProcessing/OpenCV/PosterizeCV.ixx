module;
#include <utility>
#include "../../Define/DllExportMacro.hpp"
#include <opencv2/core/mat.hpp>
export module ImageProcessing:Posterize;



export namespace  ArtifactCore{

 LIBRARY_DLL_API cv::Mat posterizeEffect(const cv::Mat& input, int levels = 4);



}
