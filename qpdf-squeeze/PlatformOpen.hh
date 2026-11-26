// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 QPDF Squeeze Contributors
// Based on qpdf (https://github.com/qpdf/qpdf)

#ifndef QPDF_SQUEEZE_PLATFORM_OPEN_HH
#define QPDF_SQUEEZE_PLATFORM_OPEN_HH

#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QUrl>

namespace qpdf_squeeze
{

// Opens a file in the user's default application in a detached way that survives
// immediate dialog/process exit (crucial on Linux Wayland/XDG Portal).
inline bool
openFileInDefaultApp(QString const& file_path)
{
    QFileInfo const fi(file_path);
    if (file_path.isEmpty() || !fi.exists()) {
        return false;
    }
    QString const abs_path = fi.absoluteFilePath();

#if defined(Q_OS_LINUX)
    if (QProcess::startDetached(QStringLiteral("xdg-open"), {abs_path})) {
        return true;
    }
    if (QProcess::startDetached(QStringLiteral("gio"), {QStringLiteral("open"), abs_path})) {
        return true;
    }
#endif
    return QDesktopServices::openUrl(QUrl::fromLocalFile(abs_path));
}

// Opens the folder containing file_path (highlighting the file on Windows Explorer).
inline bool
openContainingFolder(QString const& file_path)
{
    if (file_path.isEmpty()) {
        return false;
    }
    QFileInfo const fi(file_path);
    QString const dir_path = fi.absolutePath();
    if (!QFileInfo::exists(dir_path)) {
        return false;
    }

#if defined(Q_OS_WIN)
    if (fi.exists()) {
        QStringList const args = {
            QStringLiteral("/select,"), QDir::toNativeSeparators(fi.absoluteFilePath())};
        if (QProcess::startDetached(QStringLiteral("explorer.exe"), args)) {
            return true;
        }
    }
#elif defined(Q_OS_LINUX)
    if (QProcess::startDetached(QStringLiteral("xdg-open"), {dir_path})) {
        return true;
    }
    if (QProcess::startDetached(QStringLiteral("gio"), {QStringLiteral("open"), dir_path})) {
        return true;
    }
#endif
    return QDesktopServices::openUrl(QUrl::fromLocalFile(dir_path));
}

} // namespace qpdf_squeeze

#endif // QPDF_SQUEEZE_PLATFORM_OPEN_HH
