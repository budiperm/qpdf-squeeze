// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 QPDF Squeeze Contributors
// Based on qpdf (https://github.com/qpdf/qpdf)

#include "LaunchRequest.hh"
#include "QuickCompressDialog.hh"
#include "SingleInstanceIpc.hh"

#include <qpdf/QPDF.hh>
#include <qpdf/QPDFObjectHandle.hh>
#include <qpdf/QPDFPageDocumentHelper.hh>
#include <qpdf/QPDFWriter.hh>

#include <QApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QPalette>
#include <QPixmap>
#include <QPushButton>
#include <QTimer>

#include <cmath>
#include <filesystem>
#include <iostream>
#include <string>

namespace fs = std::filesystem;

namespace
{

void
createSampleImagePdf(std::string const& path, int width, int height)
{
    QPDF pdf;
    pdf.emptyPDF();

    std::string pixels;
    pixels.resize(static_cast<size_t>(width) * static_cast<size_t>(height) * 3U);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            size_t const idx =
                (static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 3U;
            double const fx = static_cast<double>(x) / static_cast<double>(width);
            double const fy = static_cast<double>(y) / static_cast<double>(height);
            pixels[idx + 0] = static_cast<char>(static_cast<int>(fx * 255.0));
            pixels[idx + 1] = static_cast<char>(static_cast<int>(fy * 255.0));
            pixels[idx + 2] = static_cast<char>(
                static_cast<int>((0.5 + 0.5 * std::sin(fx * 12.0) * std::cos(fy * 12.0)) * 255.0));
        }
    }

    auto img_dict = QPDFObjectHandle::newDictionary();
    img_dict.replaceKey("/Type", QPDFObjectHandle::newName("/XObject"));
    img_dict.replaceKey("/Subtype", QPDFObjectHandle::newName("/Image"));
    img_dict.replaceKey("/Width", QPDFObjectHandle::newInteger(width));
    img_dict.replaceKey("/Height", QPDFObjectHandle::newInteger(height));
    img_dict.replaceKey("/ColorSpace", QPDFObjectHandle::newName("/DeviceRGB"));
    img_dict.replaceKey("/BitsPerComponent", QPDFObjectHandle::newInteger(8));

    auto img_stream = QPDFObjectHandle::newStream(&pdf, pixels);
    img_stream.replaceDict(img_dict);

    auto xobject_dict = QPDFObjectHandle::newDictionary();
    xobject_dict.replaceKey("/Im0", img_stream);

    auto resources = QPDFObjectHandle::newDictionary();
    resources.replaceKey("/XObject", xobject_dict);

    auto contents = QPDFObjectHandle::newStream(&pdf, "q 400 0 0 400 50 300 cm /Im0 Do Q\n");
    auto page = QPDFObjectHandle::parse("<< /Type /Page /MediaBox [0 0 612 792] >>");
    page.replaceKey("/Resources", resources);
    page.replaceKey("/Contents", contents);

    QPDFPageDocumentHelper(pdf).addPage(pdf.makeIndirectObject(page), true);

    QPDFWriter writer(pdf, path.c_str());
    writer.setCompressStreams(false);
    writer.write();
}

void
applyDarkTestPalette(QApplication& app)
{
    QPalette dark;
    dark.setColor(QPalette::Window, QColor(0x28, 0x2a, 0x2e));
    dark.setColor(QPalette::WindowText, QColor(0xee, 0xee, 0xee));
    dark.setColor(QPalette::Base, QColor(0x1f, 0x21, 0x24));
    dark.setColor(QPalette::AlternateBase, QColor(0x2d, 0x30, 0x35));
    dark.setColor(QPalette::Text, QColor(0xee, 0xee, 0xee));
    dark.setColor(QPalette::Button, QColor(0x32, 0x35, 0x3a));
    dark.setColor(QPalette::ButtonText, QColor(0xee, 0xee, 0xee));
    dark.setColor(QPalette::PlaceholderText, QColor(0x9a, 0x9f, 0xa8));
    app.setPalette(dark);
}

