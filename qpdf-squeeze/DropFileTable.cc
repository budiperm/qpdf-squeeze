// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 QPDF Squeeze Contributors
// Based on qpdf (https://github.com/qpdf/qpdf)

#include "DropFileTable.hh"

#include <QDirIterator>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QHeaderView>
#include <QMimeData>
#include <QPainter>
#include <QPen>
#include <QUrl>

namespace qpdf_squeeze
{

DropFileTable::DropFileTable(QWidget* parent) : QTableWidget(parent)
{
    setAcceptDrops(true);
    setDragDropMode(QAbstractItemView::DropOnly);
    setSelectionBehavior(QAbstractItemView::SelectRows);
    setSelectionMode(QAbstractItemView::ExtendedSelection);
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setAlternatingRowColors(true);
    setShowGrid(false);
    setFrameShape(QFrame::StyledPanel);
    setContextMenuPolicy(Qt::CustomContextMenu);
    verticalHeader()->setDefaultSectionSize(32);
}

void
DropFileTable::dragEnterEvent(QDragEnterEvent* event)
{
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    } else {
        event->ignore();
    }
}

void
DropFileTable::dragMoveEvent(QDragMoveEvent* event)
{
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    } else {
        event->ignore();
    }
}

void
DropFileTable::dropEvent(QDropEvent* event)
{
    QStringList pdf_paths;
    for (QUrl const& url: event->mimeData()->urls()) {
        if (!url.isLocalFile()) {
            continue;
        }
        QString const local = url.toLocalFile();
        QFileInfo const fi(local);
        if (fi.isFile() && fi.suffix().compare(QStringLiteral("pdf"), Qt::CaseInsensitive) == 0) {
            pdf_paths.append(fi.absoluteFilePath());
        } else if (fi.isDir()) {
            QDirIterator it(
                local,
                QStringList{QStringLiteral("*.pdf"), QStringLiteral("*.PDF")},
                QDir::Files,
                QDirIterator::Subdirectories);
            while (it.hasNext()) {
                pdf_paths.append(it.next());
            }
        }
    }

    if (!pdf_paths.isEmpty()) {
        emit filesDropped(pdf_paths);
        event->acceptProposedAction();
    } else {
        event->ignore();
    }
}

void
DropFileTable::paintEvent(QPaintEvent* event)
{
    QTableWidget::paintEvent(event);

    if (rowCount() == 0) {
        QPainter painter(viewport());
        painter.setRenderHint(QPainter::Antialiasing, true);

        int const pad = qBound(6, viewport()->height() / 10, 14);
        QRect const zone = viewport()->rect().adjusted(pad, pad, -pad, -pad);
        if (zone.width() < 40 || zone.height() < 30) {
            return;
        }

        QColor border_color = palette().text().color();
        border_color.setAlpha(70);

        QPen pen(border_color, 1.5, Qt::DashLine);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(zone, 8.0, 8.0);

        QColor text_color = palette().text().color();
        text_color.setAlpha(150);
        painter.setPen(text_color);
        painter.drawText(
            zone.adjusted(8, 4, -8, -4),
            Qt::AlignCenter | Qt::TextWordWrap,
            tr("Drop PDF files or folders here\nor click \"Add PDF Files...\" below"));
    }
}

} // namespace qpdf_squeeze
