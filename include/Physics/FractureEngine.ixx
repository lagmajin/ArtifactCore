module;
#include <vector>
#include <QVector2D>
#include "../Define/DllExportMacro.hpp"

export module Physics.Fracture;

export namespace ArtifactCore {

/**
 * @brief 剛体を分割する基礎ロジック
 * ポリゴンの切断、質量保存、再構築を管理
 */
class LIBRARY_DLL_API FractureEngine {
public:
    struct FragmentInfo {
        std::vector<QVector2D> vertices;
        QVector2D centroid;
    };

    /**
     * @brief ポリゴンを指定された直線で2つに切断
     * @param originalVertices 元のポリゴンの頂点
     * @param splitPoint 直線上の任意の点
     * @param splitNormal 直線の法線
     */
    static std::vector<FragmentInfo> splitPolygon(const std::vector<QVector2D>& originalVertices, 
                                                const QVector2D& splitPoint, 
                                                const QVector2D& splitNormal);

    /**
     * @brief Voronoi分割を用いた複数破片化
     * @param bounds 外枠
     * @param seedPoints 破片の中心点（ランダム生成など）
     */
    static std::vector<FragmentInfo> voronoiFracture(const std::vector<QVector2D>& bounds, 
                                                   const std::vector<QVector2D>& seedPoints);
};

} // namespace ArtifactCore
