// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 QPDF Squeeze Contributors
// Based on qpdf (https://github.com/qpdf/qpdf)

#include "MainWindow.hh"

#include "AboutDialog.hh"
#include "CompressionWorker.hh"
#include "ContextMenuInstaller.hh"
#include "DropFileTable.hh"
#include "PlatformOpen.hh"

#include <QAction>
#include <QButtonGroup>
#include <QCheckBox>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPixmap>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QSet>
#include <QSlider>
#include <QSpinBox>
#include <QStatusBar>
#include <QStyle>
#include <QTableWidgetItem>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

namespace qpdf_squeeze
{

namespace
{
constexpr int kColFile = 0;
constexpr int kColOrigSize = 1;
constexpr int kColNewSize = 2;
constexpr int kColSaved = 3;
constexpr int kColStatus = 4;

constexpr int kInputPathRole = Qt::UserRole + 1;
constexpr int kOutputPathRole = Qt::UserRole + 2;
} // namespace

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("QPDF Squeeze"));
    setWindowIcon(QIcon(QStringLiteral(":/icons/qpdf-squeeze.png")));
    resize(840, 620);
    setMinimumSize(640, 480);

    setupUi();
    applyCleanStyle();

    auto_start_timer_ = new QTimer(this);
    auto_start_timer_->setSingleShot(true);
    connect(auto_start_timer_, &QTimer::timeout, this, &MainWindow::onAutoStartTimeout);

    onModeChanged();
    onPresetChanged();
    updateOutputControls();
    updateResultActionButtons();
}

MainWindow::~MainWindow()
{
    if (worker_thread_ != nullptr) {
        if (worker_ != nullptr) {
            worker_->requestCancel();
        }
        worker_thread_->quit();
        worker_thread_->wait();
    }
}

void
MainWindow::addInitialFiles(QStringList const& paths)
{
    addPdfFiles(paths);
}

void
MainWindow::handleLaunchRequest(LaunchRequest const& request)
{
    // Bring existing window cleanly to the front.
    if (isMinimized()) {
        showNormal();
    } else {
        show();
    }
    raise();
    activateWindow();

    // If a compression batch is currently running, queue this request until it finishes.
    if (worker_thread_ != nullptr) {
        pending_requests_.append(request);
        summary_label_->setText(
            tr("Queued %1 additional request(s) after current compression finishes...")
                .arg(pending_requests_.size()));
        return;
    }

    // Expand any dropped/passed directories into PDF paths.
    QStringList expanded_files;
    for (QString const& raw: request.files) {
        QFileInfo const fi(raw);
        if (fi.isFile() && fi.suffix().compare(QStringLiteral("pdf"), Qt::CaseInsensitive) == 0) {
            expanded_files.append(fi.absoluteFilePath());
        } else if (fi.isDir()) {
            QDirIterator it(
                fi.absoluteFilePath(),
                QStringList{QStringLiteral("*.pdf"), QStringLiteral("*.PDF")},
                QDir::Files,
                QDirIterator::Subdirectories);
            while (it.hasNext()) {
                expanded_files.append(it.next());
            }
        }
    }

    if (request.has_mode) {
        if (request.mode == CompressionMode::Lossless) {
            mode_lossless_radio_->setChecked(true);
        } else {
            mode_downsample_radio_->setChecked(true);
            if (request.custom_mode) {
                preset_custom_radio_->setChecked(true);
                if (request.has_resolution) {
                    res_spin_->setValue(qBound(10, request.resolution_percent, 100));
                }
                if (request.has_quality) {
                    quality_spin_->setValue(qBound(10, request.jpeg_quality, 95));
                }
            } else if (request.has_resolution) {
                int const res = qBound(10, request.resolution_percent, 100);
                if (res == 75) {
                    preset_75_radio_->setChecked(true);
                } else if (res == 50) {
                    preset_50_radio_->setChecked(true);
                } else if (res == 25) {
                    preset_25_radio_->setChecked(true);
                } else {
                    preset_custom_radio_->setChecked(true);
                    res_spin_->setValue(res);
                    quality_spin_->setValue(
                        request.has_quality ? qBound(10, request.jpeg_quality, 95)
                                            : PdfCompressor::defaultQualityForResolution(res));
                }
            }
        }
        onModeChanged();
        onPresetChanged();
    }

    if (!expanded_files.isEmpty()) {
        addPdfFiles(expanded_files);
    }

    if (request.auto_start && file_table_->rowCount() > 0) {
        auto_output_check_->setChecked(true);
        // Short debounce collects all sibling processes spawned by Windows Explorer
        // when the user right-clicks multiple PDF files at once.
        summary_label_->setText(
            tr("Collecting selected PDFs (%1 ready)...").arg(file_table_->rowCount()));
        auto_start_timer_->start(350);
    }
}

void
MainWindow::onAutoStartTimeout()
{
    if (worker_thread_ == nullptr && file_table_->rowCount() > 0) {
        onStartCompression();
    }
}

