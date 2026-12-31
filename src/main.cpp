/**
 * 云净清理（CloudClean）入口。
 *
 * 初始化 Qt 应用、全局网易云风格样式表、元类型注册，然后展示无边框主窗口。
 * 命令行参数见 core/AppConfig.h（--sandbox-root / --open-page / --hw-tab / --auto-expand）。
 */
#include <QCoreApplication>
#include "core/ReleaseClient.h"
#include "core/UpdateJob.h"
#include <QTimer>
#include "app/MainWindow.h"
#include "app/Theme.h"
#include "core/AppConfig.h"
#include "core/CleanHistory.h"
#include "core/CleanModels.h"
#include "core/HardwareModels.h"
#include "core/RegistryModels.h"

#include <QApplication>
#include <QFont>
#include <QIcon>
#include "ui/widgets/ControlStyle.h"
#include "ui/StoragePanel.h"
#include <QTranslator>
#include <QSettings>

int main(int argc, char *argv[])
{
    // 高分屏下使用 PassThrough 舍入，避免 125% / 150% 缩放下图标与文字发虚。
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("CloudClean"));
    QApplication::setOrganizationName(QStringLiteral("CloudClean"));
    QApplication::setApplicationDisplayName(QCoreApplication::translate("CloudClean", "云净清理"));
    QApplication::setApplicationVersion(ReleaseClient::version());

    // 使用 Fusion 基础样式，保证 QSS 在所有 Windows 版本上表现一致。
    ControlStyle::install();
    QFont font(QStringLiteral("Microsoft YaHei UI"));
    font.setPixelSize(13);
    QApplication::setFont(font);
    app.setStyleSheet(Theme::styleSheet());
    app.setWindowIcon(QIcon(":/brand/cloudclean.ico"));

    // 跨线程信号携带的数据类型需要先注册（后台线程 → 界面线程的排队连接）。
    qRegisterMetaType<CleanScanResult>("CleanScanResult");
    qRegisterMetaType<CleanReport>("CleanReport");
    qRegisterMetaType<RegistryScanResult>("RegistryScanResult");
    qRegisterMetaType<RegistryCleanReport>("RegistryCleanReport");
    qRegisterMetaType<HardwareInfo>("HardwareInfo");

    const AppConfig config = AppConfig::fromCommandLine(QCoreApplication::arguments());
    // 提权入口只展示空间管理 UI，不接受执行命令、目标目录或清理项目。
    if (app.arguments().size()==2 && app.arguments().at(1)=="--storage-view") {
        if (!StorageSpace::elevated() || config.sandbox) return 1;
        QSettings prefs(config.appDataDir+"/settings.ini",QSettings::IniFormat);
        Theme::load(prefs.fileName());
        QTranslator translator;
        if (prefs.value("language")=="en" && translator.load(":/i18n/cloudclean_en.qm"))
            app.installTranslator(&translator);
        StoragePanel panel(config);
        panel.setWindowTitle("CloudClean · "+QCoreApplication::translate("CloudClean","系统空间管理"));
        Theme::attach(&panel);
        panel.resize(940,720);
        panel.setMinimumSize(760,520);
        QObject::connect(&panel,&StoragePanel::back,&panel,&QWidget::close);
        panel.show();
        panel.refresh();
        return app.exec();
    }
    MainWindow window(config);
    window.show();
    if (UpdateJob::afterUpdate()) {
        QTimer::singleShot(1000,&window,[&window] {
            if (window.isVisible()) UpdateJob::acknowledge();
        });
    }
    return app.exec();
}
