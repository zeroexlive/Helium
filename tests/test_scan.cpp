/* Barcode/QR scan tests: product barcode lookup/setter/unique,
 * migration v8 on an old workspace without the column, editor line
 * merge, and (when ZXing-C++ is built in) decoding generated QR,
 * EAN-13 and Code128 images. Generic test fixtures only. */
#include "helium.h"
#include "../src/ui/invoice_lines.h"
#include "../src/ui/camera_convert.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sqlite3.h>
#ifdef HELIUM_HAVE_ZXING
#include <ZXing/MultiFormatWriter.h>
#include <ZXing/BitMatrix.h>
#include <ZXing/BarcodeFormat.h>
#include <vector>
#endif

extern "C" int hl_license_activate_for_test(hl_db *db, int64_t seconds);
static hl_db *db = nullptr;
#define CHECK(x) do { if (!(x)) { \
    std::fprintf(stderr, "FAIL %s:%d %s (%s)\n", __FILE__, __LINE__, #x, \
                 db ? hl_last_error(db) : ""); return 1; } } while (0)

#ifdef HELIUM_HAVE_ZXING
/* Render a code with the ZXing writer and decode it back through the
 * Helium API. Quiet zone added around the symbol. */
static int roundtrip(ZXing::BarcodeFormat format, const char *contents,
                     int w, int h, const char *expect_format) {
    ZXing::MultiFormatWriter writer(format);
    writer.setMargin(2);
    ZXing::BitMatrix bits = writer.encode(contents, w, h);
    int bw = bits.width(), bh = bits.height();
    int scale = 3, quiet = 12;
    int iw = bw * scale + quiet * 2, ih = bh * scale + quiet * 2;
    std::vector<unsigned char> gray((size_t)iw * ih, 255);
    for (int y = 0; y < bh; y++)
        for (int x = 0; x < bw; x++)
            if (bits.get(x, y))
                for (int dy = 0; dy < scale; dy++)
                    for (int dx = 0; dx < scale; dx++)
                        gray[(size_t)(quiet + y * scale + dy) * iw +
                             quiet + x * scale + dx] = 0;
    char text[128] = "", fmt[32] = "";
    int rc = hl_barcode_decode_gray(gray.data(), iw, ih, iw, text,
                                    sizeof text, fmt, sizeof fmt);
    if (rc != HL_OK || std::strcmp(text, contents) ||
        !std::strstr(fmt, expect_format)) {
        std::fprintf(stderr, "FAIL roundtrip %s: rc=%d text=%s fmt=%s\n",
                     contents, rc, text, fmt);
        return 1;
    }
    return 0;
}
#endif

/* Windows camera frame conversion (shared header): RGB32 BGRA with
 * padded/negative stride, NV12 and YUY2 BT.601 limited range, and
 * invalid-input rejection. Runs on every platform. */
