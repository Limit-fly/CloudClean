#include "app/IconProvider.h"

#include <QGuiApplication>
#include <QHash>
#include <QPainter>
#include <QSvgRenderer>

namespace {

/// 返回 24x24 viewBox 的 SVG 路径片段（统一使用 __C__ 占位符表示描边颜色）。
const QHash<QString, QString> &svgFragments()
{
    static const QHash<QString, QString> map = {
        {QStringLiteral("settings"),
         QStringLiteral("<path d='M3 7h3m5 0h10M3 17h10m5 0h3'/><circle cx='8.5' cy='7' r='2.5'/><circle cx='15.5' cy='17' r='2.5'/>")},
        {QStringLiteral("apps"),
         QStringLiteral("<rect x='3' y='3' width='7' height='7' rx='1'/><rect x='14' y='3' width='7' height='7' rx='1'/>"
                        "<rect x='3' y='14' width='7' height='7' rx='1'/><path d='M14 17.5h7'/>")},
        {QStringLiteral("clean"),
         QStringLiteral("<path d=\"M4 7h16\"/><path d=\"M9.5 7V4.8c0-.4.4-.8.8-.8h3.4c.4 0 .8.4.8.8V7\"/>"
                        "<path d=\"M6.3 7l.9 12.2c.1.7.7 1.2 1.4 1.2h6.8c.7 0 1.3-.5 1.4-1.2L17.7 7\"/>"
                        "<path d=\"M10 11v5.5M14 11v5.5\"/>")},
        {QStringLiteral("registry"),
         QStringLiteral("<ellipse cx=\"12\" cy=\"5.5\" rx=\"7.5\" ry=\"3\"/>"
                        "<path d=\"M4.5 5.5v6.5c0 1.7 3.4 3 7.5 3s7.5-1.3 7.5-3V5.5\"/>"
                        "<path d=\"M4.5 12v6.5c0 1.7 3.4 3 7.5 3s7.5-1.3 7.5-3V12\"/>")},
        {QStringLiteral("chip"),
         QStringLiteral("<rect x=\"7\" y=\"7\" width=\"10\" height=\"10\" rx=\"2\"/>"
                        "<rect x=\"10\" y=\"10\" width=\"4\" height=\"4\" rx=\"0.8\"/>"
                        "<path d=\"M9.5 3.5V7M14.5 3.5V7M9.5 17v3.5M14.5 17v3.5M3.5 9.5H7M3.5 14.5H7M17 9.5h3.5M17 14.5h3.5\"/>")},
        {QStringLiteral("history"),
         QStringLiteral("<circle cx=\"12\" cy=\"12\" r=\"8.5\"/><path d=\"M12 7.2V12l3.2 2\"/>")},
        {QStringLiteral("info"),
         QStringLiteral("<circle cx=\"12\" cy=\"12\" r=\"8.5\"/><path d=\"M12 11v5.5\"/>"
                        "<circle cx=\"12\" cy=\"8\" r=\"0.9\" fill=\"__C__\" stroke=\"none\"/>")},
        {QStringLiteral("temp"),
         QStringLiteral("<path d=\"M3 8.5h10.5a2.8 2.8 0 1 0-2.8-2.8\"/>"
                        "<path d=\"M3 12.5h15a2.8 2.8 0 1 1-2.8 2.8\"/>"
                        "<path d=\"M3 16.5h7.5a2.3 2.3 0 1 1-2.3 2.3\"/>")},
        {QStringLiteral("user"),
         QStringLiteral("<circle cx=\"12\" cy=\"8\" r=\"3.8\"/><path d=\"M4.5 20c.6-4 3.8-6 7.5-6s6.9 2 7.5 6\"/>")},
        {QStringLiteral("log"),
         QStringLiteral("<path d=\"M6 3.5h8.5L19 8v12.5H6z\"/><path d=\"M14.5 3.5V8H19\"/>"
                        "<path d=\"M9 12h6M9 15.5h6M9 8.5h2.5\"/>")},
        {QStringLiteral("browser"),
         QStringLiteral("<circle cx=\"12\" cy=\"12\" r=\"8.5\"/><path d=\"M3.5 12h17\"/>"
                        "<path d=\"M12 3.5c2.8 2.6 2.8 14.4 0 17M12 3.5c-2.8 2.6-2.8 14.4 0 17\"/>")},
        {QStringLiteral("recycle"),
         QStringLiteral("<path d=\"M4.2 12a7.8 7.8 0 0 1 13.5-5.3L20 9\"/><path d=\"M20 4.5V9h-4.5\"/>"
                        "<path d=\"M19.8 12a7.8 7.8 0 0 1-13.5 5.3L4 15\"/><path d=\"M4 19.5V15h4.5\"/>")},
        {QStringLiteral("windows"),
         QStringLiteral("<rect x=\"3.5\" y=\"4.5\" width=\"17\" height=\"15\" rx=\"2\"/><path d=\"M12 4.5v15M3.5 10h17\"/>")},
        {QStringLiteral("search"),
         QStringLiteral("<circle cx=\"11\" cy=\"11\" r=\"6.8\"/><path d=\"M20 20l-4-4\"/>")},
        {QStringLiteral("back"), QStringLiteral("<path d=\"M14.5 5.5L8 12l6.5 6.5\"/>")},
        {QStringLiteral("forward"), QStringLiteral("<path d=\"M9.5 5.5L16 12l-6.5 6.5\"/>")},
        {QStringLiteral("chevronRight"), QStringLiteral("<path d=\"M9.5 5.5L16 12l-6.5 6.5\"/>")},
        {QStringLiteral("chevronDown"), QStringLiteral("<path d=\"M5.5 9.5L12 16l6.5-6.5\"/>")},
        {QStringLiteral("folder"),
         QStringLiteral("<path d=\"M3.5 7.5c0-1.1.9-2 2-2h4l2 2h7c1.1 0 2 .9 2 2v8c0 1.1-.9 2-2 2h-13c-1.1 0-2-.9-2-2z\"/>")},
        {QStringLiteral("file"),
         QStringLiteral("<path d=\"M6.5 3.5h7.5l4.5 4.5v12.5h-12z\"/><path d=\"M14 3.5V8h4.5\"/>")},
        {QStringLiteral("shield"),
         QStringLiteral("<path d=\"M12 3.2l8 2.8v5.8c0 4.4-3.1 7.7-8 8.9-4.9-1.2-8-4.5-8-8.9V6z\"/>"
                        "<path d=\"M8.6 12l2.3 2.3 4.5-4.6\"/>")},
        {QStringLiteral("refresh"),
         QStringLiteral("<path d=\"M19.5 11a7.5 7.5 0 1 0-2.2 6\"/><path d=\"M19.5 5v6h-6\"/>")},
        {QStringLiteral("copy"),
         QStringLiteral("<rect x=\"9\" y=\"9\" width=\"11\" height=\"11\" rx=\"2\"/>"
                        "<path d=\"M5.5 15V6.5c0-1 .8-1.8 1.8-1.8H15\"/>")},
        {"undo", "<path d='M9 5L4 10l5 5M4 10h10a6 6 0 0 1 6 6v2'/>"},
        {"redo", "<path d='M15 5l5 5-5 5m5-5H10a6 6 0 0 0-6 6v2'/>"},
        {"cut", "<circle cx='6' cy='6' r='3'/><circle cx='6' cy='18' r='3'/><path d='M8 8l12 12M8 16L20 4'/>"},
        {"paste", "<rect x='8' y='3' width='8' height='5' rx='2'/><path d='M8 5H5v16h14V5h-3M9 13h6m-6 4h4'/>"},
        {"selectAll", "<path d='M4 9V4h5m6 0h5v5m0 6v5h-5m-6 0H4v-5M8 12l3 3 5-6'/>"},
        {"download", "<path d='M12 3v12m-5-5 5 5 5-5M4 16v4h16v-4'/>"},
        {QStringLiteral("min"), QStringLiteral("<path d=\"M5 12h14\"/>")},
        {QStringLiteral("max"), QStringLiteral("<rect x=\"6\" y=\"6\" width=\"12\" height=\"12\" rx=\"1.5\"/>")},
        {QStringLiteral("close"), QStringLiteral("<path d=\"M6 6l12 12M18 6L6 18\"/>")},
        {QStringLiteral("check"), QStringLiteral("<path d=\"M5 12.6l4.6 4.4L19 7.2\"/>")},
        {QStringLiteral("disk"),
         QStringLiteral("<rect x=\"4\" y=\"5\" width=\"16\" height=\"14\" rx=\"2.5\"/><path d=\"M4 14.5h16\"/>"
                        "<circle cx=\"8\" cy=\"16.3\" r=\"0.8\" fill=\"__C__\" stroke=\"none\"/><path d=\"M13 16.3h3.5\"/>")},
        {QStringLiteral("battery"),
         QStringLiteral("<rect x=\"3\" y=\"8\" width=\"16\" height=\"8\" rx=\"2\"/><path d=\"M21 11v2\"/>"
                        "<path d=\"M6.5 11v2M10 11v2M13.5 11v2\"/>")},
        {QStringLiteral("speaker"),
         QStringLiteral("<path d=\"M4 9.5h3l4.5-3.5v12L7 14.5H4z\"/>"
                        "<path d=\"M15 9.5c1.2 1.4 1.2 3.6 0 5M17.5 7.5c2.4 2.5 2.4 6.5 0 9\"/>")},
        {QStringLiteral("monitor"),
         QStringLiteral("<rect x=\"3\" y=\"4.5\" width=\"18\" height=\"12\" rx=\"2\"/><path d=\"M8.5 20h7M12 16.5V20\"/>")},
        {QStringLiteral("board"),
         QStringLiteral("<rect x=\"6.5\" y=\"6.5\" width=\"11\" height=\"11\" rx=\"2\"/><circle cx=\"12\" cy=\"12\" r=\"2.2\"/>"
                        "<path d=\"M12 3.5v3M12 17.5v3M3.5 12h3M17.5 12h3\"/>")},
        {QStringLiteral("alert"),
         QStringLiteral("<path d=\"M12 4l9 15.5H3z\"/><path d=\"M12 10v4.2\"/>"
                        "<circle cx=\"12\" cy=\"16.8\" r=\"0.8\" fill=\"__C__\" stroke=\"none\"/>")},
        {QStringLiteral("memory"),
         QStringLiteral("<rect x=\"3.5\" y=\"7\" width=\"17\" height=\"10\" rx=\"2\"/><path d=\"M7 17v3M11 17v3M15 17v3M19 17v3\"/>"
                        "<path d=\"M7.5 10.5h9\"/>")},
        {QStringLiteral("gpu"),
         QStringLiteral("<rect x=\"3\" y=\"6\" width=\"18\" height=\"11\" rx=\"2\"/><circle cx=\"9\" cy=\"11.5\" r=\"2.2\"/>"
                        "<path d=\"M14 10h4M14 13h4M6 20h12\"/>")},
        {QStringLiteral("wifi"),
         QStringLiteral("<path d=\"M4 9.5a12 12 0 0 1 16 0\"/><path d=\"M7 13a7.5 7.5 0 0 1 10 0\"/>"
                        "<path d=\"M9.8 16.3a3.2 3.2 0 0 1 4.4 0\"/>"
                        "<circle cx=\"12\" cy=\"19\" r=\"0.9\" fill=\"__C__\" stroke=\"none\"/>")},
        {QStringLiteral("computer"),
         QStringLiteral("<rect x=\"3\" y=\"4.5\" width=\"18\" height=\"12\" rx=\"2\"/><path d=\"M8.5 20h7M12 16.5V20\"/>")},
        {QStringLiteral("clean2"),
         QStringLiteral("<path d=\"M5 19l7.5-7.5\"/><path d=\"M12.5 11.5l3-3 3 3-3 3z\"/>"
                        "<path d=\"M15.5 8.5V4M19 6l1.5-1.5M21 10h-2.5\"/>")},
    };
    return map;
}

QString svgDocument(const QString &name, const QColor &color, qreal strokeWidth = 1.8)
{
    const QString fragment = svgFragments().value(name);
    const QString c = color.name(QColor::HexRgb);
    return QStringLiteral("<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 24 24\" fill=\"none\" "
                          "stroke=\"%1\" stroke-width=\"%2\" stroke-linecap=\"round\" stroke-linejoin=\"round\">%3</svg>")
        .arg(c)
        .arg(strokeWidth)
        .arg(QString(fragment).replace(QStringLiteral("__C__"), c));
}

} // namespace

