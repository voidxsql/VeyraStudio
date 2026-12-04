#include "SettingsService.h"

#include <QDir>
#include <QSettings>
#include <QStandardPaths>

namespace Veyra {
namespace {

// Settings live in a "preferences" group rather than "general": QSettings
// treats "General" as the reserved INI root section, and writing keys such as
// "general/theme" can be canonicalised to "General/theme", which no longer
// matches the lowercase lookup on the next launch.
const QString kThemeKey = QStringLiteral("preferences/theme");
const QString kLanguageKey = QStringLiteral("preferences/language");
const QString kLanguageChosenKey = QStringLiteral("preferences/languageChosen");
const QString kDensityKey = QStringLiteral("preferences/uiDensity");
const QString kDefaultProjectDirKey = QStringLiteral("preferences/defaultProjectDirectory");
const QString kMusicDirKey = QStringLiteral("preferences/musicDirectory");
const QString kReopenKey = QStringLiteral("preferences/reopenLastProject");
const QString kProbeKey = QStringLiteral("preferences/probeMediaMetadata");
const QString kConfirmCloseKey = QStringLiteral("preferences/confirmBeforeClosing");
const QString kLastProjectKey = QStringLiteral("preferences/lastProjectPath");

} // namespace

SettingsService::SettingsService(QSettings *settings, QObject *parent)
    : QObject(parent)
    , settings_(settings)
    , defaultProjectDirectory_(systemProjectDirectory())
{
    Q_ASSERT(settings_);

    const QString storedTheme = settings_->value(kThemeKey, QStringLiteral("dark")).toString();
    if (availableThemes().contains(storedTheme)) {
        theme_ = storedTheme;
    } else {
        settings_->setValue(kThemeKey, theme_);
    }

    const QString storedLanguage =
        settings_->value(kLanguageKey, QStringLiteral("pt_BR")).toString();
    if (availableLanguages().contains(storedLanguage)) {
        language_ = storedLanguage;
    } else {
        settings_->setValue(kLanguageKey, language_);
    }
    languageChosen_ = settings_->value(kLanguageChosenKey, false).toBool();

    const QString storedDensity =
        settings_->value(kDensityKey, QStringLiteral("comfortable")).toString();
    if (availableDensities().contains(storedDensity)) {
        uiDensity_ = storedDensity;
    } else {
        settings_->setValue(kDensityKey, uiDensity_);
    }

    const QString storedDirectory = settings_->value(kDefaultProjectDirKey).toString().trimmed();
    if (!storedDirectory.isEmpty()) {
        defaultProjectDirectory_ = QDir(storedDirectory).absolutePath();
    }

    const QStringList musicLocations =
        QStandardPaths::standardLocations(QStandardPaths::MusicLocation);
    if (!musicLocations.isEmpty()) {
        musicDirectory_ = musicLocations.first();
    }
    const QString storedMusic = settings_->value(kMusicDirKey).toString().trimmed();
    if (!storedMusic.isEmpty()) {
        musicDirectory_ = QDir(storedMusic).absolutePath();
    }

    reopenLastProject_ = settings_->value(kReopenKey, true).toBool();
    probeMediaMetadata_ = settings_->value(kProbeKey, true).toBool();
    confirmBeforeClosing_ = settings_->value(kConfirmCloseKey, true).toBool();
    lastProjectPath_ = settings_->value(kLastProjectKey).toString();
    settings_->sync();
}

SettingsService::~SettingsService()
{
    if (settings_) {
        settings_->sync();
        delete settings_;
    }
}

QStringList SettingsService::availableThemes()
{
    return {QStringLiteral("dark"),        QStringLiteral("midnight"),
            QStringLiteral("pink-light"),  QStringLiteral("pink-dark"),
            QStringLiteral("blue-light"),  QStringLiteral("blue-dark"),
            QStringLiteral("red-light"),   QStringLiteral("red-dark"),
            QStringLiteral("green-dark")};
}

QStringList SettingsService::availableLanguages()
{
    return {QStringLiteral("pt_BR"), QStringLiteral("en")};
}

QStringList SettingsService::availableDensities()
{
    return {QStringLiteral("comfortable"), QStringLiteral("compact")};
}

QString SettingsService::systemProjectDirectory()
{
    QString base = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    if (base.isEmpty()) {
        base = QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
    }
    if (base.isEmpty()) {
        base = QDir::homePath();
    }
    return QDir(base).filePath(QStringLiteral("Veyra Studio"));
}

void SettingsService::write(const QString &key, const QVariant &value)
{
    settings_->setValue(key, value);
    settings_->sync();
}

void SettingsService::setTheme(const QString &theme)
{
    if (!availableThemes().contains(theme) || theme == theme_) {
        return;
    }
    theme_ = theme;
    write(kThemeKey, theme_);
    emit themeChanged();
}

void SettingsService::setLanguage(const QString &language)
{
    if (!availableLanguages().contains(language) || language == language_) {
        return;
    }
    language_ = language;
    write(kLanguageKey, language_);
    emit languageChanged();
}

void SettingsService::setLanguageChosen(bool chosen)
{
    if (chosen == languageChosen_) {
        return;
    }
    languageChosen_ = chosen;
    write(kLanguageChosenKey, chosen);
    emit languageChosenChanged();
}

void SettingsService::setUiDensity(const QString &density)
{
    if (!availableDensities().contains(density) || density == uiDensity_) {
        return;
    }
    uiDensity_ = density;
    write(kDensityKey, uiDensity_);
    emit uiDensityChanged();
}

void SettingsService::setDefaultProjectDirectory(const QString &directory)
{
    const QString trimmed = directory.trimmed();
    const QString normalized =
        trimmed.isEmpty() ? systemProjectDirectory() : QDir(trimmed).absolutePath();
    if (normalized == defaultProjectDirectory_) {
        return;
    }
    defaultProjectDirectory_ = normalized;
    write(kDefaultProjectDirKey, defaultProjectDirectory_);
    emit defaultProjectDirectoryChanged();
}

void SettingsService::setMusicDirectory(const QString &directory)
{
    const QString trimmed = directory.trimmed();
    const QStringList locations =
        QStandardPaths::standardLocations(QStandardPaths::MusicLocation);
    const QString fallback = locations.isEmpty() ? QString() : locations.first();
    const QString normalized = trimmed.isEmpty() ? fallback : QDir(trimmed).absolutePath();
    if (normalized == musicDirectory_) {
        return;
    }
    musicDirectory_ = normalized;
    write(kMusicDirKey, musicDirectory_);
    emit musicDirectoryChanged();
}

void SettingsService::setReopenLastProject(bool enabled)
{
    if (enabled == reopenLastProject_) {
        return;
    }
    reopenLastProject_ = enabled;
    write(kReopenKey, enabled);
    emit reopenLastProjectChanged();
}

void SettingsService::setProbeMediaMetadata(bool enabled)
{
    if (enabled == probeMediaMetadata_) {
        return;
    }
    probeMediaMetadata_ = enabled;
    write(kProbeKey, enabled);
    emit probeMediaMetadataChanged();
}

void SettingsService::setConfirmBeforeClosing(bool enabled)
{
    if (enabled == confirmBeforeClosing_) {
        return;
    }
    confirmBeforeClosing_ = enabled;
    write(kConfirmCloseKey, enabled);
    emit confirmBeforeClosingChanged();
}

void SettingsService::setLastProjectPath(const QString &path)
{
    const QString normalized = path.trimmed();
    if (normalized == lastProjectPath_) {
        return;
    }
    lastProjectPath_ = normalized;
    write(kLastProjectKey, lastProjectPath_);
    emit lastProjectPathChanged();
}

void SettingsService::resetToDefaults()
{
    const bool themeChangedNow = theme_ != QLatin1String("dark");
    const bool languageChangedNow = language_ != QLatin1String("pt_BR");
    const bool languageChosenChangedNow = languageChosen_;
    const bool densityChangedNow = uiDensity_ != QLatin1String("comfortable");
    const QString defaultDir = systemProjectDirectory();
    const bool directoryChangedNow = defaultProjectDirectory_ != defaultDir;
    const QStringList musicLocations =
        QStandardPaths::standardLocations(QStandardPaths::MusicLocation);
    const QString defaultMusic = musicLocations.isEmpty() ? QString() : musicLocations.first();
    const bool musicChangedNow = musicDirectory_ != defaultMusic;
    const bool reopenChangedNow = !reopenLastProject_;
    const bool probeChangedNow = !probeMediaMetadata_;
    const bool confirmChangedNow = !confirmBeforeClosing_;

    theme_ = QStringLiteral("dark");
    language_ = QStringLiteral("pt_BR");
    languageChosen_ = false;
    uiDensity_ = QStringLiteral("comfortable");
    defaultProjectDirectory_ = defaultDir;
    musicDirectory_ = defaultMusic;
    reopenLastProject_ = true;
    probeMediaMetadata_ = true;
    confirmBeforeClosing_ = true;

    write(kThemeKey, theme_);
    write(kLanguageKey, language_);
    write(kLanguageChosenKey, languageChosen_);
    write(kDensityKey, uiDensity_);
    write(kDefaultProjectDirKey, defaultProjectDirectory_);
    write(kMusicDirKey, musicDirectory_);
    write(kReopenKey, reopenLastProject_);
    write(kProbeKey, probeMediaMetadata_);
    write(kConfirmCloseKey, confirmBeforeClosing_);

    if (themeChangedNow) {
        emit themeChanged();
    }
    if (languageChangedNow) {
        emit languageChanged();
    }
    if (languageChosenChangedNow) {
        emit languageChosenChanged();
    }
    if (densityChangedNow) {
        emit uiDensityChanged();
    }
    if (directoryChangedNow) {
        emit defaultProjectDirectoryChanged();
    }
    if (musicChangedNow) {
        emit musicDirectoryChanged();
    }
    if (reopenChangedNow) {
        emit reopenLastProjectChanged();
    }
    if (probeChangedNow) {
        emit probeMediaMetadataChanged();
    }
    if (confirmChangedNow) {
        emit confirmBeforeClosingChanged();
    }
}

} // namespace Veyra
