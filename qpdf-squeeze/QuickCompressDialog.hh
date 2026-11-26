// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 QPDF Squeeze Contributors
// Based on qpdf (https://github.com/qpdf/qpdf)

#ifndef QPDF_SQUEEZE_QUICK_COMPRESS_DIALOG_HH
#define QPDF_SQUEEZE_QUICK_COMPRESS_DIALOG_HH

#include "LaunchRequest.hh"
#include "PdfCompressor.hh"

#include <QDialog>
#include <QSet>
#include <QStringList>

class QLabel;
class QListWidget;
class QProgressBar;
class QPushButton;
class QThread;
class QTimer;
class QWidget;

namespace qpdf_squeeze
{

class CompressionWorker;

// Compact fixed-size popup used when invoked from the Explorer / File Manager
// right-click context menu (--quick): compresses in the background without opening
// the full app and shows only Open File / Open Folder actions when done.
class QuickCompressDialog: public QDialog
{
    Q_OBJECT

  public:
    explicit QuickCompressDialog(QWidget* parent = nullptr);
    ~QuickCompressDialog() override;

    void enqueueRequest(LaunchRequest const& request);

  signals:
    void batchStarted();

  private slots:
    void onDebounceTimeout();
    void onCancel();
    void onOpenPdf();
    void onOpenFolder();
    void onResultItemDoubleClicked();

    void onFileStarted(int row);
    void onFileProgress(int row, int percent);
    void onFileFinished(
        int row,
        bool success,
        bool cancelled,
        quint64 input_bytes,
        quint64 output_bytes,
        int images_recompressed,
        QString const& error_message);
    void onOverallProgress(int completed, int total);
    void onAllFinished(bool cancelled);

  private:
    void setupUi();
    void applyCleanStyle();
    void startBatch();
    QString selectedOrFirstOutputPath() const;
    void openPdfInDefaultApp(QString const& file_path);
    void openFolderForFile(QString const& file_path);
    QString modeDescription() const;
    static QString formatBytes(quint64 bytes);

    QLabel* title_label_ = nullptr;
    QLabel* subtitle_label_ = nullptr;

    QWidget* progress_container_ = nullptr;
    QLabel* status_label_ = nullptr;
    QProgressBar* progress_bar_ = nullptr;
    QPushButton* cancel_btn_ = nullptr;

    QWidget* result_container_ = nullptr;
    QLabel* summary_label_ = nullptr;
    QListWidget* details_list_ = nullptr;
    QPushButton* open_pdf_btn_ = nullptr;
    QPushButton* open_folder_btn_ = nullptr;

    QTimer* debounce_timer_ = nullptr;
    QThread* worker_thread_ = nullptr;
    CompressionWorker* worker_ = nullptr;

    CompressionOptions options_;
    bool options_initialized_ = false;
    QStringList input_files_;
    QStringList output_files_;
    QSet<QString> seen_inputs_;
    QString first_succeeded_output_;

    quint64 total_input_bytes_ = 0;
    quint64 total_output_bytes_ = 0;
    int succeeded_count_ = 0;
    int failed_count_ = 0;
    bool batch_started_ = false;
};

} // namespace qpdf_squeeze

#endif // QPDF_SQUEEZE_QUICK_COMPRESS_DIALOG_HH
