// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 QPDF Squeeze Contributors
// Based on qpdf (https://github.com/qpdf/qpdf)

#ifndef QPDF_SQUEEZE_DROP_FILE_TABLE_HH
#define QPDF_SQUEEZE_DROP_FILE_TABLE_HH

#include <QStringList>
#include <QTableWidget>

class QDragEnterEvent;
class QDragMoveEvent;
class QDropEvent;
class QPaintEvent;

namespace qpdf_squeeze
{

class DropFileTable: public QTableWidget
{
    Q_OBJECT

  public:
    explicit DropFileTable(QWidget* parent = nullptr);

  signals:
    void filesDropped(QStringList const& paths);

  protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
};

} // namespace qpdf_squeeze

#endif // QPDF_SQUEEZE_DROP_FILE_TABLE_HH
