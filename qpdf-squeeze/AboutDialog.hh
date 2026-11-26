// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 QPDF Squeeze Contributors
// Based on qpdf (https://github.com/qpdf/qpdf)

#ifndef QPDF_SQUEEZE_ABOUT_DIALOG_HH
#define QPDF_SQUEEZE_ABOUT_DIALOG_HH

#include <QDialog>

namespace qpdf_squeeze
{

class AboutDialog: public QDialog
{
    Q_OBJECT

  public:
    explicit AboutDialog(QWidget* parent = nullptr);
};

} // namespace qpdf_squeeze

#endif // QPDF_SQUEEZE_ABOUT_DIALOG_HH
