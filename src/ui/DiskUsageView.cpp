#include "app/Theme.h"
#include <QCoreApplication>
#include "ui/DiskUsageView.h"
#include "core/Format.h"
#include <QDir>
#include <QHeaderView>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QSplitter>
#include <QToolTip>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <algorithm>
#include <functional>

struct Region {
    QString name;
    quint64 bytes;
    int folder;
    QRectF bounds;
};

// 二分矩形树图。每次沿长边按接近一半的权重划分，避免细长色条。
class FolderMap : public QWidget {
public:
    using QWidget::QWidget;
    QVector<Region> parts;
    std::function<void(int)> enter;
private:
    void arrange(int first, int last, const QRectF &box, quint64 sum)
    {
        if (last - first == 1) {
            parts[first].bounds = box;
            return;
        }
        int mid = first;
        quint64 left = 0;
        do {
            left += parts[mid++].bytes;
        } while (mid < last - 1 && left < sum / 2);
        const double ratio = double(left) / sum;
        QRectF a = box, b = box;
        if (box.width() >= box.height()) {
            a.setWidth(box.width() * ratio);
            b.setLeft(a.right());
        } else {
            a.setHeight(box.height() * ratio);
            b.setTop(a.bottom());
        }
        arrange(first, mid, a, left);
        arrange(mid, last, b, sum - left);
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        if (!Theme::dynamic()) p.fillRect(rect(), Theme::color(Theme::kBackground));
        p.setPen(Theme::color(Theme::kText));
        quint64 total = 0;
        for (const auto &r : parts) total += r.bytes;
        if (!total) {
            p.drawText(rect(), Qt::AlignCenter, QCoreApplication::translate("CloudClean", "没有可显示的文件"));
            return;
        }
        arrange(0, parts.size(), rect(), total);
        static const QColor palette[] = {"#C34250","#325792","#13786F","#875198","#B25424","#3B708E"};
        for (int i = 0; i < parts.size(); ++i) {
            const auto &r = parts[i];
            const auto box = r.bounds.adjusted(1, 1, -1, -1);
            if (box.width() < 1 || box.height() < 1) continue;
            p.fillRect(box, r.folder >= 0 ? palette[i % 6] : QColor("#596274"));
            if (box.width() < 42 || box.height() < 24) continue;
            p.setPen(Qt::white);
            auto font = this->font();
            font.setBold(true);
            p.setFont(font);
            p.drawText(box.adjusted(7,5,-7,0), Qt::AlignLeft | Qt::AlignTop,
                       p.fontMetrics().elidedText(r.name, Qt::ElideMiddle, int(box.width()) - 14));
            if (box.height() >= 49 && box.width() > 86) {
                p.setFont(this->font());
                p.drawText(box.adjusted(7,26,-7,0), Qt::AlignLeft | Qt::AlignTop, Format::bytes(r.bytes));
            }
        }
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        for (const auto &r : parts) if (r.bounds.contains(e->position())) {
            setCursor(r.folder >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
            QToolTip::showText(e->globalPosition().toPoint(), r.name.toHtmlEscaped() + " · " + Format::bytes(r.bytes), this);
            return;
        }
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() != Qt::LeftButton) return;
        for (const auto &r : parts) if (r.folder >= 0 && r.bounds.contains(e->position())) {
            enter(r.folder);
            return;
        }
    }
};