void
MainWindow::setupUi()
{
    auto* central = new QWidget(this);
    auto* root = new QVBoxLayout(central);
    root->setSpacing(12);
    root->setContentsMargins(16, 14, 16, 12);

    // Header banner with app icon, title, subtitle, and About button
    auto* header_row = new QHBoxLayout();
    header_row->setSpacing(12);

    auto* logo_label = new QLabel(central);
    QPixmap const logo_pix(QStringLiteral(":/icons/qpdf-squeeze.png"));
    if (!logo_pix.isNull()) {
        logo_label->setPixmap(
            logo_pix.scaled(38, 38, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    }
    header_row->addWidget(logo_label);

    auto* title_box = new QVBoxLayout();
    title_box->setSpacing(1);
    auto* title_label = new QLabel(QStringLiteral("QPDF Squeeze"), central);
    title_label->setObjectName(QStringLiteral("appTitle"));
    auto* subtitle_label =
        new QLabel(tr("Fast lossless & resolution-aware PDF compression"), central);
    subtitle_label->setObjectName(QStringLiteral("appSubtitle"));
    title_box->addWidget(title_label);
    title_box->addWidget(subtitle_label);
    header_row->addLayout(title_box, 1);

    if (ContextMenuInstaller::isSupported()) {
        context_menu_btn_ = new QPushButton(tr("Context Menu"), central);
        context_menu_btn_->setIcon(style()->standardIcon(QStyle::SP_DesktopIcon));
        context_menu_btn_->setToolTip(
            tr("Add or remove right-click \"Compress with QPDF Squeeze\" menu in Explorer / "
               "File Manager"));
        connect(
            context_menu_btn_, &QPushButton::clicked, this, &MainWindow::onConfigureContextMenu);
        header_row->addWidget(context_menu_btn_);
    }

    auto* about_btn = new QPushButton(tr("About"), central);
    about_btn->setIcon(style()->standardIcon(QStyle::SP_MessageBoxInformation));
    about_btn->setToolTip(tr("About QPDF Squeeze & Open-Source Licenses"));
    connect(about_btn, &QPushButton::clicked, this, &MainWindow::onShowAbout);
    header_row->addWidget(about_btn);

    root->addLayout(header_row);

    // 1. Input files (batch + drag & drop)
    auto* input_group = new QGroupBox(tr("PDF Files"), central);
    input_group->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    auto* input_layout = new QVBoxLayout(input_group);
    input_layout->setContentsMargins(10, 14, 10, 10);
    input_layout->setSpacing(8);

    file_table_ = new DropFileTable(input_group);
    file_table_->setColumnCount(5);
    file_table_->setHorizontalHeaderLabels(
        {tr("File"), tr("Original"), tr("Compressed"), tr("Saved"), tr("Status")});
    file_table_->horizontalHeader()->setSectionResizeMode(kColFile, QHeaderView::Stretch);
    file_table_->horizontalHeader()->setSectionResizeMode(
        kColOrigSize, QHeaderView::ResizeToContents);
    file_table_->horizontalHeader()->setSectionResizeMode(
        kColNewSize, QHeaderView::ResizeToContents);
    file_table_->horizontalHeader()->setSectionResizeMode(kColSaved, QHeaderView::ResizeToContents);
    file_table_->horizontalHeader()->setSectionResizeMode(
        kColStatus, QHeaderView::ResizeToContents);
    file_table_->verticalHeader()->setVisible(false);
    file_table_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    file_table_->setMinimumHeight(105);
    connect(file_table_, &DropFileTable::filesDropped, this, &MainWindow::onFilesDropped);
    connect(
        file_table_, &QTableWidget::cellDoubleClicked, this, &MainWindow::onTableDoubleClicked);
    connect(
        file_table_,
        &QWidget::customContextMenuRequested,
        this,
        &MainWindow::onTableContextMenu);
    connect(
        file_table_, &QTableWidget::itemSelectionChanged, this, &MainWindow::onSelectionChanged);
    input_layout->addWidget(file_table_, 1);

    auto* file_btn_row = new QHBoxLayout();
    file_btn_row->setSpacing(8);

    add_btn_ = new QPushButton(tr("Add PDF Files..."), input_group);
    add_btn_->setIcon(style()->standardIcon(QStyle::SP_FileDialogNewFolder));
    remove_btn_ = new QPushButton(tr("Remove"), input_group);
    remove_btn_->setIcon(style()->standardIcon(QStyle::SP_DialogDiscardButton));
    clear_btn_ = new QPushButton(tr("Clear All"), input_group);
    clear_btn_->setIcon(style()->standardIcon(QStyle::SP_TrashIcon));

    open_pdf_btn_ = new QPushButton(tr("Open PDF"), input_group);
    open_pdf_btn_->setIcon(style()->standardIcon(QStyle::SP_FileIcon));
    open_pdf_btn_->setToolTip(tr("Open compressed PDF in your default PDF viewer"));

    open_folder_btn_ = new QPushButton(tr("Open Folder"), input_group);
    open_folder_btn_->setIcon(style()->standardIcon(QStyle::SP_DirOpenIcon));
    open_folder_btn_->setToolTip(tr("Open the folder containing the compressed PDF"));

    connect(add_btn_, &QPushButton::clicked, this, &MainWindow::onAddFiles);
    connect(remove_btn_, &QPushButton::clicked, this, &MainWindow::onRemoveSelected);
    connect(clear_btn_, &QPushButton::clicked, this, &MainWindow::onClearFiles);
    connect(open_pdf_btn_, &QPushButton::clicked, this, &MainWindow::onOpenOutputFile);
    connect(open_folder_btn_, &QPushButton::clicked, this, &MainWindow::onOpenOutputFolder);

    file_btn_row->addWidget(add_btn_);
    file_btn_row->addWidget(remove_btn_);
    file_btn_row->addWidget(clear_btn_);
    file_btn_row->addStretch();
    file_btn_row->addWidget(open_pdf_btn_);
    file_btn_row->addWidget(open_folder_btn_);
    input_layout->addLayout(file_btn_row, 0);

    root->addWidget(input_group, 1);

    // 2. Output options
    auto* output_group = new QGroupBox(tr("Output"), central);
    output_group->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Maximum);
    auto* output_layout = new QVBoxLayout(output_group);
    output_layout->setContentsMargins(10, 14, 10, 10);
    output_layout->setSpacing(8);

    auto_output_check_ = new QCheckBox(
        tr("Save automatically in the same folder with \"_compressed\" suffix"), output_group);
    auto_output_check_->setChecked(true);
    connect(auto_output_check_, &QCheckBox::toggled, this, &MainWindow::onAutoOutputToggled);
    output_layout->addWidget(auto_output_check_);

    auto* output_path_row = new QHBoxLayout();
    output_path_row->setSpacing(8);
    output_path_edit_ = new QLineEdit(output_group);
    output_path_edit_->setPlaceholderText(tr("Choose output file or folder..."));
    output_browse_btn_ = new QPushButton(tr("Browse..."), output_group);
    output_browse_btn_->setIcon(style()->standardIcon(QStyle::SP_DirIcon));
    connect(output_browse_btn_, &QPushButton::clicked, this, &MainWindow::onBrowseOutput);
    output_path_row->addWidget(output_path_edit_, 1);
    output_path_row->addWidget(output_browse_btn_);
    output_layout->addLayout(output_path_row);

    root->addWidget(output_group, 0);

    // 3. Compression options
    auto* comp_group = new QGroupBox(tr("Compression Options"), central);
    comp_group->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Maximum);
    auto* comp_layout = new QVBoxLayout(comp_group);
    comp_layout->setContentsMargins(10, 14, 10, 10);
    comp_layout->setSpacing(8);

    auto* mode_row = new QHBoxLayout();
    mode_row->setSpacing(16);
    mode_lossless_radio_ =
        new QRadioButton(tr("Lossless (keep original image resolution)"), comp_group);
    mode_downsample_radio_ =
        new QRadioButton(tr("Reduce Resolution (smaller file size)"), comp_group);
    mode_downsample_radio_->setChecked(true);
    connect(mode_lossless_radio_, &QRadioButton::toggled, this, &MainWindow::onModeChanged);
    connect(mode_downsample_radio_, &QRadioButton::toggled, this, &MainWindow::onModeChanged);
    mode_row->addWidget(mode_lossless_radio_);
    mode_row->addWidget(mode_downsample_radio_);
    mode_row->addStretch();
    comp_layout->addLayout(mode_row);

    downsample_options_widget_ = new QWidget(comp_group);
    auto* ds_layout = new QVBoxLayout(downsample_options_widget_);
    ds_layout->setContentsMargins(20, 2, 0, 0);
    ds_layout->setSpacing(6);

    auto* preset_row = new QHBoxLayout();
    preset_row->setSpacing(14);
    preset_row->addWidget(new QLabel(tr("Resolution:"), downsample_options_widget_));
    preset_group_ = new QButtonGroup(this);
    preset_75_radio_ = new QRadioButton(tr("75% (High)"), downsample_options_widget_);
    preset_50_radio_ = new QRadioButton(tr("50% (Balanced)"), downsample_options_widget_);
    preset_25_radio_ = new QRadioButton(tr("25% (Smallest)"), downsample_options_widget_);
    preset_custom_radio_ = new QRadioButton(tr("Custom"), downsample_options_widget_);
    preset_50_radio_->setChecked(true);

    preset_group_->addButton(preset_75_radio_, 75);
    preset_group_->addButton(preset_50_radio_, 50);
    preset_group_->addButton(preset_25_radio_, 25);
    preset_group_->addButton(preset_custom_radio_, 0);
    connect(preset_group_, &QButtonGroup::idClicked, this, [this](int) { onPresetChanged(); });

    preset_row->addWidget(preset_75_radio_);
    preset_row->addWidget(preset_50_radio_);
    preset_row->addWidget(preset_25_radio_);
    preset_row->addWidget(preset_custom_radio_);
    preset_row->addStretch();
    ds_layout->addLayout(preset_row);

    custom_controls_widget_ = new QWidget(downsample_options_widget_);
    auto* custom_form = new QFormLayout(custom_controls_widget_);
    custom_form->setContentsMargins(0, 4, 0, 0);
    custom_form->setSpacing(6);

    auto* res_row = new QHBoxLayout();
    res_slider_ = new QSlider(Qt::Horizontal, custom_controls_widget_);
    res_slider_->setRange(10, 100);
    res_slider_->setValue(50);
    res_spin_ = new QSpinBox(custom_controls_widget_);
    res_spin_->setRange(10, 100);
    res_spin_->setSuffix(QStringLiteral("%"));
    res_spin_->setValue(50);
    connect(res_slider_, &QSlider::valueChanged, res_spin_, &QSpinBox::setValue);
    connect(res_spin_, &QSpinBox::valueChanged, res_slider_, &QSlider::setValue);
    res_row->addWidget(res_slider_, 1);
    res_row->addWidget(res_spin_);
    custom_form->addRow(tr("Scale Resolution:"), res_row);

    auto* qual_row = new QHBoxLayout();
    quality_slider_ = new QSlider(Qt::Horizontal, custom_controls_widget_);
    quality_slider_->setRange(10, 95);
    quality_slider_->setValue(70);
    quality_spin_ = new QSpinBox(custom_controls_widget_);
    quality_spin_->setRange(10, 95);
    quality_spin_->setValue(70);
    connect(quality_slider_, &QSlider::valueChanged, quality_spin_, &QSpinBox::setValue);
    connect(quality_spin_, &QSpinBox::valueChanged, quality_slider_, &QSlider::setValue);
    qual_row->addWidget(quality_slider_, 1);
    qual_row->addWidget(quality_spin_);
    custom_form->addRow(tr("JPEG Quality:"), qual_row);

    ds_layout->addWidget(custom_controls_widget_);
    comp_layout->addWidget(downsample_options_widget_);

    root->addWidget(comp_group);

    // 4. Action bar & progress
    auto* bottom_row = new QHBoxLayout();
    bottom_row->setSpacing(10);

    progress_bar_ = new QProgressBar(central);
    progress_bar_->setRange(0, 100);
    progress_bar_->setValue(0);
    progress_bar_->setTextVisible(true);

    compress_btn_ = new QPushButton(tr("Compress PDF"), central);
    compress_btn_->setObjectName(QStringLiteral("primaryBtn"));
    compress_btn_->setMinimumHeight(36);
    compress_btn_->setMinimumWidth(148);
    connect(compress_btn_, &QPushButton::clicked, this, &MainWindow::onStartCompression);

    cancel_btn_ = new QPushButton(tr("Cancel"), central);
    cancel_btn_->setMinimumHeight(36);
    cancel_btn_->setEnabled(false);
    connect(cancel_btn_, &QPushButton::clicked, this, &MainWindow::onCancelCompression);

    bottom_row->addWidget(progress_bar_, 1);
    bottom_row->addWidget(cancel_btn_);
    bottom_row->addWidget(compress_btn_);
    root->addLayout(bottom_row);

    summary_label_ = new QLabel(tr("Ready. Add or drop PDF files to begin."), central);
    summary_label_->setContentsMargins(6, 0, 6, 0);
    statusBar()->addPermanentWidget(summary_label_, 1);

    setCentralWidget(central);
}

