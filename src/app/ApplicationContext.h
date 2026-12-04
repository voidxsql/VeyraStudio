#pragma once

#include <QObject>

namespace Veyra {

class ApplicationController;
class MediaCacheService;
class MediaProbeService;
class PlaybackEngine;
class ProjectService;
class RecentProjectsModel;
class SettingsService;

/// Owns the application's services for the lifetime of the process and wires
/// them together. The context is intentionally not exposed to QML; QML talks
/// only to ApplicationController.
class ApplicationContext : public QObject
{
    Q_OBJECT

public:
    explicit ApplicationContext(QObject *parent = nullptr);
    ~ApplicationContext() override;

    [[nodiscard]] ApplicationController *controller() const { return controller_; }

private:
    SettingsService *settings_ = nullptr;
    ProjectService *projects_ = nullptr;
    MediaProbeService *probes_ = nullptr;
    MediaCacheService *cache_ = nullptr;
    PlaybackEngine *playback_ = nullptr;
    RecentProjectsModel *recentProjects_ = nullptr;
    ApplicationController *controller_ = nullptr;
};

} // namespace Veyra