namespace IconProvider {

QPixmap pixmap(const QString &name, int size, const QColor &color)
{
    const qreal dpr = qApp ? qApp->devicePixelRatio() : 1.0;
    const QString key = QStringLiteral("%1|%2|%3|%4").arg(name).arg(size).arg(color.rgba()).arg(dpr);
    static QHash<QString, QPixmap> cache;
    const auto it = cache.constFind(key);
    if (it != cache.constEnd()) {
        return it.value();
    }

    const int pixels = qMax(1, qRound(size * dpr));
    QPixmap pm(pixels, pixels);
    pm.fill(Qt::transparent);
    QPainter painter(&pm);
    painter.setRenderHint(QPainter::Antialiasing, true);
    // 勾选 / 关闭等图标需要更粗的描边以保证小尺寸清晰度。
    const qreal stroke = (name == QStringLiteral("check") || name == QStringLiteral("close")) ? 2.2 : 1.8;
    QSvgRenderer renderer(svgDocument(name, color, stroke).toUtf8());
    renderer.render(&painter, QRectF(0, 0, pixels, pixels));
    painter.end();
    pm.setDevicePixelRatio(dpr);
    cache.insert(key, pm);
    return pm;
}

QIcon icon(const QString &name, int size, const QColor &color)
{
    QIcon ic;
    ic.addPixmap(pixmap(name, size, color), QIcon::Normal, QIcon::Off);
    // 禁用态用浅灰色重绘，避免 Qt 自动变暗导致发黑。
    ic.addPixmap(pixmap(name, size, QColor(QStringLiteral("#C6C6CA"))), QIcon::Disabled, QIcon::Off);
    return ic;
}

QIcon dualIcon(const QString &name, int size, const QColor &offColor, const QColor &onColor)
{
    QIcon ic;
    ic.addPixmap(pixmap(name, size, offColor), QIcon::Normal, QIcon::Off);
    ic.addPixmap(pixmap(name, size, onColor), QIcon::Normal, QIcon::On);
    ic.addPixmap(pixmap(name, size, onColor), QIcon::Active, QIcon::On);
    return ic;
}

} // namespace IconProvider