void
MainWindow::applyCleanStyle()
{
    setStyleSheet(QStringLiteral(
        "#appTitle {"
        "  font-size: 15pt;"
        "  font-weight: 700;"
        "}"
        "#appSubtitle {"
        "  font-size: 9.5pt;"
        "  color: palette(placeholder-text);"
        "}"
        "QGroupBox {"
        "  font-weight: 600;"
        "  border: 1px solid rgba(128, 128, 128, 0.35);"
        "  border-radius: 8px;"
        "  margin-top: 10px;"
        "}"
        "QGroupBox::title {"
        "  subcontrol-origin: margin;"
        "  subcontrol-position: top left;"
        "  left: 12px;"
        "  padding: 0 6px;"
        "}"
        "QTableWidget {"
        "  border: 1px solid rgba(128, 128, 128, 0.3);"
        "  border-radius: 6px;"
        "  outline: 0;"
        "}"
        "QHeaderView::section {"
        "  padding: 6px 8px;"
        "  border: none;"
        "  border-bottom: 1px solid rgba(128, 128, 128, 0.3);"
        "  font-weight: 600;"
        "}"
        "QLineEdit {"
        "  border: 1px solid rgba(128, 128, 128, 0.35);"
        "  border-radius: 6px;"
        "  padding: 5px 8px;"
        "}"
        "QLineEdit:focus {"
        "  border-color: #2563EB;"
        "}"
        "QPushButton {"
        "  border: 1px solid rgba(128, 128, 128, 0.35);"
        "  border-radius: 6px;"
        "  padding: 5px 12px;"
        "}"
        "QPushButton:hover:enabled {"
        "  border-color: #3B82F6;"
        "}"
        "QPushButton#primaryBtn {"
        "  background-color: #2563EB;"
        "  color: #FFFFFF;"
        "  border: 1px solid #1D4ED8;"
        "  font-weight: 600;"
        "  padding: 6px 16px;"
        "}"
        "QPushButton#primaryBtn:hover:enabled {"
        "  background-color: #1D4ED8;"
        "}"
        "QPushButton#primaryBtn:pressed:enabled {"
        "  background-color: #1E40AF;"
        "}"
        "QPushButton#primaryBtn:disabled {"
        "  background-color: rgba(128, 128, 128, 0.3);"
        "  border-color: rgba(128, 128, 128, 0.3);"
        "  color: palette(disabled-text);"
        "}"
        "QProgressBar {"
        "  border: 1px solid rgba(128, 128, 128, 0.35);"
        "  border-radius: 6px;"
        "  text-align: center;"
        "  min-height: 22px;"
        "}"
        "QProgressBar::chunk {"
        "  background-color: #2563EB;"
        "  border-radius: 5px;"
        "}"));
}

