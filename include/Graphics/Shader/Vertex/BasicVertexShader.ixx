module;
#include <QByteArray>

#include "..\..\..\Define\DllExportMacro.hpp"

export module Graphics.Shader.HLSL.Basics.Vertex;

export namespace ArtifactCore {

 extern LIBRARY_DLL_API const QByteArray lineShaderVSText;

 //extern LIBRARY_DLL_API const QByteArray g_qsBasicSprite2DI;

 extern LIBRARY_DLL_API const QByteArray g_qsBasic2DVS;

 extern LIBRARY_DLL_API const QByteArray drawOutlineRectVSSource;


 extern LIBRARY_DLL_API const QByteArray drawSolidRectVSSource;
 extern LIBRARY_DLL_API const QByteArray drawSolidRectTransformVSSource;
 extern LIBRARY_DLL_API const QByteArray drawBatchSolidRectVSSource;
 extern LIBRARY_DLL_API const QByteArray drawSpriteTransformVSSource;



};
