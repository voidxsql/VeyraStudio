#pragma once

#include <QObject>
#include <QString>

class QSettings;

namespace Veyra {

/// Application-scoped preferences, persisted with QSettings. Project-specific
/// values never live here.
class SettingsService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString theme READ theme WRITE setTheme NOTIFY themeChanged)
    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY languageChanged)
    Q_PROPERTY(bool languageChosen READ languageChosen WRITE setLanguageChosen NOTIFY
                   languageChosenChanged)
    Q_PROPERTY(QString uiDensity READ uiDensity WRITE setUiDensity NOTIFY uiDensityChanged)
    Q_PROPERTY(QString defaultProjectDirectory READ defaultProjectDirectory WRITE
                   setDefaultProjectDirectory NOTIFY defaultProjectDirectoryChanged)
    Q_PROPERTY(QString musicDirectory READ musicDirectory WRITE setMusicDirectory NOTIFY
                   musicDirectoryChanged)
    Q_PROPERTY(bool reopenLastProject READ reopenLastProject WRITE setReopenLastProject NOTIFY
                   reopenLastProjectChanged)
    Q_PROPERTY(bool probeMediaMetadata READ probeMediaMetadata WRITE setProbeMediaMetadata NOTIFY
                   probeMediaMetadataChanged)
    Q_PROPERTY(bool confirmBeforeClosing READ confirmBeforeClosing WRITE setConfirmBeforeClosing
                   NOTIFY confirmBeforeClosingChanged)
    Q_PROPERTY(QString lastProjectPath READ lastProjectPath WRITE setLastProjectPath NOTIFY
                   lastProjectPathChanged)

public:
    /// Takes ownership of settings.
    explicit SettingsService(QSettings *settings, QObject *parent = nullptr);
    ~SettingsService() override;

    [[nodiscard]] QString theme() const { return theme_; }
    [[nodiscard]] QString language() const { return language_; }
    [[nodiscard]] bool languageChosen() const { return languageChosen_; }
    [[nodiscard]] QString uiDensity() const { return uiDensity_; }
    [[nodiscard]] QString defaultProjectDirectory() const { return defaultProjectDirectory_; }
    [[nodiscard]] QString musicDirectory() const { return musicDirectory_; }
    [[nodiscard]] bool reopenLastProject() const { return reopenLastProject_; }
    [[nodiscard]] bool probeMediaMetadata() const { return probeMediaMetadata_; }
    [[nodiscard]] bool confirmBeforeClosing() const { return confirmBeforeClosing_; }
    [[nodiscard]] QString lastProjectPath() const { return lastProjectPath_; }

    void setTheme(const QString &theme);
    void setLanguage(const QString &language);
    void setLanguageChosen(bool chosen);
    void setUiDensity(const QString &density);
    void setDefaultProjectDirectory(const QString &directory);
    void setMusicDirectory(const QString &directory);
    void setReopenLastProject(bool enabled);
    void setProbeMediaMetadata(bool enabled);
    void setConfirmBeforeClosing(bool enabled);
    void setLastProjectPath(const QString &path);

    Q_INVOKABLE void resetToDefaults();

    [[nodiscard]] QSettings *settings() const { return settings_; }
    [[nodiscard]] static QString systemProjectDirectory();
    [[nodiscard]] static QStringList availableThemes();
    [[nodiscard]] static QStringList availableLanguages();
    [[nodiscard]] static QStringList availableDensities();

signals:
    void themeChanged();
    void languageChanged();
    void languageChosenChanged();
    void uiDensityChanged();
    void defaultProjectDirectoryChanged();
    void musicDirectoryChanged();
    void reopenLastProjectChanged();
    void probeMediaMetadataChanged();
    void confirmBeforeClosingChanged();
    void lastProjectPathChanged();

private:
    void write(const QString &key, const QVariant &value);

    QSettings *settings_ = nullptr;
    QString theme_ = QStringLiteral("dark");
    QString language_ = QStringLiteral("pt_BR");
    bool languageChosen_ = false;
    QString uiDensity_ = QStringLiteral("comfortable");
    QString defaultProjectDirectory_;
    QString musicDirectory_;
    bool reopenLastProject_ = true;
    bool probeMediaMetadata_ = true;
    bool confirmBeforeClosing_ = true;
    QString lastProjectPath_;
};

} // namespace Veyra
