/**
 * 云净清理（CloudClean）入口。
 *
 * 初始化 Qt 应用、全局网易云风格样式表、元类型注册，然后展示无边框主窗口。
 * 命令行参数见 core/AppConfig.h（--sandbox-root / --open-page / --hw-tab / --auto-expand）。
 */
#include <QCoreApplication>
#include "app/IconProvider.h"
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
#include <QPainter>
#include <QStyleFactory>

namespace {

/// 运行时绘制应用图标：红色圆角方块 + 白色清理图标，无需额外的 .ico 资源文件。
QIcon makeAppIcon()
{
    QIcon icon;
    const int sizes[] = {16, 24, 32, 48, 64, 128, 256};
    for (int size : sizes) {
        QPixmap pm(size, size);
        pm.fill(Qt::transparent);
        QPainter painter(&pm);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(0xEC, 0x41, 0x41));
        const qreal radius = size * 0.24;
        painter.drawRoundedRect(QRectF(0, 0, size, size), radius, radius);
        const int glyph = qRound(size * 0.62);
        const QPixmap glyphPm = IconProvider::pixmap(QStringLiteral("clean"), glyph, Qt::white);
        painter.drawPixmap((size - glyph) / 2, (size - glyph) / 2, glyphPm);
        painter.end();
        icon.addPixmap(pm);
    }
    return icon;
}

} // namespace

int main(int argc, char *argv[])
{
    // 高分屏下使用 PassThrough 舍入，避免 125% / 150% 缩放下图标与文字发虚。
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("CloudClean"));
    QApplication::setOrganizationName(QStringLiteral("CloudClean"));
    QApplication::setApplicationDisplayName(QCoreApplication::translate("CloudClean", "云净清理"));
    QApplication::setApplicationVersion(QStringLiteral("1.2.0"));

    // 使用 Fusion 基础样式，保证 QSS 在所有 Windows 版本上表现一致。
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QFont font(QStringLiteral("Microsoft YaHei UI"));
    font.setPixelSize(13);
    QApplication::setFont(font);
    app.setStyleSheet(Theme::styleSheet());
    app.setWindowIcon(makeAppIcon());

    // 跨线程信号携带的数据类型需要先注册（后台线程 → 界面线程的排队连接）。
    qRegisterMetaType<CleanScanResult>("CleanScanResult");
    qRegisterMetaType<CleanReport>("CleanReport");
    qRegisterMetaType<RegistryScanResult>("RegistryScanResult");
    qRegisterMetaType<RegistryCleanReport>("RegistryCleanReport");
    qRegisterMetaType<HardwareInfo>("HardwareInfo");

    const AppConfig config = AppConfig::fromCommandLine(QCoreApplication::arguments());
    MainWindow window(config);
    window.show();
    return app.exec();
}
