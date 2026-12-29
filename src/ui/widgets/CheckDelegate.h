#pragma once

#include <QStyledItemDelegate>

/**
 * @brief 清理树 / 注册表树的统一行绘制委托。
 *
 * 负责绘制：展开箭头、圆角复选框（未选 / 全选 / 半选）、图标、主标题、灰色辅标题
 * （文件夹路径、描述或注册表位置）以及右侧的数值列。
 *
 * 为了完全掌控视觉样式（不受系统原生树视图分支与原生复选框外观影响），
 * 关联的 QTreeWidget 关闭了 rootIsDecorated 与缩进，层级缩进由本委托按 LevelRole 绘制。
 * 勾选与展开通过信号交给页面更新数据模型，本类不持有业务状态。
 */
class CheckDelegate : public QStyledItemDelegate {
    Q_OBJECT
public:
    enum Roles {
        CheckRole = Qt::UserRole + 1, ///< int：0 未选 / 1 全选 / 2 半选
        KindRole,                     ///< int：Kind 枚举
        LevelRole,                    ///< int：层级（0 分类 / 1 文件夹 / 2 文件）
        SecondaryRole,                ///< QString：灰色辅标题
        ExpandedRole,                 ///< bool：是否已展开（供箭头方向使用）
        AlignLeftRole                 ///< bool：右侧列是否左对齐（注册表树使用，默认右对齐）
    };
    enum Kind {
        CategoryKind = 0,        ///< 垃圾清理分类
        FolderKind = 1,          ///< 清理目标（文件夹）
        FileKind = 2,            ///< 单个垃圾文件
        RegistryCategoryKind = 3,///< 注册表分类
        RegistryEntryKind = 4    ///< 单条注册表项
    };

    explicit CheckDelegate(QObject *parent = nullptr);

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    bool editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &option,
                     const QModelIndex &index) override;

signals:
    void checkClicked(const QModelIndex &index);
    void expandClicked(const QModelIndex &index);

private:
    struct RowLayout {
        QRect arrowRect;
        QRect checkRect;
        int iconX = -1;
        int textX = 0;
        bool hasArrow = false;
    };
    RowLayout layoutRow(const QStyleOptionViewItem &option, int level, int kind, bool hasArrow,
                        bool hasIcon) const;
};
