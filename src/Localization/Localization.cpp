module;
#include <utility>
#include <string>
#include <cmath>
#include <vector>
#include <unordered_map>
#include <memory>
#include <QReadWriteLock>
#include <QString>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QDebug>
#include <QLocale>

module Core.Localization;

import Event.Bus;

namespace ArtifactCore {

namespace {

// 現在の言語から英語までのフォールバック連鎖。
// 繁体字中国語は簡体字中国語を経由してから英語へ落とす。
std::vector<LocaleLanguage> fallbackChainFor(LocaleLanguage lang) {
    switch (lang) {
        case LocaleLanguage::ChineseTraditional:
            return {LocaleLanguage::ChineseTraditional,
                    LocaleLanguage::ChineseSimplified,
                    LocaleLanguage::English};
        case LocaleLanguage::English:
            return {LocaleLanguage::English};
        case LocaleLanguage::Auto:
            return {LocaleLanguage::English};
        default:
            break;
    }
    return {lang, LocaleLanguage::English};
}

QString pluralSuffix(PluralCategory category) {
    switch (category) {
        case PluralCategory::Zero: return QStringLiteral("zero");
        case PluralCategory::One: return QStringLiteral("one");
        case PluralCategory::Two: return QStringLiteral("two");
        case PluralCategory::Few: return QStringLiteral("few");
        case PluralCategory::Many: return QStringLiteral("many");
        case PluralCategory::Other: break;
    }
    return QStringLiteral("other");
}

} // namespace

PluralCategory pluralCategoryFor(LocaleLanguage lang, double count) {
    const double n = std::fabs(count);
    const int i = static_cast<int>(n);
    const bool isInteger = (n == static_cast<double>(i));
    const int mod10 = i % 10;
    const int mod100 = i % 100;

    switch (lang) {
        case LocaleLanguage::English:
            return (isInteger && i == 1) ? PluralCategory::One : PluralCategory::Other;

        case LocaleLanguage::Russian:
            if (isInteger && mod10 == 1 && mod100 != 11) return PluralCategory::One;
            if (isInteger && mod10 >= 2 && mod10 <= 4 &&
                (mod100 < 12 || mod100 > 14)) {
                return PluralCategory::Few;
            }
            if (isInteger && (mod10 == 0 || (mod10 >= 5 && mod10 <= 9) ||
                              (mod100 >= 11 && mod100 <= 14))) {
                return PluralCategory::Many;
            }
            return PluralCategory::Other;

        case LocaleLanguage::Arabic:
            if (isInteger && i == 0) return PluralCategory::Zero;
            if (isInteger && i == 1) return PluralCategory::One;
            if (isInteger && i == 2) return PluralCategory::Two;
            if (isInteger && mod100 >= 3 && mod100 <= 10) return PluralCategory::Few;
            if (isInteger && mod100 >= 11 && mod100 <= 99) return PluralCategory::Many;
            return PluralCategory::Other;

        default:
            break;
    }

    return (isInteger && i == 1) ? PluralCategory::One : PluralCategory::Other;
}

class LocalizationManager::Impl {
public:
    LocaleLanguage currentLang_ = LocaleLanguage::Auto;
    
    // 言語ごとの翻訳マップ (Language -> (Key -> Value))
    std::unordered_map<LocaleLanguage, std::unordered_map<QString, QString>> translations_;
    
    // フォールバック（英語）
    std::unordered_map<QString, QString> fallback_;

    // ホットリロード用（ロックは読み取り経路 translate() と書き取り経路 reload()/load*() で取る）
    QString dirPath_;
    mutable QReadWriteLock lock_;

