// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 QPDF Squeeze Contributors
// Based on qpdf (https://github.com/qpdf/qpdf)

#ifndef QPDF_SQUEEZE_MAIN_WINDOW_HH
#define QPDF_SQUEEZE_MAIN_WINDOW_HH

#include "LaunchRequest.hh"
#include "PdfCompressor.hh"

#include <QMainWindow>
#include <QPoint>
#include <QStringList>
#include <QVector>

class QButtonGroup;
class QCheckBox;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QRadioButton;
class QSlider;
class QSpinBox;
class QThread;
class QTimer;
class QWidget;

namespace qpdf_squeeze
{

class CompressionWorker;
class DropFileTable;

class MainWindow: public QMainWindow
{
    Q_OBJECT

  public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    void addInitialFiles(QStringList const& paths);
    void handleLaunchRequest(LaunchRequest const& request);

  private slots:
    void onAddFiles();
    void onRemoveSelected();
    void onClearFiles();
    void onFilesDropped(QStringList const& paths);
    void onBrowseOutput();
    void onModeChanged();
    void onPresetChanged();
    void onAutoOutputToggled(bool checked);
    void onStartCompression();
    void onCancelCompression();
    void onShowAbout();
    void onConfigureContextMenu();
    void onAutoStartTimeout();

    void onOpenOutputFile();
    void onOpenOutputFolder();
    void onTableDoubleClicked(int row, int column);
    void onTableContextMenu(QPoint const& pos);
    void onSelectionChanged();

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
    void addPdfFiles(QStringList const& paths);
    QString computeOutputPath(QString const& input_path, bool single_file_mode) const;
    QString activeCompletedOutputPath() const;
    QString rowOutputPath(int row) const;
    void openPdfInDefaultApp(QString const& file_path);
    void openFolderForFile(QString const& file_path);
    CompressionOptions currentOptions() const;
    void setUiBusy(bool busy);
    void updateOutputControls();
    void updateResultActionButtons();
    void updateSummaryLabel();
    static QString formatBytes(quint64 bytes);

    DropFileTable* file_table_ = nullptr;
    QPushButton* add_btn_ = nullptr;
    QPushButton* remove_btn_ = nullptr;
    QPushButton* clear_btn_ = nullptr;
    QPushButton* open_pdf_btn_ = nullptr;
    QPushButton* open_folder_btn_ = nullptr;

    QCheckBox* auto_output_check_ = nullptr;
    QLineEdit* output_path_edit_ = nullptr;
    QPushButton* output_browse_btn_ = nullptr;

    QRadioButton* mode_lossless_radio_ = nullptr;
    QRadioButton* mode_downsample_radio_ = nullptr;
    QWidget* downsample_options_widget_ = nullptr;

    QButtonGroup* preset_group_ = nullptr;
    QRadioButton* preset_75_radio_ = nullptr;
    QRadioButton* preset_50_radio_ = nullptr;
    QRadioButton* preset_25_radio_ = nullptr;
    QRadioButton* preset_custom_radio_ = nullptr;

    QWidget* custom_controls_widget_ = nullptr;
    QSlider* res_slider_ = nullptr;
    QSpinBox* res_spin_ = nullptr;
    QSlider* quality_slider_ = nullptr;
    QSpinBox* quality_spin_ = nullptr;

    QProgressBar* progress_bar_ = nullptr;
    QLabel* summary_label_ = nullptr;
    QPushButton* compress_btn_ = nullptr;
    QPushButton* cancel_btn_ = nullptr;

    QThread* worker_thread_ = nullptr;
    CompressionWorker* worker_ = nullptr;
    QTimer* auto_start_timer_ = nullptr;
    QPushButton* context_menu_btn_ = nullptr;

    QVector<LaunchRequest> pending_requests_;
    QString last_completed_output_;
    quint64 batch_input_bytes_ = 0;
    quint64 batch_output_bytes_ = 0;
    int batch_succeeded_ = 0;
    int batch_failed_ = 0;
};

} // namespace qpdf_squeeze

#endif // QPDF_SQUEEZE_MAIN_WINDOW_HH
