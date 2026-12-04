#include "app/ApplicationContext.h"
#include "app/ApplicationController.h"
#include "app/PreviewImageProvider.h"
#include "core/Project.h"
#include "core/ProjectSettings.h"
#include "core/Version.h"
#include "models/MediaBinModel.h"
#include "models/RecentProjectsModel.h"
#include "models/TimelineModel.h"
#include "services/ExportService.h"
#include "services/PlaybackEngine.h"
#include "services/SettingsService.h"

#include <QColor>
#include <QDebug>
#include <QFont>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QIcon>
#include <QPalette>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QUrl>
#include <QtQml/qqml.h>

namespace {

void loadVeyraFonts()
{
    const QStringList fontResources = {
        QStringLiteral(":/fonts/Inter-Regular.ttf"),
        QStringLiteral(":/fonts/Inter-Medium.ttf"),
        QStringLiteral(":/fonts/Inter-SemiBold.ttf"),
        QStringLiteral(":/fonts/Inter-Bold.ttf"),
        QStringLiteral(":/fonts/JetBrainsMono-Regular.ttf"),
    };
    for (const QString &resource : fontResources) {
        const int id = QFontDatabase::addApplicationFont(resource);
        if (id < 0) {
            qWarning() << "Could not load bundled font" << resource;
        }
    }

    QFont font = QGuiApplication::font();
    font.setFamily(QStringLiteral("Inter"));
    font.setPointSizeF(10.0);
    QGuiApplication::setFont(font);
}

void applyDarkPalette()
{
    QPalette palette;
    const QColor window(QStringLiteral("#0B0B10"));
    const QColor surface(QStringLiteral("#121218"));
    const QColor surfaceAlt(QStringLiteral("#1B1B23"));
    const QColor text(QStringLiteral("#F2F1F7"));
    const QColor muted(QStringLiteral("#6F6D7D"));
    const QColor accent(QStringLiteral("#7C3AED"));

    palette.setColor(QPalette::Window, window);
    palette.setColor(QPalette::WindowText, text);
    palette.setColor(QPalette::Base, surface);
    palette.setColor(QPalette::AlternateBase, surfaceAlt);
    palette.setColor(QPalette::ToolTipBase, surfaceAlt);
    palette.setColor(QPalette::ToolTipText, text);
    palette.setColor(QPalette::Text, text);
    palette.setColor(QPalette::PlaceholderText, muted);
    palette.setColor(QPalette::Button, surfaceAlt);
    palette.setColor(QPalette::ButtonText, text);
    palette.setColor(QPalette::BrightText, Qt::white);
    palette.setColor(QPalette::Link, QColor(QStringLiteral("#A78BFA")));
    palette.setColor(QPalette::Highlight, accent);
    palette.setColor(QPalette::HighlightedText, Qt::white);
    palette.setColor(QPalette::Disabled, QPalette::Text, QColor(QStringLiteral("#5D5B6B")));
    palette.setColor(QPalette::Disabled, QPalette::WindowText,
                     QColor(QStringLiteral("#5D5B6B")));
    palette.setColor(QPalette::Disabled, QPalette::ButtonText,
                     QColor(QStringLiteral("#5D5B6B")));
    QGuiApplication::setPalette(palette);
}

void registerQmlTypes()
{
    qmlRegisterUncreatableType<Veyra::Project>(
        "Veyra", 1, 0, "Project", QStringLiteral("Projects are owned by the application."));
    qmlRegisterUncreatableType<Veyra::ProjectSettings>(
        "Veyra", 1, 0, "ProjectSettings",
        QStringLiteral("Project settings are owned by a project."));
    qmlRegisterUncreatableType<Veyra::MediaBinModel>(
        "Veyra", 1, 0, "MediaBinModel",
        QStringLiteral("The media bin is owned by a project."));
    qmlRegisterUncreatableType<Veyra::RecentProjectsModel>(
        "Veyra", 1, 0, "RecentProjectsModel",
        QStringLiteral("Recent projects are owned by the application."));
    qmlRegisterUncreatableType<Veyra::SettingsService>(
        "Veyra", 1, 0, "SettingsService",
        QStringLiteral("Settings are owned by the application."));
    qmlRegisterUncreatableType<Veyra::Timeline>(
        "Veyra", 1, 0, "Timeline",
        QStringLiteral("Timelines are owned by a project."));
    qmlRegisterUncreatableType<Veyra::TimelineClipModel>(
        "Veyra", 1, 0, "TimelineClipModel",
        QStringLiteral("Clip models are owned by a timeline track."));
    qmlRegisterUncreatableType<Veyra::PlaybackEngine>(
        "Veyra", 1, 0, "PlaybackEngine",
        QStringLiteral("The playback engine is owned by the application."));
    qmlRegisterUncreatableType<Veyra::ExportService>(
        "Veyra", 1, 0, "ExportService",
        QStringLiteral("The export service is owned by the application."));
}

} // namespace

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    QCoreApplication::setOrganizationName(QString::fromLatin1(Veyra::kOrganizationName));
    QCoreApplication::setOrganizationDomain(QString::fromLatin1(Veyra::kOrganizationDomain));
    QCoreApplication::setApplicationName(QString::fromLatin1(Veyra::kApplicationName));
    QCoreApplication::setApplicationVersion(Veyra::applicationVersion());

    QGuiApplication::setApplicationDisplayName(QString::fromLatin1(Veyra::kApplicationName));
    QGuiApplication::setDesktopFileName(QString::fromLatin1(Veyra::kApplicationId));
    QGuiApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/veyra-studio.svg")));

    applyDarkPalette();
    loadVeyraFonts();
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    registerQmlTypes();

    Veyra::ApplicationContext context;

    QQmlApplicationEngine engine;
    auto *previewProvider = new Veyra::PreviewImageProvider;
    engine.addImageProvider(QStringLiteral("preview"), previewProvider);
    if (auto *playback = context.controller()->playback()) {
        auto *controller = context.controller();
        QObject::connect(playback, &Veyra::PlaybackEngine::frameImage, &engine,
                         [previewProvider, controller](const QImage &image) {
                             previewProvider->setImage(image);
                             controller->notifyPreviewFrame();
                         });
    }
    qmlRegisterSingletonInstance("Veyra", 1, 0, "App", context.controller());

    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
        [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);

    engine.load(QUrl(QStringLiteral("qrc:/ui/Main.qml")));
    if (engine.rootObjects().isEmpty()) {
        qCritical() << "Veyra Studio failed to load its interface.";
        return 1;
    }

    // Development verification hook: grab the real window offscreen when a
    // path is supplied. It does not affect normal launches.
    if (qEnvironmentVariableIsSet("VEYRA_SCREENSHOT")) {
        const QString path = qEnvironmentVariable("VEYRA_SCREENSHOT");
        bool ok = false;
        const int delayMs =
            qEnvironmentVariableIntValue("VEYRA_SCREENSHOT_DELAY_MS", &ok);
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
        QTimer::singleShot(ok && delayMs > 0 ? delayMs : 3500, &app, [window, path] {
            if (window) {
                window->grabWindow().save(path);
            }
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