    void flattenJson(const QJsonObject& obj, const QString& prefix, std::unordered_map<QString, QString>& out) {
        for (auto it = obj.begin(); it != obj.end(); ++it) {
            // `_` 始まりのキーはメタ情報（_meta 等）として翻訳対象から除外する。
            if (it.key().startsWith(QLatin1Char('_'))) {
                continue;
            }
            QString key = prefix.isEmpty() ? it.key() : prefix + "." + it.key();
            if (it->isObject()) {
                flattenJson(it->toObject(), key, out);
            } else if (it->isString()) {
                out[key] = it->toString();
            }
        }
    }
};

LocalizationManager::LocalizationManager() 
    : impl_(std::make_unique<Impl>()) {}

LocalizationManager::~LocalizationManager() = default;

LocalizationManager& LocalizationManager::instance() {
    static LocalizationManager instance;
    return instance;
}

void LocalizationManager::setLanguage(LocaleLanguage lang) {
    if (lang == LocaleLanguage::Auto) {
        const QLocale sys = QLocale::system();
        switch (sys.language()) {
            case QLocale::Japanese:
                lang = LocaleLanguage::Japanese;
                break;
            case QLocale::Chinese:
                lang = sys.name().startsWith(QStringLiteral("zh_TW"))
                    ? LocaleLanguage::ChineseTraditional
                    : LocaleLanguage::ChineseSimplified;
                break;
            case QLocale::Korean: lang = LocaleLanguage::Korean; break;
            case QLocale::French: lang = LocaleLanguage::French; break;
            case QLocale::German: lang = LocaleLanguage::German; break;
            case QLocale::Spanish: lang = LocaleLanguage::Spanish; break;
            case QLocale::Portuguese: lang = LocaleLanguage::Portuguese; break;
            case QLocale::Russian: lang = LocaleLanguage::Russian; break;
            case QLocale::Arabic: lang = LocaleLanguage::Arabic; break;
            case QLocale::Italian: lang = LocaleLanguage::Italian; break;
            case QLocale::Dutch: lang = LocaleLanguage::Dutch; break;
            case QLocale::Polish: lang = LocaleLanguage::Polish; break;
            case QLocale::Turkish: lang = LocaleLanguage::Turkish; break;
            default:
                lang = LocaleLanguage::English;
                break;
        }
    }
    impl_->currentLang_ = lang;
    qDebug() << "[Localization] Language set to:" << static_cast<int>(lang);
    // 言語切替を購読者へ通知（AppMain 等の on-demand 再翻訳ハンドラが反応する）。
    globalEventBus().publish(LocaleChangedEvent{languageCode()});
}

void LocalizationManager::setLanguageCode(const QString& code) {
    const QString normalized = code.trimmed().toLower().replace(QLatin1Char('_'), QLatin1Char('-'));
    if (normalized.startsWith(QStringLiteral("ja"))) return setLanguage(LocaleLanguage::Japanese);
    if (normalized.startsWith(QStringLiteral("zh-tw")) || normalized.startsWith(QStringLiteral("zh-hant")))
        return setLanguage(LocaleLanguage::ChineseTraditional);
    if (normalized.startsWith(QStringLiteral("zh"))) return setLanguage(LocaleLanguage::ChineseSimplified);
    if (normalized.startsWith(QStringLiteral("ko"))) return setLanguage(LocaleLanguage::Korean);
    if (normalized.startsWith(QStringLiteral("fr"))) return setLanguage(LocaleLanguage::French);
    if (normalized.startsWith(QStringLiteral("de"))) return setLanguage(LocaleLanguage::German);
    if (normalized.startsWith(QStringLiteral("es"))) return setLanguage(LocaleLanguage::Spanish);
    if (normalized.startsWith(QStringLiteral("pt"))) return setLanguage(LocaleLanguage::Portuguese);
    if (normalized.startsWith(QStringLiteral("ru"))) return setLanguage(LocaleLanguage::Russian);
    if (normalized.startsWith(QStringLiteral("ar"))) return setLanguage(LocaleLanguage::Arabic);
    if (normalized.startsWith(QStringLiteral("it"))) return setLanguage(LocaleLanguage::Italian);
    if (normalized.startsWith(QStringLiteral("nl"))) return setLanguage(LocaleLanguage::Dutch);
    if (normalized.startsWith(QStringLiteral("pl"))) return setLanguage(LocaleLanguage::Polish);
    if (normalized.startsWith(QStringLiteral("tr"))) return setLanguage(LocaleLanguage::Turkish);
    setLanguage(LocaleLanguage::English);
}

LocaleLanguage LocalizationManager::language() const {
    return impl_->currentLang_;
}

QString LocalizationManager::languageCode() const {
    switch (impl_->currentLang_) {
        case LocaleLanguage::Japanese: return "ja";
        case LocaleLanguage::ChineseSimplified: return "zh";
        case LocaleLanguage::ChineseTraditional: return "zh-TW";
        case LocaleLanguage::Korean: return "ko";
        case LocaleLanguage::French: return "fr";
        case LocaleLanguage::German: return "de";
        case LocaleLanguage::Spanish: return "es";
        case LocaleLanguage::Portuguese: return "pt";
        case LocaleLanguage::Russian: return "ru";
        case LocaleLanguage::Arabic: return "ar";
        case LocaleLanguage::Italian: return "it";
        case LocaleLanguage::Dutch: return "nl";
        case LocaleLanguage::Polish: return "pl";
        case LocaleLanguage::Turkish: return "tr";
        case LocaleLanguage::English: return "en";
        default: return "en";
    }
}

QStringList LocalizationManager::availableLocales() const {
    QStringList result;
    const auto appendIfLoaded = [&](LocaleLanguage lang) {
        if (impl_->translations_.find(lang) == impl_->translations_.end()) {
            return;
        }
        QString code;
        switch (lang) {
            case LocaleLanguage::English: code = QStringLiteral("en"); break;
            case LocaleLanguage::Japanese: code = QStringLiteral("ja"); break;
            case LocaleLanguage::ChineseSimplified: code = QStringLiteral("zh"); break;
            case LocaleLanguage::ChineseTraditional: code = QStringLiteral("zh-TW"); break;
            case LocaleLanguage::Korean: code = QStringLiteral("ko"); break;
            case LocaleLanguage::French: code = QStringLiteral("fr"); break;
            case LocaleLanguage::German: code = QStringLiteral("de"); break;
            case LocaleLanguage::Spanish: code = QStringLiteral("es"); break;
            case LocaleLanguage::Portuguese: code = QStringLiteral("pt"); break;
            case LocaleLanguage::Russian: code = QStringLiteral("ru"); break;
            case LocaleLanguage::Arabic: code = QStringLiteral("ar"); break;
            case LocaleLanguage::Italian: code = QStringLiteral("it"); break;
            case LocaleLanguage::Dutch: code = QStringLiteral("nl"); break;
            case LocaleLanguage::Polish: code = QStringLiteral("pl"); break;
            case LocaleLanguage::Turkish: code = QStringLiteral("tr"); break;
            case LocaleLanguage::Auto: break;
        }
        if (!code.isEmpty()) {
            result.append(code);
        }
    };
    appendIfLoaded(LocaleLanguage::English);
    appendIfLoaded(LocaleLanguage::Japanese);
    appendIfLoaded(LocaleLanguage::ChineseSimplified);
    appendIfLoaded(LocaleLanguage::ChineseTraditional);
    appendIfLoaded(LocaleLanguage::Korean);
    appendIfLoaded(LocaleLanguage::French);
    appendIfLoaded(LocaleLanguage::German);
    appendIfLoaded(LocaleLanguage::Spanish);
    appendIfLoaded(LocaleLanguage::Portuguese);
    appendIfLoaded(LocaleLanguage::Russian);
    appendIfLoaded(LocaleLanguage::Arabic);
    appendIfLoaded(LocaleLanguage::Italian);
    appendIfLoaded(LocaleLanguage::Dutch);
    appendIfLoaded(LocaleLanguage::Polish);
    appendIfLoaded(LocaleLanguage::Turkish);
    return result;
}

int LocalizationManager::translationCount(const QString& localeCode) const {
    const QString normalized = localeCode.trimmed().toLower().replace(QLatin1Char('_'), QLatin1Char('-'));
    LocaleLanguage lang = LocaleLanguage::English;
    if (normalized.startsWith(QStringLiteral("ja"))) {
        lang = LocaleLanguage::Japanese;
    } else if (normalized.startsWith(QStringLiteral("zh-tw")) ||
               normalized.startsWith(QStringLiteral("zh-hant"))) {
        lang = LocaleLanguage::ChineseTraditional;
    } else if (normalized.startsWith(QStringLiteral("zh"))) {
        lang = LocaleLanguage::ChineseSimplified;
    } else if (normalized.startsWith(QStringLiteral("ko"))) {
        lang = LocaleLanguage::Korean;
    } else if (normalized.startsWith(QStringLiteral("fr"))) {
        lang = LocaleLanguage::French;
    } else if (normalized.startsWith(QStringLiteral("de"))) {
        lang = LocaleLanguage::German;
    } else if (normalized.startsWith(QStringLiteral("es"))) {
        lang = LocaleLanguage::Spanish;
    } else if (normalized.startsWith(QStringLiteral("pt"))) {
        lang = LocaleLanguage::Portuguese;
    } else if (normalized.startsWith(QStringLiteral("ru"))) {
        lang = LocaleLanguage::Russian;
    } else if (normalized.startsWith(QStringLiteral("ar"))) {
        lang = LocaleLanguage::Arabic;
    } else if (normalized.startsWith(QStringLiteral("it"))) {
        lang = LocaleLanguage::Italian;
    } else if (normalized.startsWith(QStringLiteral("nl"))) {
        lang = LocaleLanguage::Dutch;
    } else if (normalized.startsWith(QStringLiteral("pl"))) {
        lang = LocaleLanguage::Polish;
    } else if (normalized.startsWith(QStringLiteral("tr"))) {
        lang = LocaleLanguage::Turkish;
    }
    const auto it = impl_->translations_.find(lang);
    return it == impl_->translations_.end() ? 0 : static_cast<int>(it->second.size());
}

QString LocalizationManager::translate(const QString& key) const {
    QReadLocker locker(&impl_->lock_);
    // 現在の言語から英語までの連鎖で解決する
    for (const LocaleLanguage lang : fallbackChainFor(impl_->currentLang_)) {
        const auto langIt = impl_->translations_.find(lang);
        if (langIt == impl_->translations_.end()) {
            continue;
        }
        const auto valIt = langIt->second.find(key);
        if (valIt != langIt->second.end()) {
            return valIt->second;
        }
    }

    // フォールバック（英語）を検索
    auto fbIt = impl_->fallback_.find(key);
    if (fbIt != impl_->fallback_.end()) {
        return fbIt->second;
    }

    // 見つからなければキーを返す
    return key;
}

PluralCategory LocalizationManager::pluralCategory(double count) const {
    QReadLocker locker(&impl_->lock_);
    return pluralCategoryFor(impl_->currentLang_, count);
}

QString LocalizationManager::translatePlural(const QString& baseKey, double count,
                                             const QString& fallbackSingular,
                                             const QString& fallbackPlural) const {
    const QString formatted = QString::number(count);
    const QString categoryKey = baseKey + QLatin1Char('.') + pluralSuffix(pluralCategory(count));
    QString value = translate(categoryKey);
    if (value == categoryKey) {
        const QString otherKey = baseKey + QStringLiteral(".other");
        value = translate(otherKey);
        if (value == otherKey) {
            value = (count == 1.0) ? fallbackSingular : fallbackPlural;
        }
    }
    return value.replace(QStringLiteral("%1"), formatted);
}

void LocalizationManager::addTranslation(LocaleLanguage lang, const QString& key, const QString& value) {
    QWriteLocker locker(&impl_->lock_);
    impl_->translations_[lang][key] = value;
}

bool LocalizationManager::loadFromFile(const String& path, LocaleLanguage lang) {
    return loadFromFile(QString::fromUtf8(path.data(), static_cast<int>(path.length())), lang);
}

// 注: loadFromFile は呼出し側が QWriteLocker を取得済みである前提（loadFromDirectory/reload から呼ばれる）。
bool LocalizationManager::loadFromFile(const QString& qPath, LocaleLanguage lang) {
    QFile file(qPath);
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << "[Localization] Failed to open:" << qPath;
        return false;
    }

    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &err);
    if (err.error != QJsonParseError::NoError) {
        qWarning() << "[Localization] JSON Parse Error:" << err.errorString();
        return false;
    }

    if (!doc.isObject()) {
        qWarning() << "[Localization] Root is not an object";
        return false;
    }

    // 既存のデータをクリアして読み込み
    impl_->translations_[lang].clear();
    impl_->flattenJson(doc.object(), "", impl_->translations_[lang]);
    
    qDebug() << "[Localization] Loaded" << impl_->translations_[lang].size() << "strings from" << qPath;
    return true;
}

