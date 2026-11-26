// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 QPDF Squeeze Contributors
// Based on qpdf (https://github.com/qpdf/qpdf)

#include "PdfCompressor.hh"

#include <qpdf/Pl_Buffer.hh>
#include <qpdf/Pl_DCT.hh>
#include <qpdf/Pl_Flate.hh>
#include <qpdf/QPDF.hh>
#include <qpdf/QPDFObjectHandle.hh>
#include <qpdf/QPDFWriter.hh>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <memory>
#include <vector>

namespace fs = std::filesystem;

namespace qpdf_squeeze
{

namespace
{

fs::path
pathFromUtf8(std::string const& utf8)
{
    return fs::path(reinterpret_cast<char8_t const*>(utf8.data()),
                    reinterpret_cast<char8_t const*>(utf8.data() + utf8.size()));
}

std::string
pathToUtf8(fs::path const& p)
{
    auto u8 = p.u8string();
    return std::string(reinterpret_cast<char const*>(u8.data()), u8.size());
}

struct ColorSpaceInfo {
    bool supported = false;
    int components = 0;
    J_COLOR_SPACE jpeg_cs = JCS_UNKNOWN;
    std::string pdf_name;
};

ColorSpaceInfo
inspectColorSpace(QPDFObjectHandle cs)
{
    ColorSpaceInfo info;
    if (cs.isArray() && cs.getArrayNItems() == 1) {
        cs = cs.getArrayItem(0);
    }
    if (!cs.isName()) {
        return info;
    }
    std::string const name = cs.getName();
    if (name == "/DeviceRGB") {
        info.supported = true;
        info.components = 3;
        info.jpeg_cs = JCS_RGB;
        info.pdf_name = "/DeviceRGB";
    } else if (name == "/DeviceGray") {
        info.supported = true;
        info.components = 1;
        info.jpeg_cs = JCS_GRAYSCALE;
        info.pdf_name = "/DeviceGray";
    } else if (name == "/DeviceCMYK") {
        info.supported = true;
        info.components = 4;
        info.jpeg_cs = JCS_CMYK;
        info.pdf_name = "/DeviceCMYK";
    }
    return info;
}

// Area-averaging box downsampler for clean, sharp downscaling of scanned text and photos.
std::vector<unsigned char>
downsampleArea(
    unsigned char const* src,
    int src_w,
    int src_h,
    int dst_w,
    int dst_h,
    int components)
{
    std::vector<unsigned char> dst(
        static_cast<size_t>(dst_w) * static_cast<size_t>(dst_h) *
        static_cast<size_t>(components));

    double const scale_x = static_cast<double>(src_w) / static_cast<double>(dst_w);
    double const scale_y = static_cast<double>(src_h) / static_cast<double>(dst_h);

    for (int dy = 0; dy < dst_h; ++dy) {
        double const sy0 = static_cast<double>(dy) * scale_y;
        double const sy1 = static_cast<double>(dy + 1) * scale_y;
        int const iy0 = std::clamp(static_cast<int>(std::floor(sy0)), 0, src_h - 1);
        int const iy1 = std::clamp(static_cast<int>(std::ceil(sy1)), iy0 + 1, src_h);

        for (int dx = 0; dx < dst_w; ++dx) {
            double const sx0 = static_cast<double>(dx) * scale_x;
            double const sx1 = static_cast<double>(dx + 1) * scale_x;
            int const ix0 = std::clamp(static_cast<int>(std::floor(sx0)), 0, src_w - 1);
            int const ix1 = std::clamp(static_cast<int>(std::ceil(sx1)), ix0 + 1, src_w);

            double acc[4] = {0.0, 0.0, 0.0, 0.0};
            double total_weight = 0.0;

            for (int sy = iy0; sy < iy1; ++sy) {
                double const wy =
                    std::min(static_cast<double>(sy + 1), sy1) -
                    std::max(static_cast<double>(sy), sy0);
                if (wy <= 0.0) {
                    continue;
                }
                size_t const row_offset =
                    static_cast<size_t>(sy) * static_cast<size_t>(src_w) *
                    static_cast<size_t>(components);

                for (int sx = ix0; sx < ix1; ++sx) {
                    double const wx =
                        std::min(static_cast<double>(sx + 1), sx1) -
                        std::max(static_cast<double>(sx), sx0);
                    if (wx <= 0.0) {
                        continue;
                    }
                    double const w = wx * wy;
                    total_weight += w;
                    size_t const idx =
                        row_offset + static_cast<size_t>(sx) * static_cast<size_t>(components);
                    for (int c = 0; c < components; ++c) {
                        acc[c] += static_cast<double>(src[idx + static_cast<size_t>(c)]) * w;
                    }
                }
            }

            size_t const dst_idx =
                (static_cast<size_t>(dy) * static_cast<size_t>(dst_w) +
                 static_cast<size_t>(dx)) *
                static_cast<size_t>(components);
            double const inv_w = (total_weight > 0.0) ? (1.0 / total_weight) : 1.0;
            for (int c = 0; c < components; ++c) {
                long const val = std::lround(acc[c] * inv_w);
                dst[dst_idx + static_cast<size_t>(c)] =
                    static_cast<unsigned char>(std::clamp<long>(val, 0L, 255L));
            }
        }
    }

    return dst;
}

std::string
encodeJpeg(
    unsigned char const* pixels,
    int width,
    int height,
    int components,
    J_COLOR_SPACE cs,
    int quality)
{
    Pl_Buffer out_buf("jpeg-out");
    int const clamped_q = std::clamp(quality, 10, 95);
    auto config = Pl_DCT::make_compress_config([clamped_q](jpeg_compress_struct* cinfo) {
        jpeg_set_quality(cinfo, clamped_q, TRUE);
        cinfo->optimize_coding = TRUE;
    });

    Pl_DCT dct(
        "jpeg-encode",
        &out_buf,
        static_cast<JDIMENSION>(width),
        static_cast<JDIMENSION>(height),
        components,
        cs,
        config.get());

    size_t const total_bytes =
        static_cast<size_t>(width) * static_cast<size_t>(height) *
        static_cast<size_t>(components);
    dct.write(pixels, total_bytes);
    dct.finish();

    return out_buf.getString();
}

bool
isEligibleImageStream(QPDFObjectHandle const& obj)
{
    if (!obj.isStream()) {
        return false;
    }
    QPDFObjectHandle dict = obj.getDict();
    if (!dict.getKey("/Subtype").isNameAndEquals("/Image")) {
        return false;
    }
    if (dict.hasKey("/ImageMask") && dict.getKey("/ImageMask").isBool() &&
        dict.getKey("/ImageMask").getBoolValue()) {
        return false;
    }
    if (dict.hasKey("/Decode")) {
        // Skip images with custom /Decode arrays to avoid color inversion.
        return false;
    }
    return true;
}

} // namespace

int
PdfCompressor::defaultQualityForResolution(int resolution_percent)
{
    if (resolution_percent >= 75) {
        return 80;
    }
    if (resolution_percent >= 50) {
        return 70;
    }
    if (resolution_percent >= 25) {
        return 55;
    }
    return 45;
}

CompressionResult
PdfCompressor::compressFile(
    std::string const& input_path_utf8,
    std::string const& output_path_utf8,
    CompressionOptions const& options,
    ProgressCallback const& progress_cb,
    std::atomic<bool> const* cancel_flag)
{
    CompressionResult result;

    auto isCancelled = [cancel_flag]() -> bool {
        return cancel_flag != nullptr && cancel_flag->load(std::memory_order_relaxed);
    };

    auto reportProgress = [&progress_cb](int pct) {
        if (progress_cb) {
            progress_cb(std::clamp(pct, 0, 100));
        }
    };

    fs::path const in_path = pathFromUtf8(input_path_utf8);
    fs::path const out_path = pathFromUtf8(output_path_utf8);

    std::error_code ec;
    if (!fs::exists(in_path, ec)) {
        result.error_message = "Input file does not exist.";
        return result;
    }
    result.input_bytes = fs::file_size(in_path, ec);
    if (ec) {
        result.error_message = "Failed to read input file size: " + ec.message();
        return result;
    }

    // Write to a temporary sibling file first so we never corrupt an existing file
    // if writing fails, is cancelled, or input_path == output_path.
    fs::path tmp_path = out_path;
    tmp_path += ".qpdf_squeeze_tmp";

    auto cleanupTmp = [&tmp_path]() {
        std::error_code rm_ec;
        fs::remove(tmp_path, rm_ec);
    };

    try {
        reportProgress(2);

        QPDF pdf;
        pdf.setSuppressWarnings(true);
        pdf.processFile(
            input_path_utf8.c_str(),
            options.password.empty() ? nullptr : options.password.c_str());

        if (isCancelled()) {
            result.cancelled = true;
            return result;
        }

        reportProgress(10);

        if (options.mode == CompressionMode::Downsample) {
            int const res_pct = std::clamp(options.resolution_percent, 10, 100);
            double const scale = static_cast<double>(res_pct) / 100.0;
            int const quality = std::clamp(options.jpeg_quality, 10, 95);
            int const min_dim = std::max(1, options.min_image_dimension);

            std::vector<QPDFObjectHandle> image_objs;
            for (auto& obj: pdf.getAllObjects()) {
                if (isEligibleImageStream(obj)) {
                    image_objs.push_back(obj);
                }
            }

            size_t const total_images = image_objs.size();
            for (size_t i = 0; i < total_images; ++i) {
                if (isCancelled()) {
                    result.cancelled = true;
                    return result;
                }

                QPDFObjectHandle& img = image_objs[i];
                QPDFObjectHandle dict = img.getDict();

                if (!dict.getKey("/Width").isInteger() ||
                    !dict.getKey("/Height").isInteger() ||
                    !dict.getKey("/BitsPerComponent").isInteger()) {
                    continue;
                }

                long long const w_ll = dict.getKey("/Width").getIntValue();
                long long const h_ll = dict.getKey("/Height").getIntValue();
                long long const bpc = dict.getKey("/BitsPerComponent").getIntValue();
                if (bpc != 8 || w_ll <= 0 || h_ll <= 0 || w_ll > 30000 || h_ll > 30000) {
                    continue;
                }

                int const src_w = static_cast<int>(w_ll);
                int const src_h = static_cast<int>(h_ll);
                if (src_w < min_dim && src_h < min_dim) {
                    continue;
                }

                ColorSpaceInfo const cs = inspectColorSpace(dict.getKey("/ColorSpace"));
                if (!cs.supported) {
                    continue;
                }

                ++result.images_inspected;

                try {
                    auto orig_raw = img.getRawStreamData();
                    size_t const orig_size = orig_raw ? orig_raw->getSize() : 0;

                    auto decoded = img.getStreamData(qpdf_dl_all);
                    size_t const expected_size =
                        static_cast<size_t>(src_w) * static_cast<size_t>(src_h) *
                        static_cast<size_t>(cs.components);
                    if (!decoded || decoded->getSize() != expected_size) {
                        continue;
                    }

                    int const dst_w =
                        std::max(1, static_cast<int>(std::lround(static_cast<double>(src_w) * scale)));
                    int const dst_h =
                        std::max(1, static_cast<int>(std::lround(static_cast<double>(src_h) * scale)));

                    std::string encoded_jpeg;
                    if (dst_w < src_w || dst_h < src_h) {
                        auto resized = downsampleArea(
                            decoded->getBuffer(), src_w, src_h, dst_w, dst_h, cs.components);
                        encoded_jpeg = encodeJpeg(
                            resized.data(), dst_w, dst_h, cs.components, cs.jpeg_cs, quality);
                    } else {
                        encoded_jpeg = encodeJpeg(
                            decoded->getBuffer(), src_w, src_h, cs.components, cs.jpeg_cs, quality);
                    }

                    // Only replace the image stream if it actually reduces size.
                    if (!encoded_jpeg.empty() && (orig_size == 0 || encoded_jpeg.size() < orig_size)) {
                        dict.replaceKey("/Width", QPDFObjectHandle::newInteger(dst_w));
                        dict.replaceKey("/Height", QPDFObjectHandle::newInteger(dst_h));
                        dict.replaceKey(
                            "/ColorSpace", QPDFObjectHandle::newName(cs.pdf_name));
                        dict.replaceKey("/BitsPerComponent", QPDFObjectHandle::newInteger(8));
                        dict.removeKey("/DecodeParms");

                        img.replaceStreamData(
                            std::move(encoded_jpeg),
                            QPDFObjectHandle::newName("/DCTDecode"),
                            QPDFObjectHandle::newNull());
                        ++result.images_recompressed;
                    }
                } catch (...) {
                    // Skip any individual image that cannot be decoded/re-encoded cleanly.
                }

                if (total_images > 0) {
                    int const pct = 10 + static_cast<int>(
                        (60.0 * static_cast<double>(i + 1)) / static_cast<double>(total_images));
                    reportProgress(pct);
                }
            }
        }

        if (isCancelled()) {
            result.cancelled = true;
            return result;
        }

        reportProgress(70);

        // Ensure parent directory exists.
        if (out_path.has_parent_path()) {
            fs::create_directories(out_path.parent_path(), ec);
        }

        Pl_Flate::setCompressionLevel(9);

        std::string const tmp_utf8 = pathToUtf8(tmp_path);
        QPDFWriter writer(pdf, tmp_utf8.c_str());
        writer.setCompressStreams(true);
        writer.setRecompressFlate(true);
        writer.setDecodeLevel(qpdf_dl_generalized);
        writer.setObjectStreamMode(qpdf_o_generate);
        writer.setPreserveUnreferencedObjects(false);

        auto reporter = std::make_shared<QPDFWriter::FunctionProgressReporter>(
            [&reportProgress](int write_pct) {
                int const scaled = 70 + static_cast<int>(0.28 * static_cast<double>(write_pct));
                reportProgress(scaled);
            });
        writer.registerProgressReporter(reporter);

        writer.write();

        if (isCancelled()) {
            cleanupTmp();
            result.cancelled = true;
            return result;
        }

        // Atomically move tmp file to final output destination.
        fs::rename(tmp_path, out_path, ec);
        if (ec) {
            // On Windows, rename fails if destination already exists; remove then rename.
            std::error_code rm_ec;
            fs::remove(out_path, rm_ec);
            ec.clear();
            fs::rename(tmp_path, out_path, ec);
            if (ec) {
                cleanupTmp();
                result.error_message = "Failed to save output file: " + ec.message();
                return result;
            }
        }

        result.output_bytes = fs::file_size(out_path, ec);
        result.success = true;
        reportProgress(100);
        return result;
    } catch (std::exception const& e) {
        cleanupTmp();
        result.error_message = e.what();
        return result;
    } catch (...) {
        cleanupTmp();
        result.error_message = "Unknown error occurred while compressing PDF.";
        return result;
    }
}

} // namespace qpdf_squeeze