void
MainWindow::addPdfFiles(QStringList const& paths)
{
    QSet<QString> existing;
    for (int r = 0; r < file_table_->rowCount(); ++r) {
        if (auto* item = file_table_->item(r, kColFile)) {
            existing.insert(item->data(kInputPathRole).toString());
        }
    }

    for (QString const& raw_path: paths) {
        QFileInfo const fi(raw_path);
        if (!fi.exists() || !fi.isFile()) {
            continue;
        }
        QString const abs_path = fi.absoluteFilePath();
        if (existing.contains(abs_path)) {
            continue;
        }
        existing.insert(abs_path);

        int const row = file_table_->rowCount();
        file_table_->insertRow(row);

        auto* file_item = new QTableWidgetItem(fi.fileName());
        file_item->setToolTip(abs_path);
        file_item->setData(kInputPathRole, abs_path);

        auto* orig_item = new QTableWidgetItem(formatBytes(static_cast<quint64>(fi.size())));
        orig_item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);

        auto* new_item = new QTableWidgetItem(QStringLiteral("—"));
        new_item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);

        auto* saved_item = new QTableWidgetItem(QStringLiteral("—"));
        saved_item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);

        auto* status_item = new QTableWidgetItem(tr("Ready"));

        file_table_->setItem(row, kColFile, file_item);
        file_table_->setItem(row, kColOrigSize, orig_item);
        file_table_->setItem(row, kColNewSize, new_item);
        file_table_->setItem(row, kColSaved, saved_item);
        file_table_->setItem(row, kColStatus, status_item);
    }

    updateOutputControls();
    updateResultActionButtons();
    updateSummaryLabel();
}