// ディレクトリからの一括ロード
bool LocalizationManager::loadFromDirectory(const QString& dirPath) {
    QWriteLocker locker(&impl_->lock_);
    impl_->dirPath_ = dirPath;
    QDir dir(dirPath);
    if (!dir.exists()) return false;

    // 英語をデフォルトフォールバックとしてロード
    QString enPath = dir.filePath("en.json");
    if (QFile::exists(enPath)) {
        loadFromFile(enPath, LocaleLanguage::English);
        impl_->fallback_ = impl_->translations_[LocaleLanguage::English];
    }

    // 利用可能な全言語をロード
    QStringList filters = {"*.json"};
    QFileInfoList files = dir.entryInfoList(filters, QDir::Files);
    for (const auto& fi : files) {
        QString baseName = fi.baseName();
        LocaleLanguage lang = LocaleLanguage::Auto;
        
        if (baseName == "ja") lang = LocaleLanguage::Japanese;
        else if (baseName == "zh" || baseName == "zh-CN") lang = LocaleLanguage::ChineseSimplified;
        else if (baseName == "zh-TW") lang = LocaleLanguage::ChineseTraditional;
        else if (baseName == "ko") lang = LocaleLanguage::Korean;
        else if (baseName == "fr") lang = LocaleLanguage::French;
        else if (baseName == "de") lang = LocaleLanguage::German;
        else if (baseName == "es") lang = LocaleLanguage::Spanish;
        else if (baseName == "pt") lang = LocaleLanguage::Portuguese;
        else if (baseName == "ru") lang = LocaleLanguage::Russian;
        else if (baseName == "ar") lang = LocaleLanguage::Arabic;
        else if (baseName == "it") lang = LocaleLanguage::Italian;
        else if (baseName == "nl") lang = LocaleLanguage::Dutch;
        else if (baseName == "pl") lang = LocaleLanguage::Polish;
        else if (baseName == "tr") lang = LocaleLanguage::Turkish;
        else if (baseName == "en") lang = LocaleLanguage::English;
        else continue; // サポート外の言語

        if (lang != LocaleLanguage::English) {
            loadFromFile(fi.absoluteFilePath(), lang);
        }
    }
    return true;
}

