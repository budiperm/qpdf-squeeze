// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 QPDF Squeeze Contributors
// Based on qpdf (https://github.com/qpdf/qpdf)

#include "PdfCompressor.hh"

#include <qpdf/QPDF.hh>
#include <qpdf/QPDFObjectHandle.hh>
#include <qpdf/QPDFPageDocumentHelper.hh>
#include <qpdf/QPDFWriter.hh>

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace
{

void
createSampleImagePdf(std::string const& path, int width, int height)
{
    QPDF pdf;
    pdf.emptyPDF();

    // Generate a smooth photographic-like gradient RGB image (uncompressed).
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

    auto page = QPDFObjectHandle::parse(
        "<<"
        " /Type /Page"
        " /MediaBox [0 0 612 792]"
        ">>");
    page.replaceKey("/Resources", resources);
    page.replaceKey("/Contents", contents);

    QPDFPageDocumentHelper(pdf).addPage(pdf.makeIndirectObject(page), true);

    QPDFWriter writer(pdf, path.c_str());
    writer.setCompressStreams(false);
    writer.write();
}

bool
verifyImageDimensions(std::string const& pdf_path, int expected_w, int expected_h)
{
    QPDF pdf;
    pdf.processFile(pdf_path.c_str());
    for (auto const& obj: pdf.getAllObjects()) {
        if (obj.isStream()) {
            auto dict = obj.getDict();
            if (dict.getKey("/Subtype").isNameAndEquals("/Image")) {
                long long const w = dict.getKey("/Width").getIntValue();
                long long const h = dict.getKey("/Height").getIntValue();
                if (w == expected_w && h == expected_h) {
                    return true;
                }
                std::cerr << "Unexpected image dimensions: " << w << "x" << h << " (expected "
                          << expected_w << "x" << expected_h << ")\n";
                return false;
            }
        }
    }
    std::cerr << "No image found in " << pdf_path << "\n";
    return false;
}

} // namespace

int
main()
{
    fs::path const tmp_dir = fs::temp_directory_path() / "qpdf_squeeze_test";
    std::error_code ec;
    fs::create_directories(tmp_dir, ec);

    std::string const in_pdf = (tmp_dir / "sample.pdf").string();
    createSampleImagePdf(in_pdf, 400, 400);

    // 1. Test Lossless mode
    {
        std::string const out_pdf = (tmp_dir / "sample_lossless.pdf").string();
        qpdf_squeeze::CompressionOptions opts;
        opts.mode = qpdf_squeeze::CompressionMode::Lossless;

        auto res = qpdf_squeeze::PdfCompressor::compressFile(in_pdf, out_pdf, opts);
        if (!res.success || res.output_bytes >= res.input_bytes) {
            std::cerr << "Lossless test failed: success=" << res.success
                      << " in=" << res.input_bytes << " out=" << res.output_bytes
                      << " err=" << res.error_message << "\n";
            return 1;
        }
        if (!verifyImageDimensions(out_pdf, 400, 400)) {
            return 1;
        }
        std::cout << "[PASS] Lossless: " << res.input_bytes << " -> " << res.output_bytes
                  << " bytes (-" << res.saved_percent() << "%)\n";
    }

    // 2. Test Downsample presets: 75%, 50%, 25%
    for (int preset: {75, 50, 25}) {
        std::string const out_pdf =
            (tmp_dir / ("sample_" + std::to_string(preset) + ".pdf")).string();
        qpdf_squeeze::CompressionOptions opts;
        opts.mode = qpdf_squeeze::CompressionMode::Downsample;
        opts.resolution_percent = preset;
        opts.jpeg_quality = qpdf_squeeze::PdfCompressor::defaultQualityForResolution(preset);

        auto res = qpdf_squeeze::PdfCompressor::compressFile(in_pdf, out_pdf, opts);
        if (!res.success || res.output_bytes >= res.input_bytes || res.images_recompressed != 1) {
            std::cerr << "Downsample " << preset << "% failed: success=" << res.success
                      << " in=" << res.input_bytes << " out=" << res.output_bytes
                      << " imgs=" << res.images_recompressed << " err=" << res.error_message
                      << "\n";
            return 1;
        }
        int const expected_dim = (400 * preset) / 100;
        if (!verifyImageDimensions(out_pdf, expected_dim, expected_dim)) {
            return 1;
        }
        std::cout << "[PASS] Downsample " << preset << "%: " << res.input_bytes << " -> "
                  << res.output_bytes << " bytes (-" << res.saved_percent() << "%)\n";
    }

    fs::remove_all(tmp_dir, ec);
    return 0;
}
