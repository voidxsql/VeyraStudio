#include "ApplicationContext.h"

#include "ApplicationController.h"
#include "models/RecentProjectsModel.h"
#include "services/MediaCacheService.h"
#include "services/MediaProbeService.h"
#include "services/PlaybackEngine.h"
#include "services/ProjectService.h"
#include "services/SettingsService.h"

#include <QSettings>

namespace Veyra {

ApplicationContext::ApplicationContext(QObject *parent)
    : QObject(parent)
{
    settings_ = new SettingsService(new QSettings(), this);
    projects_ = new ProjectService(this);
    probes_ = new MediaProbeService(this);
    cache_ = new MediaCacheService(this);
    playback_ = new PlaybackEngine(this);
    recentProjects_ = new RecentProjectsModel(settings_, this);
    controller_ = new ApplicationController(settings_, projects_, probes_, recentProjects_, cache_,
                                            playback_, this);
}

ApplicationContext::~ApplicationContext() = default;

} // namespace Veyra