void
MainWindow::onAddFiles()
{
    QStringList const files = QFileDialog::getOpenFileNames(
        this, tr("Select PDF Files"), QString(), tr("PDF Files (*.pdf *.PDF);;All Files (*)"));
    if (!files.isEmpty()) {
        addPdfFiles(files);
    }
}

void
MainWindow::onRemoveSelected()
{
    auto const selected = file_table_->selectionModel()->selectedRows();
    QList<int> rows;
    rows.reserve(selected.size());
    for (auto const& idx: selected) {
        rows.append(idx.row());
    }
    std::sort(rows.begin(), rows.end(), std::greater<int>());
    for (int row: rows) {
        file_table_->removeRow(row);
    }
    updateOutputControls();
    updateResultActionButtons();
    updateSummaryLabel();
}

void
MainWindow::onClearFiles()
{
    file_table_->setRowCount(0);
    last_completed_output_.clear();
    progress_bar_->setValue(0);
    updateOutputControls();
    updateResultActionButtons();
    updateSummaryLabel();
}

void
MainWindow::onFilesDropped(QStringList const& paths)
{
    if (worker_thread_ != nullptr) {
        return;
    }
    addPdfFiles(paths);
}

void
MainWindow::onBrowseOutput()
{
    bool const single_file = (file_table_->rowCount() <= 1);
    if (single_file) {
        QString suggested;
        if (file_table_->rowCount() == 1) {
            QString const in_path =
                file_table_->item(0, kColFile)->data(kInputPathRole).toString();
            QFileInfo const fi(in_path);
            suggested = fi.dir().filePath(fi.completeBaseName() + QStringLiteral("_compressed.pdf"));
        }
        QString const out = QFileDialog::getSaveFileName(
            this, tr("Save Compressed PDF As"), suggested, tr("PDF Files (*.pdf)"));
        if (!out.isEmpty()) {
            output_path_edit_->setText(out);
        }
    } else {
        QString const dir = QFileDialog::getExistingDirectory(this, tr("Select Output Folder"));
        if (!dir.isEmpty()) {
            output_path_edit_->setText(dir);
        }
    }
}

void
MainWindow::onAutoOutputToggled(bool)
{
    updateOutputControls();
}

void
MainWindow::updateOutputControls()
{
    bool const auto_out = auto_output_check_->isChecked();
    output_path_edit_->setEnabled(!auto_out);
    output_browse_btn_->setEnabled(!auto_out);
    if (file_table_->rowCount() <= 1) {
        output_path_edit_->setPlaceholderText(tr("Choose output PDF file..."));
    } else {
        output_path_edit_->setPlaceholderText(tr("Choose output folder for batch files..."));
    }
}

void
MainWindow::onModeChanged()
{
    bool const is_downsample = mode_downsample_radio_->isChecked();
    downsample_options_widget_->setEnabled(is_downsample);
}

void
MainWindow::onPresetChanged()
{
    bool const is_custom = preset_custom_radio_->isChecked();
    custom_controls_widget_->setVisible(is_custom);

    int const preset_val = preset_group_->checkedId();
    if (preset_val > 0) {
        res_spin_->setValue(preset_val);
        quality_spin_->setValue(PdfCompressor::defaultQualityForResolution(preset_val));
    }
}

QString
MainWindow::computeOutputPath(QString const& input_path, bool single_file_mode) const
{
    QFileInfo const fi(input_path);
    QString const compressed_name = fi.completeBaseName() + QStringLiteral("_compressed.pdf");

    if (auto_output_check_->isChecked()) {
        return fi.dir().filePath(compressed_name);
    }

    QString const custom = output_path_edit_->text().trimmed();
    if (single_file_mode) {
        if (custom.endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive)) {
            return custom;
        }
        return custom + QStringLiteral(".pdf");
    }

    QDir const out_dir(custom);
    return out_dir.filePath(compressed_name);
}

QString
MainWindow::rowOutputPath(int row) const
{
    if (row < 0 || row >= file_table_->rowCount()) {
        return {};
    }
    if (auto* item = file_table_->item(row, kColFile)) {
        return item->data(kOutputPathRole).toString();
    }
    return {};
}

QString
MainWindow::activeCompletedOutputPath() const
{
    auto const selected = file_table_->selectionModel()->selectedRows();
    for (auto const& idx: selected) {
        QString const out = rowOutputPath(idx.row());
        if (!out.isEmpty() && QFileInfo::exists(out)) {
            return out;
        }
    }
    if (!last_completed_output_.isEmpty() && QFileInfo::exists(last_completed_output_)) {
        return last_completed_output_;
    }
    for (int r = file_table_->rowCount() - 1; r >= 0; --r) {
        QString const out = rowOutputPath(r);
        if (!out.isEmpty() && QFileInfo::exists(out)) {
            return out;
        }
    }
    return {};
}

