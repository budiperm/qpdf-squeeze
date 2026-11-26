// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 QPDF Squeeze Contributors
// Based on qpdf (https://github.com/qpdf/qpdf)

#ifndef QPDF_SQUEEZE_COMPRESSION_WORKER_HH
#define QPDF_SQUEEZE_COMPRESSION_WORKER_HH

#include "PdfCompressor.hh"

#include <QObject>
#include <QString>
#include <QVector>

#include <atomic>

namespace qpdf_squeeze
{

struct CompressionJobItem {
    int row = 0;
    QString input_path;
    QString output_path;
};

class CompressionWorker: public QObject
{
    Q_OBJECT

  public:
    CompressionWorker(
        QVector<CompressionJobItem> jobs,
        CompressionOptions options,
        QObject* parent = nullptr);

    void requestCancel();

  public slots:
    void run();

  signals:
    void fileStarted(int row);
    void fileProgress(int row, int percent);
    void fileFinished(
        int row,
        bool success,
        bool cancelled,
        quint64 input_bytes,
        quint64 output_bytes,
        int images_recompressed,
        QString const& error_message);
    void overallProgress(int completed_files, int total_files);
    void allFinished(bool cancelled);

  private:
    QVector<CompressionJobItem> jobs_;
    CompressionOptions options_;
    std::atomic<bool> cancel_flag_{false};
};

} // namespace qpdf_squeeze

#endif // QPDF_SQUEEZE_COMPRESSION_WORKER_HH