static int camera_convert_tests() {
    unsigned char *rgba = nullptr, *gray = nullptr;
    /* RGB32 2x2, stride 12 (4 bytes padding), bottom-up (negative):
     * memory row 0 is the image bottom row. */
    unsigned char rgb32[] = {
        30, 20, 10, 0,   60, 50, 40, 0,   99, 99, 99, 99, /* bottom */
        3, 2, 1, 0,      6, 5, 4, 0,      99, 99, 99, 99  /* top */
    };
    CHECK(hl_cam_convert(HL_CAM_FMT_RGB32, rgb32, sizeof rgb32,
                         2, 2, -12, &rgba, &gray));
    CHECK(rgba[0] == 1 && rgba[1] == 2 && rgba[2] == 3 && rgba[3] == 255);
    CHECK(rgba[4] == 4 && rgba[5] == 5 && rgba[6] == 6);
    CHECK(rgba[8] == 10 && rgba[9] == 20 && rgba[10] == 30);
    CHECK(rgba[12] == 40 && rgba[13] == 50 && rgba[14] == 60);
    CHECK(gray[0] == (1 * 299 + 2 * 587 + 3 * 114) / 1000);
    std::free(rgba); std::free(gray); rgba = gray = nullptr;
    /* NV12 4x2, stride 6 (padding). Chroma shared per 2x2 block:
     * cols 0-1 neutral (black over white), cols 2-3 red. */
    unsigned char nv12b[] = {
        16, 16, 81, 81, 0, 0,
        235, 235, 81, 81, 0, 0,
        128, 128, 90, 240, 0, 0
    };
    CHECK(hl_cam_convert(HL_CAM_FMT_NV12, nv12b, sizeof nv12b,
                         4, 2, 6, &rgba, &gray));
    CHECK(rgba[0] == 0 && rgba[1] == 0 && rgba[2] == 0 && gray[0] == 0);
    CHECK(rgba[16] == 254 && rgba[17] == 254 && rgba[18] == 254);
    CHECK(gray[4] == 254); /* (235-16)*1164/1000 */
    /* Red block: Y=81,U=90,V=240 -> approx (253,0,0), gray 75. */
    CHECK(rgba[8] == 253 && rgba[9] == 0 && rgba[10] == 0);
    CHECK(gray[2] == 75);
    std::free(rgba); std::free(gray); rgba = gray = nullptr;
    /* YUY2 2x1 tightly packed, neutral chroma: Y 16 -> 0, 235 -> 255. */
    unsigned char yuy2[] = {16, 128, 235, 128};
    CHECK(hl_cam_convert(HL_CAM_FMT_YUY2, yuy2, sizeof yuy2,
                         2, 1, 0, &rgba, &gray) == 0); /* height < 2 */
    unsigned char yuy2b[] = {16, 128, 235, 128, 128, 128, 128, 128};
    CHECK(hl_cam_convert(HL_CAM_FMT_YUY2, yuy2b, sizeof yuy2b,
                         2, 2, 0, &rgba, &gray));
    CHECK(gray[0] == 0 && gray[1] == 254 && gray[2] == 130);
    CHECK(rgba[8] == 130 && rgba[9] == 130 && rgba[10] == 130);
    std::free(rgba); std::free(gray); rgba = gray = nullptr;
    /* Invalid: truncated buffer, bad stride, null data. */
    CHECK(!hl_cam_convert(HL_CAM_FMT_NV12, nv12b, 10, 4, 2, 6,
                          &rgba, &gray));
    CHECK(!hl_cam_convert(HL_CAM_FMT_RGB32, rgb32, sizeof rgb32,
                          2, 2, 4, &rgba, &gray));
    CHECK(!hl_cam_convert(HL_CAM_FMT_YUY2, nullptr, 0, 2, 2, 0,
                          &rgba, &gray));
    CHECK(rgba == nullptr && gray == nullptr);
    return 0;
}