void
MainWindow::updateResultActionButtons()
{
    bool const busy = (worker_thread_ != nullptr);
    bool const has_output = !activeCompletedOutputPath().isEmpty();
    open_pdf_btn_->setEnabled(!busy && has_output);
    open_folder_btn_->setEnabled(!busy && has_output);
}

void
MainWindow::openPdfInDefaultApp(QString const& file_path)
{
    if (file_path.isEmpty() || !QFileInfo::exists(file_path)) {
        QMessageBox::warning(
            this, tr("File Not Found"), tr("The compressed PDF file could not be found."));
        return;
    }
    if (!openFileInDefaultApp(file_path)) {
        QMessageBox::warning(
            this,
            tr("Unable to Open File"),
            tr("Could not open \"%1\" in the default PDF application.").arg(file_path));
    }
}

void
MainWindow::openFolderForFile(QString const& file_path)
{
    if (file_path.isEmpty()) {
        return;
    }
    QFileInfo const fi(file_path);
    QString const dir_path = fi.absolutePath();
    if (!QFileInfo::exists(dir_path)) {
        QMessageBox::warning(
            this, tr("Folder Not Found"), tr("The output folder could not be found."));
        return;
    }
    if (!openContainingFolder(file_path)) {
        QMessageBox::warning(
            this,
            tr("Unable to Open Folder"),
            tr("Could not open folder \"%1\".").arg(dir_path));
    }
}

void
MainWindow::onOpenOutputFile()
{
    openPdfInDefaultApp(activeCompletedOutputPath());
}

void
MainWindow::onOpenOutputFolder()
{
    openFolderForFile(activeCompletedOutputPath());
}

void
MainWindow::onTableDoubleClicked(int row, int)
{
    QString const out = rowOutputPath(row);
    if (!out.isEmpty() && QFileInfo::exists(out)) {
        openPdfInDefaultApp(out);
    }
}

void
MainWindow::onTableContextMenu(QPoint const& pos)
{
    QTableWidgetItem* clicked = file_table_->itemAt(pos);
    if (clicked == nullptr) {
        return;
    }
    int const row = clicked->row();
    QString const out = rowOutputPath(row);
    bool const has_output = !out.isEmpty() && QFileInfo::exists(out);

    QMenu menu(this);
    QAction* open_pdf_action = menu.addAction(
        style()->standardIcon(QStyle::SP_FileIcon), tr("Open Compressed PDF"));
    open_pdf_action->setEnabled(has_output);
    connect(open_pdf_action, &QAction::triggered, this, [this, out]() {
        openPdfInDefaultApp(out);
    });

    QAction* open_dir_action = menu.addAction(
        style()->standardIcon(QStyle::SP_DirOpenIcon), tr("Open Output Folder"));
    open_dir_action->setEnabled(has_output);
    connect(open_dir_action, &QAction::triggered, this, [this, out]() {
        openFolderForFile(out);
    });

    menu.addSeparator();

    QAction* remove_action = menu.addAction(
        style()->standardIcon(QStyle::SP_DialogDiscardButton), tr("Remove from List"));
    remove_action->setEnabled(worker_thread_ == nullptr);
    connect(remove_action, &QAction::triggered, this, &MainWindow::onRemoveSelected);

    menu.exec(file_table_->viewport()->mapToGlobal(pos));
}

void
MainWindow::onSelectionChanged()
{
    updateResultActionButtons();
}

CompressionOptions
MainWindow::currentOptions() const
{
    CompressionOptions opts;
    if (mode_lossless_radio_->isChecked()) {
        opts.mode = CompressionMode::Lossless;
    } else {
        opts.mode = CompressionMode::Downsample;
        int const preset_val = preset_group_->checkedId();
        if (preset_val > 0) {
            opts.resolution_percent = preset_val;
            opts.jpeg_quality = PdfCompressor::defaultQualityForResolution(preset_val);
        } else {
            opts.resolution_percent = res_spin_->value();
            opts.jpeg_quality = quality_spin_->value();
        }
    }
    return opts;
}

void
MainWindow::onStartCompression()
{
    int const count = file_table_->rowCount();
    if (count == 0) {
        QMessageBox::information(
            this, tr("No Files"), tr("Please add at least one PDF file first."));
        return;
    }

    if (!auto_output_check_->isChecked() && output_path_edit_->text().trimmed().isEmpty()) {
        QMessageBox::warning(
            this,
            tr("Output Path Required"),
            tr("Please choose an output path, or enable automatic \"_compressed\" naming."));
        return;
    }

    bool const single_file = (count == 1);
    QVector<CompressionJobItem> jobs;
    jobs.reserve(count);

    for (int r = 0; r < count; ++r) {
        auto* file_item = file_table_->item(r, kColFile);
        QString const in_path = file_item->data(kInputPathRole).toString();
        QString const out_path = computeOutputPath(in_path, single_file);
        file_item->setData(kOutputPathRole, out_path);
        jobs.push_back(CompressionJobItem{r, in_path, out_path});

        file_table_->item(r, kColNewSize)->setText(QStringLiteral("—"));
        file_table_->item(r, kColSaved)->setText(QStringLiteral("—"));
        file_table_->item(r, kColSaved)->setData(Qt::ForegroundRole, QVariant());
        file_table_->item(r, kColStatus)->setText(tr("Queued"));
        file_table_->item(r, kColStatus)->setData(Qt::ForegroundRole, QVariant());
    }

    last_completed_output_.clear();
    batch_input_bytes_ = 0;
    batch_output_bytes_ = 0;
    batch_succeeded_ = 0;
    batch_failed_ = 0;

    progress_bar_->setRange(0, count * 100);
    progress_bar_->setValue(0);
    setUiBusy(true);
    summary_label_->setText(tr("Compressing %1 file(s)...").arg(count));

    worker_thread_ = new QThread(this);
    worker_ = new CompressionWorker(std::move(jobs), currentOptions());
    worker_->moveToThread(worker_thread_);

    connect(worker_thread_, &QThread::started, worker_, &CompressionWorker::run);
    connect(worker_, &CompressionWorker::fileStarted, this, &MainWindow::onFileStarted);
    connect(worker_, &CompressionWorker::fileProgress, this, &MainWindow::onFileProgress);
    connect(worker_, &CompressionWorker::fileFinished, this, &MainWindow::onFileFinished);
    connect(worker_, &CompressionWorker::overallProgress, this, &MainWindow::onOverallProgress);
    connect(worker_, &CompressionWorker::allFinished, this, &MainWindow::onAllFinished);
    connect(worker_, &CompressionWorker::allFinished, worker_thread_, &QThread::quit);
    connect(worker_thread_, &QThread::finished, worker_, &QObject::deleteLater);
    connect(worker_thread_, &QThread::finished, worker_thread_, &QObject::deleteLater);

    worker_thread_->start();
}