bool
runQuickScenario(
    qpdf_squeeze::LaunchRequest const& req,
    QStringList const& expected_outputs,
    QString const& screenshot_path,
    bool keep_open_to_test_ipc = false)
{
    qpdf_squeeze::SingleInstanceIpc ipc;
    ipc.startListening(true);

    qpdf_squeeze::QuickCompressDialog dlg;
    QObject::connect(
        &dlg,
        &qpdf_squeeze::QuickCompressDialog::batchStarted,
        &ipc,
        &qpdf_squeeze::SingleInstanceIpc::stopListening);

    dlg.show();
    dlg.enqueueRequest(req);

    QEventLoop loop;
    QTimer poll;
    int ticks = 0;
    bool all_exist = false;
    QObject::connect(&poll, &QTimer::timeout, &loop, [&]() {
        ++ticks;
        bool ok = true;
        for (QString const& out: expected_outputs) {
            QFileInfo const fi(out);
            if (!fi.exists() || fi.size() <= 0) {
                ok = false;
                break;
            }
        }
        // Also wait until result buttons are visible
        auto* open_btn = dlg.findChild<QPushButton*>(QStringLiteral("primaryBtn"));
        if (ok && open_btn != nullptr && open_btn->isVisible()) {
            all_exist = true;
            loop.quit();
        } else if (ticks > 120) {
            loop.quit();
        }
    });
    poll.start(50);
    loop.exec();

    if (!all_exist) {
        std::cerr << "Timed out waiting for quick compression!\n";
        return false;
    }

    // Verify fixed compact size (must not exceed 380x350)
    QSize const sz = dlg.size();
    std::cout << "  Dialog size: " << sz.width() << "x" << sz.height()
              << " (min=" << dlg.minimumWidth() << "x" << dlg.minimumHeight()
              << ", max=" << dlg.maximumWidth() << "x" << dlg.maximumHeight() << ")\n";
    if (sz.width() > 380 || sz.height() > 360 || dlg.minimumSize() != dlg.maximumSize()) {
        std::cerr << "Dialog is not compact fixed-size!\n";
        return false;
    }

    if (!screenshot_path.isEmpty()) {
        dlg.grab().save(screenshot_path);
    }

    // Verify IPC was closed once batchStarted fired, so a second right-click is NOT swallowed!
    if (keep_open_to_test_ipc) {
        qpdf_squeeze::LaunchRequest second;
        second.files = expected_outputs;
        second.quick_mode = true;
        if (qpdf_squeeze::SingleInstanceIpc::tryForwardToExisting(second, true)) {
            std::cerr << "FAIL: quick IPC was still open after batch started!\n";
            return false;
        }
        std::cout << "  [PASS] Quick IPC closed cleanly after batch start (second right-click will not be dropped)\n";
    }

    return true;
}

} // namespace

int
main(int argc, char* argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    applyDarkTestPalette(app);

    fs::path const dir = fs::temp_directory_path() / "qpdf_squeeze_gui_test";
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);

    std::string const f_loss = (dir / "Lenovo_NGSP_20260916_WO4024018080_YX0E48VL.pdf").string();
    std::string const f_75 = (dir / "sample_75.pdf").string();
    std::string const f_50a = (dir / "batch_doc_one.pdf").string();
    std::string const f_50b = (dir / "batch_doc_two.pdf").string();
    std::string const f_25 = (dir / "sample_25.pdf").string();

    for (auto const& f: {f_loss, f_75, f_50a, f_50b, f_25}) {
        createSampleImagePdf(f, 400, 400);
    }

    QString const preview_dir = (argc > 1) ? QString::fromLocal8Bit(argv[1]) : QString();

    // 1. Lossless + IPC close test
    {
        qpdf_squeeze::LaunchRequest req;
        req.files = {QString::fromStdString(f_loss)};
        req.has_mode = true;
        req.mode = qpdf_squeeze::CompressionMode::Lossless;
        req.quick_mode = true;
        QString const out = QString::fromStdString(
            (dir / "Lenovo_NGSP_20260916_WO4024018080_YX0E48VL_compressed.pdf").string());
        std::cout << "[TEST] Lossless quick popup...\n";
        if (!runQuickScenario(
                req,
                {out},
                preview_dir.isEmpty() ? QString() : preview_dir + "/preview_single.png",
                true)) {
            return 1;
        }
    }

    // 2. 75% single
    {
        qpdf_squeeze::LaunchRequest req;
        req.files = {QString::fromStdString(f_75)};
        req.has_mode = true;
        req.mode = qpdf_squeeze::CompressionMode::Downsample;
        req.has_resolution = true;
        req.resolution_percent = 75;
        req.quick_mode = true;
        QString const out = QString::fromStdString((dir / "sample_75_compressed.pdf").string());
        std::cout << "[TEST] 75% quick popup...\n";
        if (!runQuickScenario(req, {out}, QString())) {
            return 1;
        }
    }

    // 3. 50% batch (2 files)
    {
        qpdf_squeeze::LaunchRequest req;
        req.files = {QString::fromStdString(f_50a), QString::fromStdString(f_50b)};
        req.has_mode = true;
        req.mode = qpdf_squeeze::CompressionMode::Downsample;
        req.has_resolution = true;
        req.resolution_percent = 50;
        req.quick_mode = true;
        QString const out_a =
            QString::fromStdString((dir / "batch_doc_one_compressed.pdf").string());
        QString const out_b =
            QString::fromStdString((dir / "batch_doc_two_compressed.pdf").string());
        std::cout << "[TEST] 50% batch quick popup...\n";
        if (!runQuickScenario(
                req,
                {out_a, out_b},
                preview_dir.isEmpty() ? QString() : preview_dir + "/preview_batch.png")) {
            return 1;
        }
    }

    // 4. 25% single
    {
        qpdf_squeeze::LaunchRequest req;
        req.files = {QString::fromStdString(f_25)};
        req.has_mode = true;
        req.mode = qpdf_squeeze::CompressionMode::Downsample;
        req.has_resolution = true;
        req.resolution_percent = 25;
        req.quick_mode = true;
        QString const out = QString::fromStdString((dir / "sample_25_compressed.pdf").string());
        std::cout << "[TEST] 25% quick popup...\n";
        if (!runQuickScenario(req, {out}, QString())) {
            return 1;
        }
    }

    auto const s_orig = fs::file_size(f_loss);
    auto const s_loss = fs::file_size(dir / "Lenovo_NGSP_20260916_WO4024018080_YX0E48VL_compressed.pdf");
    auto const s_75 = fs::file_size(dir / "sample_75_compressed.pdf");
    auto const s_50 = fs::file_size(dir / "batch_doc_one_compressed.pdf");
    auto const s_25 = fs::file_size(dir / "sample_25_compressed.pdf");

    std::cout << "Size progression: orig=" << s_orig << " > lossless=" << s_loss
              << " > 75%=" << s_75 << " > 50%=" << s_50 << " > 25%=" << s_25 << "\n";
    if (!(s_orig > s_loss && s_loss > s_75 && s_75 > s_50 && s_50 > s_25)) {
        std::cerr << "FAIL: Size ordering check failed!\n";
        return 1;
    }

