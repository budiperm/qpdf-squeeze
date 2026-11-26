// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 QPDF Squeeze Contributors
// Based on qpdf (https://github.com/qpdf/qpdf)

#ifndef QPDF_SQUEEZE_LAUNCH_REQUEST_HH
#define QPDF_SQUEEZE_LAUNCH_REQUEST_HH

#include "PdfCompressor.hh"

#include <QByteArray>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>

namespace qpdf_squeeze
{

struct LaunchRequest {
    QStringList files;
    bool has_mode = false;
    CompressionMode mode = CompressionMode::Downsample;
    bool has_resolution = false;
    int resolution_percent = 50;
    bool has_quality = false;
    int jpeg_quality = 70;
    bool custom_mode = false;
    bool auto_start = false;
    bool quick_mode = false;

    QByteArray toJsonLine() const
    {
        QJsonObject obj;
        QJsonArray arr;
        for (QString const& f: files) {
            arr.append(f);
        }
        obj.insert(QStringLiteral("files"), arr);
        obj.insert(QStringLiteral("has_mode"), has_mode);
        obj.insert(
            QStringLiteral("mode"),
            mode == CompressionMode::Lossless ? QStringLiteral("lossless")
                                              : QStringLiteral("downsample"));
        obj.insert(QStringLiteral("has_resolution"), has_resolution);
        obj.insert(QStringLiteral("resolution"), resolution_percent);
        obj.insert(QStringLiteral("has_quality"), has_quality);
        obj.insert(QStringLiteral("quality"), jpeg_quality);
        obj.insert(QStringLiteral("custom_mode"), custom_mode);
        obj.insert(QStringLiteral("auto_start"), auto_start);
        obj.insert(QStringLiteral("quick_mode"), quick_mode);

        QByteArray data = QJsonDocument(obj).toJson(QJsonDocument::Compact);
        data.append('\n');
        return data;
    }

    static bool fromJson(QByteArray const& bytes, LaunchRequest& out)
    {
        QJsonParseError err;
        QJsonDocument const doc = QJsonDocument::fromJson(bytes, &err);
        if (err.error != QJsonParseError::NoError || !doc.isObject()) {
            return false;
        }
        QJsonObject const obj = doc.object();
        out = LaunchRequest{};

        for (QJsonValue const& v: obj.value(QStringLiteral("files")).toArray()) {
            if (v.isString()) {
                out.files.append(v.toString());
            }
        }
        out.has_mode = obj.value(QStringLiteral("has_mode")).toBool(false);
        out.mode = (obj.value(QStringLiteral("mode")).toString() == QStringLiteral("lossless"))
            ? CompressionMode::Lossless
            : CompressionMode::Downsample;
        out.has_resolution = obj.value(QStringLiteral("has_resolution")).toBool(false);
        out.resolution_percent = obj.value(QStringLiteral("resolution")).toInt(50);
        out.has_quality = obj.value(QStringLiteral("has_quality")).toBool(false);
        out.jpeg_quality = obj.value(QStringLiteral("quality")).toInt(70);
        out.custom_mode = obj.value(QStringLiteral("custom_mode")).toBool(false);
        out.auto_start = obj.value(QStringLiteral("auto_start")).toBool(false);
        out.quick_mode = obj.value(QStringLiteral("quick_mode")).toBool(false);
        return true;
    }
};

} // namespace qpdf_squeeze

#endif // QPDF_SQUEEZE_LAUNCH_REQUEST_HH