void
MainWindow::onCancelCompression()
{
    if (worker_ != nullptr) {
        worker_->requestCancel();
        cancel_btn_->setEnabled(false);
        summary_label_->setText(tr("Cancelling..."));
    }
}

void
MainWindow::onFileStarted(int row)
{
    if (auto* item = file_table_->item(row, kColStatus)) {
        item->setText(tr("Compressing..."));
    }
}

void
MainWindow::onFileProgress(int row, int percent)
{
    if (auto* item = file_table_->item(row, kColStatus)) {
        item->setText(tr("Compressing %1%").arg(percent));
    }
    int const base = (batch_succeeded_ + batch_failed_) * 100;
    progress_bar_->setValue(base + percent);
}

void
MainWindow::onFileFinished(
    int row,
    bool success,
    bool cancelled,
    quint64 input_bytes,
    quint64 output_bytes,
    int images_recompressed,
    QString const& error_message)
{
    if (cancelled) {
        file_table_->item(row, kColFile)->setData(kOutputPathRole, QString());
        file_table_->item(row, kColStatus)->setText(tr("Cancelled"));
        return;
    }

    if (success) {
        ++batch_succeeded_;
        batch_input_bytes_ += input_bytes;
        batch_output_bytes_ += output_bytes;

        QString const out_path = rowOutputPath(row);
        last_completed_output_ = out_path;
        file_table_->item(row, kColFile)
            ->setToolTip(tr("Input: %1\nOutput: %2\n(Double-click to open compressed PDF)")
                             .arg(file_table_->item(row, kColFile)->data(kInputPathRole).toString(),
                                  out_path));

        file_table_->item(row, kColOrigSize)->setText(formatBytes(input_bytes));
        file_table_->item(row, kColNewSize)->setText(formatBytes(output_bytes));

        auto* saved_item = file_table_->item(row, kColSaved);
        if (input_bytes > 0 && output_bytes < input_bytes) {
            double const pct = 100.0 * static_cast<double>(input_bytes - output_bytes) /
                static_cast<double>(input_bytes);
            saved_item->setText(QStringLiteral("-%1%").arg(pct, 0, 'f', 1));
            saved_item->setForeground(QColor(0x16, 0xa3, 0x4a));
        } else if (input_bytes > 0 && output_bytes > input_bytes) {
            double const pct = 100.0 * static_cast<double>(output_bytes - input_bytes) /
                static_cast<double>(input_bytes);
            saved_item->setText(QStringLiteral("+%1%").arg(pct, 0, 'f', 1));
            saved_item->setForeground(QColor(0xd9, 0x77, 0x06));
        } else {
            saved_item->setText(QStringLiteral("0.0%"));
        }

        if (images_recompressed > 0) {
            file_table_->item(row, kColStatus)
                ->setText(tr("Done (%1 img)").arg(images_recompressed));
        } else {
            file_table_->item(row, kColStatus)->setText(tr("Done"));
        }
    } else {
        ++batch_failed_;
        file_table_->item(row, kColFile)->setData(kOutputPathRole, QString());
        auto* status_item = file_table_->item(row, kColStatus);
        status_item->setText(tr("Error"));
        status_item->setToolTip(error_message);
        status_item->setForeground(QColor(0xdc, 0x26, 0x26));
    }
}

void
MainWindow::onOverallProgress(int completed, int)
{
    progress_bar_->setValue(completed * 100);
}

void
MainWindow::onAllFinished(bool cancelled)
{
    worker_ = nullptr;
    worker_thread_ = nullptr;
    setUiBusy(false);
    updateResultActionButtons();

    if (cancelled) {
        summary_label_->setText(
            tr("Cancelled. %1 file(s) completed before cancellation.").arg(batch_succeeded_));
        return;
    }

    double saved_pct = 0.0;
    if (batch_input_bytes_ > 0 && batch_output_bytes_ < batch_input_bytes_) {
        saved_pct = 100.0 * static_cast<double>(batch_input_bytes_ - batch_output_bytes_) /
            static_cast<double>(batch_input_bytes_);
    }

    summary_label_->setText(
        tr("Done: %1 succeeded, %2 failed | Total: %3 -> %4 (-%5%) — Double-click a row or click Open PDF")
            .arg(batch_succeeded_)
            .arg(batch_failed_)
            .arg(formatBytes(batch_input_bytes_))
            .arg(formatBytes(batch_output_bytes_))
            .arg(saved_pct, 0, 'f', 1));

    if (!pending_requests_.isEmpty()) {
        QVector<LaunchRequest> queued = std::move(pending_requests_);
        pending_requests_.clear();
        for (auto const& req: queued) {
            handleLaunchRequest(req);
        }
    }
}