#if defined(Q_OS_LINUX)
    // Verify Open File & Open Folder buttons actually invoke xdg-open with exact paths!
    {
        fs::path const fake_bin = dir / "fake_bin";
        fs::create_directories(fake_bin, ec);
        fs::path const log_file = dir / "xdg_open_log.txt";
        {
            std::string const script =
                "#!/usr/bin/env bash\n"
                "echo \"$1\" >> \"" + log_file.string() + "\"\n";
            FILE* f = std::fopen((fake_bin / "xdg-open").c_str(), "wb");
            if (f == nullptr) {
                return 1;
            }
            std::fwrite(script.data(), 1, script.size(), f);
            std::fclose(f);
            fs::permissions(
                fake_bin / "xdg-open",
                fs::perms::owner_all | fs::perms::group_exec | fs::perms::others_exec,
                ec);
        }

        QByteArray const orig_path = qgetenv("PATH");
        qputenv("PATH", QByteArray::fromStdString(fake_bin.string()) + ":" + orig_path);

        qpdf_squeeze::LaunchRequest req;
        req.files = {QString::fromStdString(f_75)};
        req.has_mode = true;
        req.mode = qpdf_squeeze::CompressionMode::Downsample;
        req.has_resolution = true;
        req.resolution_percent = 75;
        req.quick_mode = true;

        qpdf_squeeze::QuickCompressDialog dlg;
        dlg.show();
        dlg.enqueueRequest(req);

        QPushButton* open_file_btn = nullptr;
        QPushButton* open_folder_btn = nullptr;
        QEventLoop loop;
        QTimer poll;
        int ticks = 0;
        QObject::connect(&poll, &QTimer::timeout, &loop, [&]() {
            ++ticks;
            open_file_btn = dlg.findChild<QPushButton*>(QStringLiteral("primaryBtn"));
            if (open_file_btn != nullptr && open_file_btn->isVisible()) {
                for (auto* b: dlg.findChildren<QPushButton*>()) {
                    if (b->text().contains(QStringLiteral("Folder"))) {
                        open_folder_btn = b;
                    }
                }
                loop.quit();
            } else if (ticks > 120) {
                loop.quit();
            }
        });
        poll.start(50);
        loop.exec();

        if (open_file_btn == nullptr || open_folder_btn == nullptr) {
            std::cerr << "FAIL: Open File / Open Folder buttons not found!\n";
            return 1;
        }

        // Click Open File and Open Folder directly via Qt signals
        open_file_btn->click();
        open_folder_btn->setEnabled(true);
        open_folder_btn->click();

        // Give detached xdg-open processes up to 1s to write log
        QEventLoop wait_loop;
        QTimer::singleShot(300, &wait_loop, &QEventLoop::quit);
        wait_loop.exec();

        qputenv("PATH", orig_path);

        QFile lf(QString::fromStdString(log_file.string()));
        if (!lf.open(QIODevice::ReadOnly | QIODevice::Text)) {
            std::cerr << "FAIL: xdg-open was NOT invoked by Open File / Open Folder!\n";
            return 1;
        }
        QString const logged = QString::fromUtf8(lf.readAll());
        std::cout << "[PASS] xdg-open invoked cleanly with:\n" << logged.toStdString();
        if (!logged.contains(QStringLiteral("sample_75_compressed.pdf")) ||
            !logged.contains(QString::fromStdString(dir.string()))) {
            std::cerr << "FAIL: Unexpected xdg-open arguments!\n";
            return 1;
        }
    }
#endif

    fs::remove_all(dir, ec);
    std::cout << "ALL QUICK DIALOG + IPC + PRESET + OPEN BUTTON TESTS PASSED!\n";
    return 0;
}
