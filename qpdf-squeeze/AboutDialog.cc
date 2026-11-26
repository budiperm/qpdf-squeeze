// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 QPDF Squeeze Contributors
// Based on qpdf (https://github.com/qpdf/qpdf)

#include "AboutDialog.hh"

#include <qpdf/QPDF.hh>

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPixmap>
#include <QTextBrowser>
#include <QVBoxLayout>
#include <QtGlobal>

namespace qpdf_squeeze
{

AboutDialog::AboutDialog(QWidget* parent) : QDialog(parent)
{
    setWindowTitle(tr("About QPDF Squeeze"));
    resize(540, 420);

    auto* layout = new QVBoxLayout(this);
    layout->setSpacing(12);
    layout->setContentsMargins(16, 16, 16, 16);

    auto* header_row = new QHBoxLayout();
    header_row->setSpacing(12);

    auto* icon_label = new QLabel(this);
    QPixmap const pix(QStringLiteral(":/icons/qpdf-squeeze.png"));
    if (!pix.isNull()) {
        icon_label->setPixmap(
            pix.scaled(48, 48, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    }
    header_row->addWidget(icon_label);

    auto* title = new QLabel(
        QStringLiteral(
            "<div style=\"font-size:16pt; font-weight:700;\">QPDF Squeeze</div>"
            "<div style=\"margin-top:2px;\">Cross-platform open-source PDF compressor built on "
            "<b>qpdf %1</b></div>")
            .arg(QString::fromStdString(QPDF::QPDFVersion())),
        this);
    title->setWordWrap(true);
    header_row->addWidget(title, 1);
    layout->addLayout(header_row);

    auto* browser = new QTextBrowser(this);
    browser->setOpenExternalLinks(true);
    browser->setHtml(
        QStringLiteral(
            "<h3>Open-Source Licenses &amp; Attributions</h3>"
            "<p><b>QPDF Squeeze</b> is licensed under the "
            "<a href=\"https://www.apache.org/licenses/LICENSE-2.0\">Apache License, Version "
            "2.0</a>.</p>"
            "<ul>"
            "<li><b>qpdf (%1)</b> — Copyright &copy; 2005-2021 Jay Berkenbilt, "
            "2022-2026 Jay Berkenbilt and Manfred Holger. Licensed under the Apache License 2.0 "
            "(or Artistic License 2.0). "
            "<a href=\"https://github.com/qpdf/qpdf\">github.com/qpdf/qpdf</a></li>"
            "<li><b>Qt (%2)</b> — Dynamically linked under the "
            "<a href=\"https://www.gnu.org/licenses/lgpl-3.0.html\">GNU LGPL v3</a>. "
            "Qt source code is available at <a href=\"https://www.qt.io\">qt.io</a>.</li>"
            "<li><b>libjpeg / libjpeg-turbo</b> — IJG / BSD-3-Clause license.</li>"
            "<li><b>zlib</b> — zlib license.</li>"
            "</ul>"
            "<p>See <code>LICENSE.txt</code> and <code>NOTICE.md</code> in the repository for "
            "full license texts and copyright notices.</p>")
            .arg(QString::fromStdString(QPDF::QPDFVersion()), QString::fromLatin1(qVersion())));
    layout->addWidget(browser, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::accept);
    layout->addWidget(buttons);
}

} // namespace qpdf_squeeze