DiskUsageView::DiskUsageView(QWidget *parent) : QWidget(parent)
{
    setObjectName("usagePanel");
    Theme::set(this,"QWidget#usagePanel { background: %SURFACE%; border-radius:10px; }");
    setAttribute(Qt::WA_StyledBackground,true);
    auto *layout = new QVBoxLayout(this);
    m_path = new QLabel;
    m_path->setTextFormat(Qt::PlainText);
    m_path->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    layout->addWidget(m_path);
    auto *split = new QSplitter;
    m_tree = new QTreeWidget;
    m_tree->setObjectName("usageTree");
    m_tree->setHeaderLabels({QCoreApplication::translate("CloudClean", "目录"), QCoreApplication::translate("CloudClean", "占用"), QCoreApplication::translate("CloudClean", "文件数")});
    m_tree->setUniformRowHeights(true);
    m_tree->setColumnWidth(0, 174);
    m_tree->setColumnWidth(1, 94);
    Theme::set(m_tree,"QTreeWidget{border:1px solid #ECECEF} QTreeWidget::item{height:27px}");
    split->addWidget(m_tree);
    m_map = new FolderMap;
    m_map->setObjectName("folderMap");
    m_map->setMouseTracking(true);
    split->addWidget(m_map);
    split->setSizes({360,610});
    layout->addWidget(split, 1);
    auto *legend = new QLabel(QCoreApplication::translate("CloudClean", "面积表示逻辑大小。点击彩色目录进入下一级，灰色表示文件或合并项。左侧可返回上级。"));
    legend->setWordWrap(true);
    layout->addWidget(legend);
    connect(m_tree, &QTreeWidget::itemExpanded, this, &DiskUsageView::expand);
    connect(m_tree, &QTreeWidget::currentItemChanged, this, &DiskUsageView::select);
    m_map->enter = [this](int index) {
        auto *parent = m_tree->currentItem();
        if (!parent) return;
        parent->setExpanded(true);
        for (int i = 0; i < parent->childCount(); ++i)
            if (parent->child(i)->data(0, Qt::UserRole).toInt() == index) {
                m_tree->setCurrentItem(parent->child(i));
                return;
            }
    };
}

QTreeWidgetItem *DiskUsageView::row(int index)
{
    const auto &f = m_data.folders.at(index);
    auto *item = new QTreeWidgetItem({f.name, Format::bytes(f.bytes), Format::count(f.files)});
    item->setData(0, Qt::UserRole, index);
    if (!f.children.isEmpty()) item->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
    return item;
}

void DiskUsageView::setScan(const DiskScan &scan)
{
    m_tree->clear();
    m_data = scan;
    m_path->clear();
    m_map->parts.clear();
    m_map->update();
    if (scan.folders.isEmpty()) return;
    auto *root = row(0);
    m_tree->addTopLevelItem(root);
    root->setExpanded(true);
    m_tree->setCurrentItem(root);
}

void DiskUsageView::expand(QTreeWidgetItem *item)
{
    if (!item || item->childCount()) return;
    auto ids = m_data.folders.at(item->data(0, Qt::UserRole).toInt()).children;
    std::sort(ids.begin(), ids.end(), [this](int a, int b) {
        return m_data.folders.at(a).bytes > m_data.folders.at(b).bytes;
    });
    for (int id : ids) item->addChild(row(id));
}

void DiskUsageView::select(QTreeWidgetItem *item)
{
    if (!item) return;
    const int id = item->data(0, Qt::UserRole).toInt();
    const auto &f = m_data.folders.at(id);
    QStringList path;
    for (int i = id; i > 0; i = m_data.folders.at(i).parent) path.prepend(m_data.folders.at(i).name);
    const auto total = m_data.folders.first().bytes;
    m_path->setText(Format::bytes(f.bytes) + "  ·  " + QString::number(total ? 100.0 * f.bytes / total : 0, 'f', 1)
                    + "%   " + QDir::toNativeSeparators(QDir(m_data.root).filePath(path.join('/'))));
    m_path->setToolTip(m_path->text());
    auto &parts = m_map->parts;
    parts.clear();
    for (int child : f.children) {
        const auto &node = m_data.folders.at(child);
        if (node.bytes) parts.append({node.name, node.bytes, child, {}});
    }
    quint64 remaining = f.directBytes;
    for (const auto &file : f.samples) {
        parts.append({file.path, file.bytes, -1, {}});
        remaining -= file.bytes;
    }
    if (remaining) parts.append({QCoreApplication::translate("CloudClean", "其余文件"), remaining, -1, {}});
    std::sort(parts.begin(), parts.end(), [](const auto &a, const auto &b) { return a.bytes > b.bytes; });
    if (parts.size() > 160) {
        quint64 rest = 0;
        while (parts.size() > 159) rest += parts.takeLast().bytes;
        parts.append({QCoreApplication::translate("CloudClean", "其他项目"), rest, -1, {}});
    }
    m_map->update();
}
