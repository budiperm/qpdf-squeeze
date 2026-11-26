// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 QPDF Squeeze Contributors
// Based on qpdf (https://github.com/qpdf/qpdf)

#ifndef QPDF_SQUEEZE_PDF_COMPRESSOR_HH
#define QPDF_SQUEEZE_PDF_COMPRESSOR_HH

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>

namespace qpdf_squeeze
{

enum class CompressionMode {
    Lossless,
    Downsample,
};

struct CompressionOptions {
    CompressionMode mode = CompressionMode::Downsample;

    // Resolution scale percentage in Downsample mode (10..100).
    // Presets: 75, 50, 25, or custom.
    int resolution_percent = 50;

    // JPEG quality (10..95) used when re-encoding images in Downsample mode.
    int jpeg_quality = 70;

    // Minimum image dimension (width or height) eligible for downsampling.
    int min_image_dimension = 64;

    // Optional password for encrypted input PDFs.
    std::string password;
};

struct CompressionResult {
    bool success = false;
    bool cancelled = false;
    std::string error_message;

    std::uint64_t input_bytes = 0;
    std::uint64_t output_bytes = 0;
    int images_inspected = 0;
    int images_recompressed = 0;

    double saved_percent() const
    {
        if (input_bytes == 0 || output_bytes >= input_bytes) {
            return 0.0;
        }
        return 100.0 * static_cast<double>(input_bytes - output_bytes) /
            static_cast<double>(input_bytes);
    }
};

using ProgressCallback = std::function<void(int percent)>;

class PdfCompressor
{
  public:
    static CompressionResult compressFile(
        std::string const& input_path_utf8,
        std::string const& output_path_utf8,
        CompressionOptions const& options,
        ProgressCallback const& progress_cb = nullptr,
        std::atomic<bool> const* cancel_flag = nullptr);

    // Helper for preset quality defaults when user selects 75%, 50%, 25%.
    static int defaultQualityForResolution(int resolution_percent);
};

} // namespace qpdf_squeeze

#endif // QPDF_SQUEEZE_PDF_COMPRESSOR_HH
