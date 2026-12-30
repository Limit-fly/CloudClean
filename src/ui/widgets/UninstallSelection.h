// SPDX-License-Identifier: GPL-3.0-only
#pragma once
class QTreeWidget;

// 仅用于卸载列表。第一列保留原生 CheckStateRole，整行都可切换同一项。
void setupUninstallSelection(QTreeWidget *table);