void
MainWindow::setUiBusy(bool busy)
{
    add_btn_->setEnabled(!busy);
    remove_btn_->setEnabled(!busy);
    clear_btn_->setEnabled(!busy);
    auto_output_check_->setEnabled(!busy);
    if (busy) {
        output_path_edit_->setEnabled(false);
        output_browse_btn_->setEnabled(false);
        open_pdf_btn_->setEnabled(false);
        open_folder_btn_->setEnabled(false);
    } else {
        updateOutputControls();
        updateResultActionButtons();
    }
    mode_lossless_radio_->setEnabled(!busy);
    mode_downsample_radio_->setEnabled(!busy);
    downsample_options_widget_->setEnabled(!busy && mode_downsample_radio_->isChecked());
    compress_btn_->setEnabled(!busy);
    cancel_btn_->setEnabled(busy);
}

void
MainWindow::updateSummaryLabel()
{
    int const count = file_table_->rowCount();
    if (count == 0) {
        summary_label_->setText(tr("Ready. Add or drop PDF files to begin."));
    } else {
        summary_label_->setText(tr("%1 PDF file(s) ready to compress.").arg(count));
    }
}

void
MainWindow::onShowAbout()
{
    AboutDialog dlg(this);
    dlg.exec();
}

void
MainWindow::onConfigureContextMenu()
{
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Right-Click Context Menu Integration"));
    dlg.resize(480, 320);

    auto* layout = new QVBoxLayout(&dlg);
    layout->setSpacing(12);
    layout->setContentsMargins(16, 16, 16, 16);

    auto* status_label = new QLabel(&dlg);
    status_label->setWordWrap(true);

    auto updateStatus = [status_label]() {
        bool const installed = ContextMenuInstaller::isInstalled();
        status_label->setText(
            installed ? tr("<b>Status:</b> <span style=\"color:#16a34a;\">Installed</span>")
                      : tr("<b>Status:</b> <span style=\"color:#d97706;\">Not installed</span>"));
    };
    updateStatus();
    layout->addWidget(status_label);

    auto* help_label = new QLabel(ContextMenuInstaller::platformHelpText(), &dlg);
    help_label->setWordWrap(true);
    layout->addWidget(help_label, 1);

    auto* btn_row = new QHBoxLayout();
    auto* install_btn = new QPushButton(tr("Install Context Menu"), &dlg);
    install_btn->setObjectName(QStringLiteral("primaryBtn"));
    auto* uninstall_btn = new QPushButton(tr("Uninstall"), &dlg);
    auto* close_btn = new QPushButton(tr("Close"), &dlg);

    auto syncButtons = [install_btn, uninstall_btn, &updateStatus]() {
        bool const installed = ContextMenuInstaller::isInstalled();
        install_btn->setText(
            installed ? tr("Reinstall / Update Context Menu") : tr("Install Context Menu"));
        uninstall_btn->setEnabled(installed);
        updateStatus();
    };
    syncButtons();

    connect(install_btn, &QPushButton::clicked, &dlg, [&dlg, &syncButtons]() {
        QString msg;
        if (ContextMenuInstaller::install(&msg)) {
            syncButtons();
            QMessageBox::information(&dlg, tr("Context Menu Installed"), msg);
        } else {
            QMessageBox::warning(&dlg, tr("Installation Failed"), msg);
        }
    });

    connect(uninstall_btn, &QPushButton::clicked, &dlg, [&dlg, &syncButtons]() {
        QString msg;
        if (ContextMenuInstaller::uninstall(&msg)) {
            syncButtons();
            QMessageBox::information(&dlg, tr("Context Menu Removed"), msg);
        } else {
            QMessageBox::warning(&dlg, tr("Uninstall Failed"), msg);
        }
    });

    connect(close_btn, &QPushButton::clicked, &dlg, &QDialog::accept);

    btn_row->addWidget(install_btn);
    btn_row->addWidget(uninstall_btn);
    btn_row->addStretch();
    btn_row->addWidget(close_btn);
    layout->addLayout(btn_row);

    dlg.exec();
}

QString
MainWindow::formatBytes(quint64 bytes)
{
    constexpr double kKiB = 1024.0;
    constexpr double kMiB = 1024.0 * 1024.0;
    constexpr double kGiB = 1024.0 * 1024.0 * 1024.0;

    if (bytes >= static_cast<quint64>(kGiB)) {
        return QStringLiteral("%1 GB").arg(static_cast<double>(bytes) / kGiB, 0, 'f', 2);
    }
    if (bytes >= static_cast<quint64>(kMiB)) {
        return QStringLiteral("%1 MB").arg(static_cast<double>(bytes) / kMiB, 0, 'f', 2);
    }
    if (bytes >= static_cast<quint64>(kKiB)) {
        return QStringLiteral("%1 KB").arg(static_cast<double>(bytes) / kKiB, 0, 'f', 1);
    }
    return QStringLiteral("%1 B").arg(bytes);
}

} // namespace qpdf_squeeze
