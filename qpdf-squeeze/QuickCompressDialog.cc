// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 QPDF Squeeze Contributors
// Based on qpdf (https://github.com/qpdf/qpdf)

#include "QuickCompressDialog.hh"

#include "CompressionWorker.hh"
#include "PlatformOpen.hh"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QListWidget>
#include <QPixmap>
#include <QProgressBar>
#include <QPushButton>
#include <QStyle>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>

namespace qpdf_squeeze
{

namespace
{
constexpr int kOutputPathRole = Qt::UserRole + 1;
constexpr int kPopupWidth = 370;

QString
buildCompressedOutputPath(QString const& input_path)
{
    QFileInfo const fi(input_path);
    QString base = fi.completeBaseName();
    if (base.endsWith(QStringLiteral("_compressed"), Qt::CaseInsensitive)) {
        return fi.dir().filePath(base + QStringLiteral("_2.pdf"));
    }
    return fi.dir().filePath(base + QStringLiteral("_compressed.pdf"));
}
} // namespace

QuickCompressDialog::QuickCompressDialog(QWidget* parent)
    : QDialog(parent, Qt::Dialog | Qt::WindowTitleHint | Qt::WindowCloseButtonHint)
{
    setWindowTitle(QStringLiteral("QPDF Squeeze"));
    setWindowIcon(QIcon(QStringLiteral(":/icons/qpdf-squeeze.png")));
    setAutoFillBackground(true);
    setFixedWidth(kPopupWidth);

    setupUi();
    applyCleanStyle();
    if (layout() != nullptr) {
        layout()->activate();
    }
    setFixedSize(sizeHint());

    debounce_timer_ = new QTimer(this);
    debounce_timer_->setSingleShot(true);
    connect(debounce_timer_, &QTimer::timeout, this, &QuickCompressDialog::onDebounceTimeout);
}

QuickCompressDialog::~QuickCompressDialog()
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
QuickCompressDialog::setupUi()
{
    auto* root = new QVBoxLayout(this);
    root->setSizeConstraint(QLayout::SetFixedSize);
    root->setSpacing(10);
    root->setContentsMargins(14, 14, 14, 14);

    // Compact Header
    auto* header_row = new QHBoxLayout();
    header_row->setSpacing(10);

    auto* icon_label = new QLabel(this);
    QPixmap const pix(QStringLiteral(":/icons/qpdf-squeeze.png"));
    if (!pix.isNull()) {
        icon_label->setPixmap(
            pix.scaled(30, 30, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    }
    icon_label->setFixedSize(30, 30);
    header_row->addWidget(icon_label);

    auto* title_col = new QVBoxLayout();
    title_col->setSpacing(1);
    title_label_ = new QLabel(tr("Compressing PDF..."), this);
    title_label_->setObjectName(QStringLiteral("quickTitle"));
    subtitle_label_ = new QLabel(this);
    subtitle_label_->setObjectName(QStringLiteral("quickSubtitle"));
    title_col->addWidget(title_label_);
    title_col->addWidget(subtitle_label_);
    header_row->addLayout(title_col, 1);
    root->addLayout(header_row);

    // 1. Progress View (shown only while running)
    progress_container_ = new QWidget(this);
    progress_container_->setFixedWidth(kPopupWidth - 28);
    auto* prog_layout = new QVBoxLayout(progress_container_);
    prog_layout->setContentsMargins(0, 0, 0, 0);
    prog_layout->setSpacing(8);

    status_label_ = new QLabel(tr("Collecting files..."), progress_container_);
    status_label_->setObjectName(QStringLiteral("quickSubtitle"));
    prog_layout->addWidget(status_label_);

    auto* prog_row = new QHBoxLayout();
    prog_row->setSpacing(8);
    progress_bar_ = new QProgressBar(progress_container_);
    progress_bar_->setRange(0, 100);
    progress_bar_->setValue(0);
    progress_bar_->setTextVisible(true);

    cancel_btn_ = new QPushButton(tr("Cancel"), progress_container_);
    connect(cancel_btn_, &QPushButton::clicked, this, &QuickCompressDialog::onCancel);

    prog_row->addWidget(progress_bar_, 1);
    prog_row->addWidget(cancel_btn_);
    prog_layout->addLayout(prog_row);
    root->addWidget(progress_container_);

    // 2. Result View (shown when done: compact summary + ONLY Open File & Open Folder)
    result_container_ = new QWidget(this);
    result_container_->setFixedWidth(kPopupWidth - 28);
    result_container_->setVisible(false);
    auto* res_layout = new QVBoxLayout(result_container_);
    res_layout->setContentsMargins(0, 0, 0, 0);
    res_layout->setSpacing(10);

    summary_label_ = new QLabel(result_container_);
    summary_label_->setObjectName(QStringLiteral("summaryCard"));
    summary_label_->setTextFormat(Qt::RichText);
    summary_label_->setWordWrap(true);
    res_layout->addWidget(summary_label_);

    details_list_ = new QListWidget(result_container_);
    details_list_->setMaximumHeight(92);
    details_list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    details_list_->setVisible(false);
    connect(
        details_list_,
        &QListWidget::itemDoubleClicked,
        this,
        &QuickCompressDialog::onResultItemDoubleClicked);
    res_layout->addWidget(details_list_);

    auto* btn_row = new QHBoxLayout();
    btn_row->setSpacing(8);

    open_pdf_btn_ = new QPushButton(tr("Open File"), result_container_);
    open_pdf_btn_->setObjectName(QStringLiteral("primaryBtn"));
    open_pdf_btn_->setIcon(style()->standardIcon(QStyle::SP_FileIcon));
    open_pdf_btn_->setMinimumHeight(32);
    connect(open_pdf_btn_, &QPushButton::clicked, this, &QuickCompressDialog::onOpenPdf);

    open_folder_btn_ = new QPushButton(tr("Open Folder"), result_container_);
    open_folder_btn_->setIcon(style()->standardIcon(QStyle::SP_DirOpenIcon));
    open_folder_btn_->setMinimumHeight(32);
    connect(open_folder_btn_, &QPushButton::clicked, this, &QuickCompressDialog::onOpenFolder);

    btn_row->addWidget(open_pdf_btn_, 1);
    btn_row->addWidget(open_folder_btn_, 1);
    res_layout->addLayout(btn_row);

    root->addWidget(result_container_);
}

void
QuickCompressDialog::applyCleanStyle()
{
    setStyleSheet(QStringLiteral(
        "#quickTitle {"
        "  font-size: 11.5pt;"
        "  font-weight: 700;"
        "}"
        "#quickSubtitle {"
        "  font-size: 9pt;"
        "  color: palette(placeholder-text);"
        "}"
        "#summaryCard {"
        "  border: 1px solid rgba(128, 128, 128, 0.35);"
        "  border-radius: 7px;"
        "  padding: 8px 10px;"
        "}"
        "QListWidget {"
        "  border: 1px solid rgba(128, 128, 128, 0.3);"
        "  border-radius: 6px;"
        "  font-size: 9pt;"
        "  padding: 2px;"
        "}"
        "QListWidget::item {"
        "  padding: 2px 4px;"
        "}"
        "QPushButton {"
        "  border: 1px solid rgba(128, 128, 128, 0.35);"
        "  border-radius: 6px;"
        "  padding: 5px 10px;"
        "}"
        "QPushButton:hover:enabled {"
        "  border-color: #3B82F6;"
        "}"
        "QPushButton#primaryBtn {"
        "  background-color: #2563EB;"
        "  color: #FFFFFF;"
        "  border: 1px solid #1D4ED8;"
        "  font-weight: 600;"
        "}"
        "QPushButton#primaryBtn:hover:enabled {"
        "  background-color: #1D4ED8;"
        "}"
        "QProgressBar {"
        "  border: 1px solid rgba(128, 128, 128, 0.35);"
        "  border-radius: 5px;"
        "  text-align: center;"
        "  min-height: 18px;"
        "}"
        "QProgressBar::chunk {"
        "  background-color: #2563EB;"
        "  border-radius: 4px;"
        "}"));
}

void
QuickCompressDialog::enqueueRequest(LaunchRequest const& request)
{
    if (!options_initialized_ && request.has_mode) {
        options_.mode = request.mode;
        if (request.has_resolution) {
            options_.resolution_percent = qBound(10, request.resolution_percent, 100);
            options_.jpeg_quality = request.has_quality
                ? qBound(10, request.jpeg_quality, 95)
                : PdfCompressor::defaultQualityForResolution(options_.resolution_percent);
        }
        options_initialized_ = true;
        subtitle_label_->setText(modeDescription());
    }

    if (batch_started_) {
        return;
    }

    for (QString const& raw: request.files) {
        QFileInfo const fi(raw);
        if (fi.isFile() && fi.suffix().compare(QStringLiteral("pdf"), Qt::CaseInsensitive) == 0) {
            QString const abs = fi.absoluteFilePath();
            if (!seen_inputs_.contains(abs)) {
                seen_inputs_.insert(abs);
                input_files_.append(abs);
            }
        } else if (fi.isDir()) {
            QDirIterator it(
                fi.absoluteFilePath(),
                QStringList{QStringLiteral("*.pdf"), QStringLiteral("*.PDF")},
                QDir::Files,
                QDirIterator::Subdirectories);
            while (it.hasNext()) {
                QString const abs = QFileInfo(it.next()).absoluteFilePath();
                if (!seen_inputs_.contains(abs)) {
                    seen_inputs_.insert(abs);
                    input_files_.append(abs);
                }
            }
        }
    }

    // Short debounce coalesces sibling processes spawned by Windows Explorer multi-select.
    debounce_timer_->start(200);
}

void
QuickCompressDialog::onDebounceTimeout()
{
    if (!batch_started_) {
        startBatch();
    }
}

void
QuickCompressDialog::startBatch()
{
    batch_started_ = true;
    emit batchStarted();

    if (input_files_.isEmpty()) {
        title_label_->setText(tr("No PDF Selected"));
        progress_container_->setVisible(false);
        summary_label_->setText(tr("Please select one or more PDF files."));
        open_pdf_btn_->setVisible(false);
        open_folder_btn_->setVisible(false);
        result_container_->setVisible(true);
        adjustSize();
        return;
    }

    int const count = static_cast<int>(input_files_.size());
    title_label_->setText(
        count == 1 ? tr("Compressing PDF...") : tr("Compressing %1 PDFs...").arg(count));
    subtitle_label_->setText(modeDescription());
    progress_bar_->setRange(0, count * 100);
    progress_bar_->setValue(0);

    output_files_.clear();
    output_files_.reserve(count);

    QVector<CompressionJobItem> jobs;
    jobs.reserve(count);
    for (int i = 0; i < count; ++i) {
        QString const out_path = buildCompressedOutputPath(input_files_[i]);
        output_files_.append(out_path);
        jobs.push_back(CompressionJobItem{i, input_files_[i], out_path});
    }

    worker_thread_ = new QThread(this);
    worker_ = new CompressionWorker(std::move(jobs), options_);
    worker_->moveToThread(worker_thread_);

    connect(worker_thread_, &QThread::started, worker_, &CompressionWorker::run);
    connect(worker_, &CompressionWorker::fileStarted, this, &QuickCompressDialog::onFileStarted);
    connect(worker_, &CompressionWorker::fileProgress, this, &QuickCompressDialog::onFileProgress);
    connect(worker_, &CompressionWorker::fileFinished, this, &QuickCompressDialog::onFileFinished);
    connect(
        worker_, &CompressionWorker::overallProgress, this, &QuickCompressDialog::onOverallProgress);
    connect(worker_, &CompressionWorker::allFinished, this, &QuickCompressDialog::onAllFinished);
    connect(worker_, &CompressionWorker::allFinished, worker_thread_, &QThread::quit);
    connect(worker_thread_, &QThread::finished, worker_, &QObject::deleteLater);
    connect(worker_thread_, &QThread::finished, worker_thread_, &QObject::deleteLater);

    worker_thread_->start();
}

void
QuickCompressDialog::onCancel()
{
    if (worker_ != nullptr) {
        worker_->requestCancel();
        cancel_btn_->setEnabled(false);
        status_label_->setText(tr("Cancelling..."));
    } else {
        reject();
    }
}

void
QuickCompressDialog::onFileStarted(int row)
{
    if (row >= 0 && row < input_files_.size()) {
        QFontMetrics const fm(status_label_->font());
        QString const name =
            fm.elidedText(QFileInfo(input_files_[row]).fileName(), Qt::ElideMiddle, 290);
        status_label_->setText(
            tr("[%1/%2] %3").arg(row + 1).arg(input_files_.size()).arg(name));
    }
}

void
QuickCompressDialog::onFileProgress(int row, int percent)
{
    if (row >= 0 && row < input_files_.size()) {
        QFontMetrics const fm(status_label_->font());
        QString const name =
            fm.elidedText(QFileInfo(input_files_[row]).fileName(), Qt::ElideMiddle, 260);
        status_label_->setText(
            tr("[%1/%2] %3 (%4%)").arg(row + 1).arg(input_files_.size()).arg(name).arg(percent));
    }
    int const base = (succeeded_count_ + failed_count_) * 100;
    progress_bar_->setValue(base + percent);
}

void
QuickCompressDialog::onFileFinished(
    int row,
    bool success,
    bool cancelled,
    quint64 input_bytes,
    quint64 output_bytes,
    int,
    QString const& error_message)
{
    if (cancelled) {
        return;
    }

    QString const in_name =
        (row >= 0 && row < input_files_.size()) ? QFileInfo(input_files_[row]).fileName() : QString();
    QString const out_path =
        (row >= 0 && row < output_files_.size()) ? output_files_[row] : QString();

    if (success) {
        ++succeeded_count_;
        total_input_bytes_ += input_bytes;
        total_output_bytes_ += output_bytes;
        if (first_succeeded_output_.isEmpty()) {
            first_succeeded_output_ = out_path;
        }

        double pct = 0.0;
        if (input_bytes > 0 && output_bytes < input_bytes) {
            pct = 100.0 * static_cast<double>(input_bytes - output_bytes) /
                static_cast<double>(input_bytes);
        }

        QFontMetrics const fm(details_list_->font());
        QString const short_name =
            fm.elidedText(QFileInfo(out_path).fileName(), Qt::ElideMiddle, 165);
        auto* item = new QListWidgetItem(
            QStringLiteral("%1  •  %2 (-%3%)")
                .arg(
                    short_name,
                    formatBytes(output_bytes),
                    QString::number(pct, 'f', 1)));
        item->setData(kOutputPathRole, out_path);
        item->setToolTip(
            QStringLiteral("%1\n%2 -> %3 (-%4%)")
                .arg(
                    out_path,
                    formatBytes(input_bytes),
                    formatBytes(output_bytes),
                    QString::number(pct, 'f', 1)));
        details_list_->addItem(item);
    } else {
        ++failed_count_;
        auto* item = new QListWidgetItem(
            tr("%1 — Error: %2").arg(in_name, error_message));
        item->setForeground(QColor(0xdc, 0x26, 0x26));
        details_list_->addItem(item);
    }
}

void
QuickCompressDialog::onOverallProgress(int completed, int)
{
    progress_bar_->setValue(completed * 100);
}

void
QuickCompressDialog::onAllFinished(bool cancelled)
{
    worker_ = nullptr;
    worker_thread_ = nullptr;

    progress_container_->setVisible(false);

    if (cancelled) {
        reject();
        return;
    }

    if (succeeded_count_ == 0) {
        title_label_->setText(tr("Compression Failed"));
        summary_label_->setText(tr("Could not compress the selected PDF file(s)."));
        open_pdf_btn_->setVisible(false);
        open_folder_btn_->setVisible(false);
    } else {
        title_label_->setText(tr("Compression Complete"));

        double saved_pct = 0.0;
        if (total_input_bytes_ > 0 && total_output_bytes_ < total_input_bytes_) {
            saved_pct = 100.0 * static_cast<double>(total_input_bytes_ - total_output_bytes_) /
                static_cast<double>(total_input_bytes_);
        }

        if (succeeded_count_ == 1 && failed_count_ == 0) {
            QFont bold_font = summary_label_->font();
            bold_font.setBold(true);
            QFontMetrics const fm(bold_font);
            QString const elided = fm.elidedText(
                QFileInfo(first_succeeded_output_).fileName(), Qt::ElideMiddle, kPopupWidth - 68);
            summary_label_->setText(
                tr("<div><b>%1</b></div>"
                   "<div style=\"margin-top:3px;\">%2 &rarr; <b>%3</b> "
                   "(<span style=\"color:#16a34a; font-weight:700;\">-%4%</span>)</div>")
                    .arg(
                        elided.toHtmlEscaped(),
                        formatBytes(total_input_bytes_),
                        formatBytes(total_output_bytes_),
                        QString::number(saved_pct, 'f', 1)));
            summary_label_->setToolTip(first_succeeded_output_);
        } else {
            summary_label_->setText(
                tr("<div><b>%1 PDF(s) compressed</b>%2</div>"
                   "<div style=\"margin-top:3px;\">%3 &rarr; <b>%4</b> "
                   "(<span style=\"color:#16a34a; font-weight:700;\">-%5%</span>)</div>")
                    .arg(
                        QString::number(succeeded_count_),
                        failed_count_ > 0
                            ? tr(", <span style=\"color:#dc2626;\">%1 failed</span>")
                                  .arg(failed_count_)
                            : QString(),
                        formatBytes(total_input_bytes_),
                        formatBytes(total_output_bytes_),
                        QString::number(saved_pct, 'f', 1)));
        }

        open_pdf_btn_->setVisible(true);
        open_folder_btn_->setVisible(true);
    }

    if (input_files_.size() > 1 || failed_count_ > 0) {
        details_list_->setVisible(true);
    }

    result_container_->setVisible(true);
    if (layout() != nullptr) {
        layout()->activate();
    }
    setFixedSize(sizeHint());
    raise();
    activateWindow();
}

QString
QuickCompressDialog::selectedOrFirstOutputPath() const
{
    if (auto* item = details_list_->currentItem()) {
        QString const path = item->data(kOutputPathRole).toString();
        if (!path.isEmpty() && QFileInfo::exists(path)) {
            return path;
        }
    }
    return first_succeeded_output_;
}

void
QuickCompressDialog::onOpenPdf()
{
    openPdfInDefaultApp(selectedOrFirstOutputPath());
    open_pdf_btn_->setEnabled(false);
    open_folder_btn_->setEnabled(false);
    QTimer::singleShot(150, this, &QDialog::accept);
}

void
QuickCompressDialog::onOpenFolder()
{
    openFolderForFile(selectedOrFirstOutputPath());
    open_pdf_btn_->setEnabled(false);
    open_folder_btn_->setEnabled(false);
    QTimer::singleShot(150, this, &QDialog::accept);
}

void
QuickCompressDialog::onResultItemDoubleClicked()
{
    QString const path = selectedOrFirstOutputPath();
    if (!path.isEmpty()) {
        openPdfInDefaultApp(path);
        QTimer::singleShot(150, this, &QDialog::accept);
    }
}

void
QuickCompressDialog::openPdfInDefaultApp(QString const& file_path)
{
    openFileInDefaultApp(file_path);
}

void
QuickCompressDialog::openFolderForFile(QString const& file_path)
{
    openContainingFolder(file_path);
}

QString
QuickCompressDialog::modeDescription() const
{
    if (options_.mode == CompressionMode::Lossless) {
        return tr("Lossless (Original Resolution)");
    }
    return tr("%1% Resolution (Quality %2)")
        .arg(options_.resolution_percent)
        .arg(options_.jpeg_quality);
}

QString
QuickCompressDialog::formatBytes(quint64 bytes)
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
