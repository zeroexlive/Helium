/* ZXing-C++ wrapper (Apache-2.0 library, optional at build time).
 * Kept in one translation unit so the rest of Helium stays C11. */
#include <ZXing/ReadBarcode.h>
#include <ZXing/BarcodeFormat.h>
#include <cstring>

extern "C" int hl_zxing_decode_gray(const unsigned char *gray, int width,
                                    int height, int stride,
                                    char *out_text, size_t text_cap,
                                    char *out_format, size_t format_cap) {
    if (!gray || width <= 0 || height <= 0) return -2; /* validation */
    ZXing::ImageView image(gray, width, height, ZXing::ImageFormat::Lum,
                           stride);
    /* Defaults: all formats, try-harder/rotate/invert on. */
    ZXing::ReaderOptions options;
    ZXing::Result result = ZXing::ReadBarcode(image, options);
    if (!result.isValid() || result.text().empty()) return -6; /* not found */
    if (out_text && text_cap)
        std::snprintf(out_text, text_cap, "%s", result.text().c_str());
    if (out_format && format_cap)
        std::snprintf(out_format, format_cap, "%s",
                      ZXing::ToString(result.format()).c_str());
    return 0;
}
