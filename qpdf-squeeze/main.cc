// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 QPDF Squeeze Contributors
// Based on qpdf (https://github.com/qpdf/qpdf)

#include "ContextMenuInstaller.hh"
#include "LaunchRequest.hh"
#include "MainWindow.hh"
#include "QuickCompressDialog.hh"
#include "SingleInstanceIpc.hh"

#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QIcon>

#include <iostream>

int
main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("QPDF Squeeze"));
    app.setOrganizationName(QStringLiteral("QPDF Squeeze"));
    app.setApplicationVersion(QStringLiteral("1.0.0"));
    app.setWindowIcon(QIcon(QStringLiteral(":/icons/qpdf-squeeze.png")));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("Cross-platform PDF compressor built on qpdf."));
    parser.addHelpOption();
    parser.addVersionOption();

    QCommandLineOption const mode_opt(
        QStringLiteral("mode"),
        QStringLiteral("Compression mode: lossless or downsample."),
        QStringLiteral("mode"));
    QCommandLineOption const res_opt(
        QStringLiteral("resolution"),
        QStringLiteral("Resolution scale percentage in downsample mode (10..100)."),
        QStringLiteral("percent"));
    QCommandLineOption const quality_opt(
        QStringLiteral("quality"),
        QStringLiteral("JPEG quality in downsample mode (10..95)."),
        QStringLiteral("quality"));
    QCommandLineOption const custom_opt(
        QStringLiteral("custom"),
        QStringLiteral("Open GUI with custom resolution/quality controls selected."));
    QCommandLineOption const auto_start_opt(
        QStringLiteral("auto-start"),
        QStringLiteral("Immediately start compressing passed PDF files in the full window."));
    QCommandLineOption const quick_opt(
        QStringLiteral("quick"),
        QStringLiteral("Compress directly without opening the full app and show a compact result popup."));
    QCommandLineOption const install_menu_opt(
        QStringLiteral("install-context-menu"),
        QStringLiteral("Install right-click Explorer / file manager context menu and exit."));
    QCommandLineOption const uninstall_menu_opt(
        QStringLiteral("uninstall-context-menu"),
        QStringLiteral("Uninstall right-click Explorer / file manager context menu and exit."));

    parser.addOption(mode_opt);
    parser.addOption(res_opt);
    parser.addOption(quality_opt);
    parser.addOption(custom_opt);
    parser.addOption(auto_start_opt);
    parser.addOption(quick_opt);
    parser.addOption(install_menu_opt);
    parser.addOption(uninstall_menu_opt);
    parser.addPositionalArgument(
        QStringLiteral("files"), QStringLiteral("PDF files or folders to compress."), QStringLiteral("[files...]"));

    parser.process(app);

    if (parser.isSet(install_menu_opt)) {
        QString msg;
        bool const ok = qpdf_squeeze::ContextMenuInstaller::install(&msg);
        (ok ? std::cout : std::cerr) << msg.toStdString() << '\n';
        return ok ? 0 : 1;
    }

    if (parser.isSet(uninstall_menu_opt)) {
        QString msg;
        bool const ok = qpdf_squeeze::ContextMenuInstaller::uninstall(&msg);
        (ok ? std::cout : std::cerr) << msg.toStdString() << '\n';
        return ok ? 0 : 1;
    }

    qpdf_squeeze::LaunchRequest req;
    req.files = parser.positionalArguments();

    if (parser.isSet(mode_opt)) {
        req.has_mode = true;
        QString const m = parser.value(mode_opt).trimmed().toLower();
        req.mode = (m == QStringLiteral("lossless")) ? qpdf_squeeze::CompressionMode::Lossless
                                                     : qpdf_squeeze::CompressionMode::Downsample;
    }
    if (parser.isSet(res_opt)) {
        bool ok = false;
        int const val = parser.value(res_opt).toInt(&ok);
        if (ok) {
            req.has_mode = true;
            req.mode = qpdf_squeeze::CompressionMode::Downsample;
            req.has_resolution = true;
            req.resolution_percent = val;
        }
    }
    if (parser.isSet(quality_opt)) {
        bool ok = false;
        int const val = parser.value(quality_opt).toInt(&ok);
        if (ok) {
            req.has_quality = true;
            req.jpeg_quality = val;
        }
    }
    if (parser.isSet(custom_opt)) {
        req.has_mode = true;
        req.mode = qpdf_squeeze::CompressionMode::Downsample;
        req.custom_mode = true;
    }
    req.auto_start = parser.isSet(auto_start_opt);
    req.quick_mode = parser.isSet(quick_opt);

    if (req.quick_mode) {
        // Coalesce multi-file right-clicks on a dedicated quick IPC channel without touching
        // any open full app window.
        if (qpdf_squeeze::SingleInstanceIpc::tryForwardToExisting(req, true)) {
            return 0;
        }

        qpdf_squeeze::SingleInstanceIpc quick_ipc;
        quick_ipc.startListening(true);

        qpdf_squeeze::QuickCompressDialog dlg;
        QObject::connect(
            &quick_ipc,
            &qpdf_squeeze::SingleInstanceIpc::requestReceived,
            &dlg,
            &qpdf_squeeze::QuickCompressDialog::enqueueRequest);
        QObject::connect(
            &dlg,
            &qpdf_squeeze::QuickCompressDialog::batchStarted,
            &quick_ipc,
            &qpdf_squeeze::SingleInstanceIpc::stopListening);

        dlg.show();
        dlg.enqueueRequest(req);
        return app.exec();
    }

    // If another QPDF Squeeze window is already running, forward the files & options to it
    // (critical for Windows Explorer multi-file right-clicks, which spawn 1 process per file).
    if (qpdf_squeeze::SingleInstanceIpc::tryForwardToExisting(req, false)) {
        return 0;
    }

    qpdf_squeeze::SingleInstanceIpc ipc;
    ipc.startListening(false);

    qpdf_squeeze::MainWindow window;
    QObject::connect(
        &ipc,
        &qpdf_squeeze::SingleInstanceIpc::requestReceived,
        &window,
        &qpdf_squeeze::MainWindow::handleLaunchRequest);

    window.show();
    if (!req.files.isEmpty() || req.has_mode) {
        window.handleLaunchRequest(req);
    }

    return app.exec();
}