int main() {
    if (camera_convert_tests()) return 1;
    char err[256] = "";
    db = hl_open(":memory:", err, sizeof err);
    CHECK(db != nullptr);
    int64_t p1 = 0, p2 = 0;
    CHECK(hl_create_product(db, "SKU-A", "کالای الف", "عدد", 0, 500, 1000,
                            0, &p1) == HL_OK);
    CHECK(hl_create_product(db, "SKU-B", "کالای ب", "عدد", 0, 700, 1400,
                            0, &p2) == HL_OK);
    /* Set + lookup by barcode, Persian digits, and SKU fallback. */
    CHECK(hl_set_product_barcode(db, p1, "5901234123457") == HL_OK);
    hl_product_info info;
    CHECK(hl_product_by_barcode(db, "5901234123457", &info) == HL_OK);
    CHECK(info.id == p1 && info.sale_price == 1000 &&
          !std::strcmp(info.barcode, "5901234123457") &&
          !std::strcmp(info.sku, "SKU-A"));
    CHECK(hl_product_by_barcode(db, "۵۹۰۱۲۳۴۱۲۳۴۵۷", &info) == HL_OK &&
          info.id == p1);
    CHECK(hl_product_by_barcode(db, " SKU-B ", &info) == HL_OK &&
          info.id == p2);
    CHECK(hl_product_by_barcode(db, "0000000000000", &info) ==
          HL_ERR_NOT_FOUND);
    /* Unique among active products; empty clears. */
    CHECK(hl_set_product_barcode(db, p2, "5901234123457") ==
          HL_ERR_VALIDATION);
    CHECK(hl_set_product_barcode(db, p2, "") == HL_OK);
    CHECK(hl_set_product_barcode(db, 99999, "123") == HL_ERR_NOT_FOUND);
    /* Archived product barcode frees the code and is not found. */
    CHECK(hl_set_product_active(db, p1, 0) == HL_OK);
    CHECK(hl_product_by_barcode(db, "5901234123457", &info) ==
          HL_ERR_NOT_FOUND);
    CHECK(hl_set_product_barcode(db, p2, "5901234123457") == HL_OK);
    CHECK(hl_product_by_barcode(db, "5901234123457", &info) == HL_OK &&
          info.id == p2);
    /* list_products carries sku/barcode. */
    hl_product_info list[8]; int n = 0;
    CHECK(hl_list_products(db, list, 8, &n) == HL_OK && n == 1);
    CHECK(!std::strcmp(list[0].barcode, "5901234123457"));
    hl_close(db);
    db = nullptr;

    /* Migration v8: old workspace whose products table has no
     * barcode column gains it (plus unique index) on open. */
    const char *path = "helium-scan-mig.db";
    std::remove(path);
    sqlite3 *sq = nullptr;
    CHECK(sqlite3_open(path, &sq) == SQLITE_OK);
    char *emsg = nullptr;
    CHECK(sqlite3_exec(sq,
        "CREATE TABLE products(id INTEGER PRIMARY KEY, sku TEXT NOT NULL "
        "UNIQUE, name TEXT NOT NULL, name_norm TEXT NOT NULL DEFAULT '', "
        "unit TEXT NOT NULL DEFAULT 'عدد', is_service INTEGER NOT NULL "
        "DEFAULT 0, purchase_price INTEGER NOT NULL DEFAULT 0, "
        "sale_price INTEGER NOT NULL DEFAULT 0, low_stock_milli INTEGER "
        "NOT NULL DEFAULT 0, active INTEGER NOT NULL DEFAULT 1);"
        "INSERT INTO products(sku,name,sale_price) VALUES('OLD-1','قدیمی',42);",
        nullptr, nullptr, &emsg) == SQLITE_OK);
    sqlite3_close(sq);
    db = hl_open(path, err, sizeof err);
    CHECK(db != nullptr);
    CHECK(hl_license_activate_for_test(db, 86400) == HL_OK);
    CHECK(hl_product_by_barcode(db, "OLD-1", &info) == HL_OK &&
          info.sale_price == 42 && info.barcode[0] == 0);
    CHECK(hl_set_product_barcode(db, info.id, "4006381333931") == HL_OK);
    CHECK(hl_product_by_barcode(db, "4006381333931", &info) == HL_OK);
    hl_close(db);
    db = nullptr;
    std::remove(path);
    std::remove("helium-scan-mig.db-wal");
    std::remove("helium-scan-mig.db-shm");

    /* Editor merge: scanning the same product raises quantity and
     * keeps price + per-item discount. */
    HlEditorLine lines[8];
    std::memset(lines, 0, sizeof lines);
    int count = 0;
    int i = hl_editor_line_add(lines, &count, 8, 7, 0, 1, "1000");
    CHECK(i == 0 && count == 1);
    std::snprintf(lines[0].discount, sizeof lines[0].discount, "10");
    i = hl_editor_line_add(lines, &count, 8, 7, 0, 1, "9999");
    CHECK(i == 0 && count == 1 && !std::strcmp(lines[0].qty, "2") &&
          !std::strcmp(lines[0].price, "1000") &&
          !std::strcmp(lines[0].discount, "10"));

    if (hl_barcode_decoder_available()) {
#ifdef HELIUM_HAVE_ZXING
        if (roundtrip(ZXing::BarcodeFormat::QRCode, "5901234123457",
                      200, 200, "QR")) return 1;
        if (roundtrip(ZXing::BarcodeFormat::EAN13, "5901234123457",
                      220, 90, "EAN")) return 1;
        if (roundtrip(ZXing::BarcodeFormat::Code128, "SKU-12345",
                      260, 90, "Code128")) return 1;
        /* Blank image: no code. */
        unsigned char blank[100 * 100];
        std::memset(blank, 255, sizeof blank);
        char text[64] = "";
        CHECK(hl_barcode_decode_gray(blank, 100, 100, 100, text,
                                     sizeof text, nullptr, 0) ==
              HL_ERR_NOT_FOUND);
#endif
    } else {
        unsigned char blank[16] = {0};
        CHECK(hl_barcode_decode_gray(blank, 4, 4, 4, nullptr, 0,
                                     nullptr, 0) == HL_ERR);
    }
    std::printf("scan tests passed (decoder %s)\n",
                hl_barcode_decoder_available() ? "zxing" : "unavailable");
    return 0;
}