QStringList LocalizationManager::missingKeys() const {
    QStringList result;
    const auto langIt = impl_->translations_.find(impl_->currentLang_);
    for (const auto& [key, value] : impl_->fallback_) {
        (void)value;
        if (langIt == impl_->translations_.end() ||
            langIt->second.find(key) == langIt->second.end()) {
            result.append(key);
        }
    }
    result.sort();
    return result;
}

QStringList LocalizationManager::untranslatedKeys() const {
    QStringList result;
    const auto langIt = impl_->translations_.find(impl_->currentLang_);
    if (langIt == impl_->translations_.end()) {
        return result;
    }
    for (const auto& [key, fallback] : impl_->fallback_) {
        const auto valueIt = langIt->second.find(key);
        if (valueIt != langIt->second.end() && valueIt->second == fallback) {
            result.append(key);
        }
    }
    result.sort();
    return result;
}

QStringList LocalizationManager::loadedKeys() const {
    QStringList result;
    for (const auto& [key, value] : impl_->fallback_) {
        (void)value;
        result.append(key);
    }
    const auto langIt = impl_->translations_.find(impl_->currentLang_);
    if (langIt != impl_->translations_.end()) {
        for (const auto& [key, value] : langIt->second) {
            (void)value;
            if (!result.contains(key)) result.append(key);
        }
    }
    result.sort();
    return result;
}

void LocalizationManager::clearTranslations() {
    QWriteLocker locker(&impl_->lock_);
    impl_->translations_.clear();
    impl_->fallback_.clear();
}

void LocalizationManager::setLocaleDirectory(const QString& dirPath) {
    QWriteLocker locker(&impl_->lock_);
    impl_->dirPath_ = dirPath;
}

void LocalizationManager::reload() {
    if (impl_->dirPath_.isEmpty()) {
        return;
    }
    // loadFromDirectory は内部で QWriteLocker を取得して再読み込み・クリアを行う。
    loadFromDirectory(impl_->dirPath_);
    // 変更を Event.Bus に通知（購読者は on-demand で再取得して再翻訳する）。
    globalEventBus().publish(TranslationsReloadedEvent{availableLocales()});
}

} // namespace ArtifactCore
