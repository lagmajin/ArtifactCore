module;
#include <functional>
#include <vector>

#include <QVariant>
#include "../Define/DllExportMacro.hpp"

export module Property.LinkManager;

import Property.Abstract;

export namespace ArtifactCore {

enum class LinkType {
    Direct,      // そのまま同期
    Inverse,     // 逆転 (1.0 - x または -x)
    Scale,       // 倍率指定
    Offset,      // オフセット追加
    Custom       // ユーザー定義関数 (コールバック)
};

struct PropertyLink {
    AbstractProperty* source = nullptr;
    AbstractProperty* target = nullptr;
    LinkType type = LinkType::Direct;
    float multiplier = 1.0f;
    float offset = 0.0f;
    std::function<QVariant(const QVariant&)> customMapper;
};

class LIBRARY_DLL_API PropertyLinkManager {
public:
    static PropertyLinkManager& instance();

    // リンクを追加
    void addLink(AbstractProperty* source, AbstractProperty* target, LinkType type = LinkType::Direct);
    
    // 詳細なリンクを追加
    void addLink(const PropertyLink& link);

    // 指定したソースプロパティが変更されたときにターゲットを更新
    void updateTargets(AbstractProperty* source);

    // UI / serialization 層が現在のリンクを read-only で列挙するための参照。
    // 所有権は manager にあり、呼び出し側は要素を変更・保持してはならない。
    const std::vector<PropertyLink>& links() const;

    // すべてのリンクを解除
    void clear();

private:
    PropertyLinkManager() = default;
    std::vector<PropertyLink> links_;
};

} // namespace ArtifactCore
