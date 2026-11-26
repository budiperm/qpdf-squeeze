// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 QPDF Squeeze Contributors
// Based on qpdf (https://github.com/qpdf/qpdf)

#include "CompressionWorker.hh"

#include <utility>

namespace qpdf_squeeze
{

CompressionWorker::CompressionWorker(
    QVector<CompressionJobItem> jobs,
    CompressionOptions options,
    QObject* parent)
    : QObject(parent),
      jobs_(std::move(jobs)),
      options_(std::move(options))
{
}

void
CompressionWorker::requestCancel()
{
    cancel_flag_.store(true, std::memory_order_relaxed);
}

void
CompressionWorker::run()
{
    int const total = static_cast<int>(jobs_.size());
    int completed = 0;

    for (auto const& job: jobs_) {
        if (cancel_flag_.load(std::memory_order_relaxed)) {
            emit fileFinished(job.row, false, true, 0, 0, 0, QString());
            continue;
        }

        emit fileStarted(job.row);

        auto progress_cb = [this, row = job.row](int pct) {
            emit fileProgress(row, pct);
        };

        CompressionResult const res = PdfCompressor::compressFile(
            job.input_path.toStdString(),
            job.output_path.toStdString(),
            options_,
            progress_cb,
            &cancel_flag_);

        emit fileFinished(
            job.row,
            res.success,
            res.cancelled,
            static_cast<quint64>(res.input_bytes),
            static_cast<quint64>(res.output_bytes),
            res.images_recompressed,
            QString::fromStdString(res.error_message));

        ++completed;
        emit overallProgress(completed, total);
    }

    emit allFinished(cancel_flag_.load(std::memory_order_relaxed));
}

} // namespace qpdf_squeeze
