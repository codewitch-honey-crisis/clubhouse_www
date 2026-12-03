#include <ui.hpp>
#include "qr_code.hpp"

// Picks the QR version and error correction that give the biggest modules in a
// square of side px, leaving at least one module of quiet zone on each side.
// Returns the scale (pixels per module), or 0 if the text doesn't fit.
static inline int qr_layout(const char* text, int px, uint8_t* buf, qr_code::code* out) {
    static const uint8_t eccs[] = {qr_code::ECC_QUARTILE_LEVEL, qr_code::ECC_MEDIUM_LEVEL,
                                   qr_code::ECC_LOW_LEVEL};
    int best_scale = 0;
    uint8_t best_v = 0, best_ecc = 0;
    for (uint8_t ecc : eccs) {
        uint8_t v = qr_code::min_version(text, ecc);
        if (v == 0) {
            continue;
        }
        int size = 4 * v + 17;
        int scale = px / (size + 2);
        if (scale > best_scale) {  // strictly better: ties keep the stronger ECC
            best_scale = scale;
            best_v = v;
            best_ecc = ecc;
        }
    }
    if (best_scale == 0 || 0 != qr_code::create_text(out, buf, best_v, best_ecc, text)) {
        return 0;
    }
    return best_scale;
}

#ifdef ESP8266
#include <Wire.h>
#include <gfx.h>
using namespace gfx;
using frame_buffer_t = gfx::bitmap<gfx::gsc_pixel<1>>;
using frame_color_t = gfx::color<frame_buffer_t::pixel_type>;
#ifndef SSD1306_HEIGHT
#ifdef SSD1306_HALF
#define SSD1306_HEIGHT 32
#else
#define SSD1306_HEIGHT 64
#endif
#endif
#if SSD1306_HEIGHT == 64
#define ICONS_IMPLEMENTATION
#include "icons.hpp"
#define FMTOWNS_8X16_IMPLEMENTATION
#include "FMTowns_8x16.h"
#define FONT_NAME FMTowns_8x16
#endif
// the setup portal's text uses the 8x8 font on both display sizes
#define FMTOWNS_8X8_IMPLEMENTATION
#include "FMTowns_8x8.h"
#if SSD1306_HEIGHT != 64
#define FONT_NAME FMTowns_8x8
#endif


// Panel brightness, 0x00..0xFF. An OLED's current goes up with brightness (and
// with the number of lit pixels), so a lower value here makes the battery last
// longer. 0x7F is the panel's usual default; try 0x20-0x40 indoors.
#ifndef SSD1306_CONTRAST
#define SSD1306_CONTRAST 0x7F
#endif
// I2C clock for the display. The SSD1306 supports 400kHz fast mode: each
// update is on the bus (and the CPU busy) for a quarter of the time it takes
// at the 100kHz default. Define as 100000 if long wires give you trouble.
#ifndef UI_I2C_CLOCK
#define UI_I2C_CLOCK 400000
#endif

#if SSD1306_HEIGHT == 32
const uint8_t ssd1306_init[] PROGMEM = {
    17,
    0xAE, 0,
    0xA8, 1, 0x1F,
    0x20, 1, 0x00,
    0x40, 0,
    0xD3, 1, 0x00,
    0xA1, 0,
    0xC8, 0,
    0xDA, 1, 0x02,
    0x81, 1, SSD1306_CONTRAST,
    0xA4, 0,
    0xA6, 0,
    0xD5, 1, 0x80,
    0xD9, 1, 0xc2,
    0xDB, 1, 0x20,
    0x8D, 1, 0x14,
    0x2E, 0,
    0xAF, 0};
#endif
#if SSD1306_HEIGHT == 64
const uint8_t ssd1306_init[] PROGMEM = {
    17,
    0xAE, 0,
    0xA8, 1, 0x3F,
    0x20, 1, 0x00,
    0x40, 0,
    0xD3, 1, 0x00,
    0xA1, 0,
    0xC8, 0,
    0xDA, 1, 0x12,
    0x81, 1, SSD1306_CONTRAST,
    0xA4, 0,
    0xA6, 0,
    0xD5, 1, 0x80,
    0xD9, 1, 0xc2,
    0xDB, 1, 0x20,
    0x8D, 1, 0x14,
    0x2E, 0,
    0xAF, 0};
#endif

static constexpr const gfx::size16 frame_buffer_size(128,SSD1306_HEIGHT);
static uint8_t frame_buffer_data[frame_buffer_t::sizeof_buffer(frame_buffer_size)];
static frame_buffer_t frame_buffer(frame_buffer_size,frame_buffer_data);
static const_buffer_stream text_font_stream(FONT_NAME,sizeof(FONT_NAME));
static win_font text_font(text_font_stream);
#if SSD1306_HEIGHT == 64
static const_buffer_stream small_font_stream(FMTowns_8x8,sizeof(FMTowns_8x8));
static win_font small_font(small_font_stream);
#else
static win_font& small_font = text_font;
#endif
static uint8_t ssd1306_addr = 0x3C;

// ---- dirty region tracking -------------------------------------------------
// Battery: the panel is only sent what changed since the last flush. Every
// drawing call below reports the area it touched, and ui_flush() sends just
// the 8-row pages and columns covering that area (usually a single digit of
// the uptime, 8x16 pixels = 16 bytes, instead of the whole 1KB frame).
static rect16 dirty_rect;
static bool dirty_any = false;

// A line wider than the panel centers to a negative x, which wraps around in a
// rect16. Read the coordinates as signed and clip them to the screen.
// Returns false if nothing is left.
static bool on_screen(const rect16& r, rect16* out) {
    int16_t x1 = (int16_t)r.x1, y1 = (int16_t)r.y1, x2 = (int16_t)r.x2, y2 = (int16_t)r.y2;
    if (x1 > x2) { int16_t t = x1; x1 = x2; x2 = t; }
    if (y1 > y2) { int16_t t = y1; y1 = y2; y2 = t; }
    const int16_t w = (int16_t)frame_buffer.dimensions().width;
    const int16_t h = (int16_t)frame_buffer.dimensions().height;
    if (x2 < 0 || y2 < 0 || x1 >= w || y1 >= h) {
        return false;
    }
    *out = rect16(x1 < 0 ? 0 : x1, y1 < 0 ? 0 : y1, x2 >= w ? w - 1 : x2, y2 >= h ? h - 1 : y2);
    return true;
}

static void mark_dirty(const rect16& r) {
    rect16 c;
    if (!on_screen(r, &c)) {
        return;
    }
    dirty_rect = dirty_any ? dirty_rect.merge(c) : c;
    dirty_any = true;
}

static void clear_area(const rect16& r) {
    rect16 c;
    if (!on_screen(r, &c)) {
        return;
    }
    frame_buffer.clear(c);
    mark_dirty(c);
}

// sends the dirty part of the frame buffer to the display, if any
static void ui_flush()
{
    if (!dirty_any) {
        return;  // nothing changed: no I2C traffic at all
    }
    dirty_any = false;
    const uint8_t col1 = (uint8_t)dirty_rect.x1;
    const uint8_t col2 = (uint8_t)dirty_rect.x2;
    const uint8_t page1 = (uint8_t)(dirty_rect.y1 / 8);
    const uint8_t page2 = (uint8_t)(dirty_rect.y2 / 8);
    const uint8_t *data = (const uint8_t*)frame_buffer_data;

    // horizontal addressing mode wraps inside this window, so the data below
    // is just the window's bytes, page by page
    Wire.beginTransmission(ssd1306_addr);
    Wire.write(0x00);  // command stream
    Wire.write(0x21);  // column address
    Wire.write(col1);
    Wire.write(col2);
    Wire.write(0x22);  // page address
    Wire.write(page1);
    Wire.write(page2);
    Wire.endTransmission();

    const int WIDTH_BYTES = 128 / 8;   // 16 bytes per bitmap row
    size_t rem = I2C_BUFFER_LENGTH - 1;
    Wire.beginTransmission(ssd1306_addr);
    Wire.write(0x40);
    for (int page = page1; page <= page2; ++page)
    {
        const uint8_t *band = data + page * 8 * WIDTH_BYTES;
        for (int x = col1; x <= col2; ++x)
        {
            // the bitmap is row major, MSB = leftmost pixel. The panel wants
            // one byte per column of 8 rows, top row in the LSB.
            const int byte = x >> 3;
            const int bit = 7 - (x & 7);
            uint8_t out = 0;
            for (int r = 0; r < 8; ++r)
                out |= ((band[r * WIDTH_BYTES + byte] >> bit) & 1) << r;
            Wire.write(out);
            if (--rem == 0)
            {
                rem = I2C_BUFFER_LENGTH - 1;
                Wire.endTransmission();
                Wire.beginTransmission(ssd1306_addr);
                Wire.write(0x40);
            }
        }
    }
    Wire.endTransmission();
}

// ---- screens -----------------------------------------------------------------
// What's on the panel now. Switching screens clears and redraws everything;
// staying on the status screen only redraws what changed.
enum class ui_screen : uint8_t { none, connecting, status, other };
static ui_screen screen = ui_screen::none;

#if SSD1306_HEIGHT == 64
using ui_icon_t = gfx::const_bitmap<gfx::alpha_pixel<1>>;
#else
struct ui_icon_t {};  // the 128x32 layout has no icons
#endif

// one line of the status screen, as it is currently drawn
#define UI_LINE_MAX 32
struct ui_line {
    char text[UI_LINE_MAX];
    rect16 area;       // icon + text
    bool valid;
};
#define UI_STATUS_LINES 4
static ui_line status_lines[UI_STATUS_LINES];

static void begin_screen(ui_screen s) {
    screen = s;
    for (ui_line& ln : status_lines) {
        ln.valid = false;
    }
    clear_area(frame_buffer.bounds());
}

static uint16_t text_width(const char* text, size_t len) {
    if (len == 0) {
        return 0;
    }
    size16 area;
    text_font.measure((uint16_t)-1, (text_handle)text, len, &area);
    return area.width;
}

static bool same_rect(const rect16& a, const rect16& b) {
    return a.x1 == b.x1 && a.y1 == b.y1 && a.x2 == b.x2 && a.y2 == b.y2;
}

// draws a horizontally centered line (optional icon, then text) at row y,
// touching only the pixels that differ from what the line showed before.
// Returns the bottom of the line.
static int16_t put_line(ui_line& ln, int16_t y, const ui_icon_t* icon, const char* text_in) {
    char text[UI_LINE_MAX];
    strncpy(text, text_in, sizeof(text) - 1);
    text[sizeof(text) - 1] = '\0';
    const size_t len = strlen(text);

    size16 txtarea;
    text_font.measure((uint16_t)-1, (text_handle)text, len, &txtarea);
    const int16_t txtwid = txtarea.width;
    int16_t icon_w = 0;
#if SSD1306_HEIGHT == 64
    if (icon != nullptr) {
        icon_w = icon->dimensions().width + 1;
        txtarea.height = gfx::math::max_(txtarea.height, icons_height);
    }
#else
    (void)icon;
#endif
    txtarea.width += icon_w;
    const rect16 area = txtarea.bounds().center_horizontal(frame_buffer.bounds()).offset(0, y);
    const int16_t text_left = area.x1 + icon_w;

    if (ln.valid && 0 == strcmp(ln.text, text)) {
        return area.y2;  // unchanged
    }
    if (ln.valid && same_rect(ln.area, area) && strlen(ln.text) == len) {
        // Same size and place (the usual case: "00:12:34" -> "00:12:35"), so
        // only the run of characters that differs is cleared and redrawn.
        size_t first = 0;
        while (text[first] == ln.text[first]) {
            ++first;
        }
        size_t last = len - 1;
        while (text[last] == ln.text[last]) {
            --last;
        }
        // keep UTF-8 sequences whole
        while (first > 0 && (text[first] & 0xC0) == 0x80) {
            --first;
        }
        while (last + 1 < len && (text[last + 1] & 0xC0) == 0x80) {
            ++last;
        }
        // the prefixes match and the total width is unchanged, so the changed
        // run is the same width before and after, at the same x
        const int16_t x1 = text_left + text_width(text, first);
        const int16_t w = text_width(text + first, last + 1 - first);
        if (w > 0) {
            clear_area(rect16(x1, area.y1, x1 + w - 1, area.y2));
            text_info ti((text_handle)(text + first), last + 1 - first, text_font);
            draw::text(frame_buffer, rect16(x1, area.y1, x1 + w, area.y2), ti, frame_color_t::white);
        }
    } else {
        // moved or resized: erase the old line, draw the new one
        if (ln.valid) {
            clear_area(ln.area);
        }
        clear_area(area);
#if SSD1306_HEIGHT == 64
        if (icon != nullptr) {
            draw::icon(frame_buffer, area.point1(), *icon, frame_color_t::white);
        }
#endif
        text_info ti((text_handle)text, len, text_font);
        draw::text(frame_buffer, rect16(text_left, area.y1, text_left + txtwid, area.y2), ti, frame_color_t::white);
        ln.area = area;
    }
    memcpy(ln.text, text, len + 1);
    ln.valid = true;
    return area.y2;
}

void ui_update(const web_status_t& status, const char* host)
{
    if(ssd1306_addr == 0) return;
    if(host[0]=='\0') {
        if (screen == ui_screen::connecting) {
            return;  // already showing it
        }
        begin_screen(ui_screen::connecting);
        size16 txtarea;
        text_info txtinf("Connecting...", text_font);
        text_font.measure((uint16_t)-1,txtinf,&txtarea);
        rect16 bnds = txtarea.bounds().center(frame_buffer.bounds());
        draw::text(frame_buffer,bnds,txtinf,frame_color_t::white);
        ui_flush();
        return;
    }
    if (screen != ui_screen::status) {
        begin_screen(ui_screen::status);
    }
    char tmp[UI_LINE_MAX];
    const int hours = status.uptime_seconds / 3600;
    const int minutes = (status.uptime_seconds % 3600) / 60;
    const int seconds = status.uptime_seconds % 60;
#if SSD1306_HEIGHT == 64
    int16_t y = put_line(status_lines[0], 0, &icons_link, host) + 1;
    snprintf(tmp,sizeof(tmp),"%02d:%02d:%02d",hours,minutes,seconds);
    y = put_line(status_lines[1], y, &icons_clock, tmp) + 1;
    snprintf(tmp,sizeof(tmp),"%0.2fKB",status.free_bytes/1024.f);
    y = put_line(status_lines[2], y, &icons_memory, tmp) + 1;
    // open WebSocket connections
    snprintf(tmp,sizeof(tmp),"%u",(unsigned)status.ws_clients);
    put_line(status_lines[3], y, &icons_plug, tmp);
#else
    put_line(status_lines[0], 0, nullptr, host);
    snprintf(tmp,sizeof(tmp),"%02d:%02d:%02d",hours,minutes,seconds);
    put_line(status_lines[1], 8, nullptr, tmp);
    snprintf(tmp,sizeof(tmp),"%0.2fKB",status.free_bytes/1024.f);
    put_line(status_lines[2], 16, nullptr, tmp);
    snprintf(tmp,sizeof(tmp),"%u connected",(unsigned)status.ws_clients);
    put_line(status_lines[3], 24, nullptr, tmp);
#endif
    ui_flush();
}

bool ui_present() {
    return ssd1306_addr != 0;
}

bool ui_can_show_qr() {
#if SSD1306_HEIGHT >= 64
    return ssd1306_addr != 0;
#else
    // a QR code fits in 32 rows only at 1 pixel per module, which is too small
    // to scan reliably, so the 128x32 portal screens are text only
    return false;
#endif
}

#if SSD1306_HEIGHT >= 64
// draws a QR code in a lit square at the left edge, as tall as the display
static void draw_qr(const char* text) {
    static uint8_t buf[qr_code::sizeof_buffer(qr_code::MAX_VERSION)];
    qr_code::code c;
    const int px = SSD1306_HEIGHT;
    const int scale = qr_layout(text, px, buf, &c);
    if (scale == 0) {
        return;
    }
    // light background with the modules cut out of it: phone scanners expect
    // dark-on-light, and the lit border doubles as the quiet zone
    frame_buffer.fill(rect16(0, 0, px - 1, px - 1), frame_color_t::white);
    const int offs = (px - c.size * scale) / 2;
    for (int y = 0; y < c.size; ++y) {
        for (int x = 0; x < c.size; ++x) {
            if (qr_code::point(&c, x, y)) {
                frame_buffer.fill(rect16(point16(offs + x * scale, offs + y * scale),
                                         size16(scale, scale)),
                                  frame_color_t::black);
            }
        }
    }
}
#endif

// draws lines of 8x8 text from x=left to the right edge, wrapping long ones,
// centered vertically, and centered horizontally if center is set
static void draw_text_lines(const char* const* lines, size_t count, int left, bool center) {
    const int cols = (128 - left) / 8;
    const int rows = SSD1306_HEIGHT / 8;
    int total = 0;
    for (size_t i = 0; i < count; ++i) {
        size_t len = strlen(lines[i]);
        total += len == 0 ? 1 : (int)((len + cols - 1) / cols);
    }
    if (total > rows) {
        total = rows;
    }
    int y = (SSD1306_HEIGHT - total * 8) / 2;
    char seg[17];
    for (size_t i = 0; i < count && y + 8 <= SSD1306_HEIGHT; ++i) {
        const char* p = lines[i];
        size_t len = strlen(p);
        if (len == 0) {
            y += 8;
            continue;
        }
        while (len > 0 && y + 8 <= SSD1306_HEIGHT) {
            size_t n = len > (size_t)cols ? (size_t)cols : len;
            memcpy(seg, p, n);
            seg[n] = '\0';
            text_info ti(seg, small_font);
            const int x = center ? left + ((cols - (int)n) * 8) / 2 : left;
            draw::text(frame_buffer, rect16(x, y, 127, y + 7), ti, frame_color_t::white);
            p += n;
            len -= n;
            y += 8;
        }
    }
}

// "http://192.168.4.1/" -> "192.168.4.1"
static void short_url(const char* url, char* out, size_t size) {
    const char* p = strstr(url, "://");
    p = p ? p + 3 : url;
    size_t n = strlen(p);
    if (n > 0 && p[n - 1] == '/') {
        --n;
    }
    if (n >= size) {
        n = size - 1;
    }
    memcpy(out, p, n);
    out[n] = '\0';
}

void ui_show_portal_join(const char* qr_text, const char* ssid, const char* pass, const char* url) {
    if (ssd1306_addr == 0) return;
    begin_screen(ui_screen::other);
    const char* pass_line = pass[0] ? pass : "(open)";
#if SSD1306_HEIGHT >= 64
    (void)url;
    draw_qr(qr_text);
    const char* lines[] = {"Scan to", "join, or", "Wi-Fi:", ssid, "Pass:", pass_line};
    draw_text_lines(lines, sizeof(lines) / sizeof(lines[0]), SSD1306_HEIGHT, false);
#else
    (void)qr_text;
    char addr[32];
    short_url(url, addr, sizeof(addr));
    char l1[24], l2[24];
    snprintf(l1, sizeof(l1), "Join %s", ssid);
    snprintf(l2, sizeof(l2), "Pass %s", pass_line);
    const char* lines[] = {l1, l2, "then browse to", addr};
    draw_text_lines(lines, sizeof(lines) / sizeof(lines[0]), 0, true);
#endif
    ui_flush();
}

void ui_show_portal_open(const char* qr_text, const char* url) {
    if (ssd1306_addr == 0) return;
    char addr[32];
    short_url(url, addr, sizeof(addr));
    begin_screen(ui_screen::other);
#if SSD1306_HEIGHT >= 64
    draw_qr(qr_text);
    const char* lines[] = {"Scan to", "set up,", "or open", addr};
    draw_text_lines(lines, sizeof(lines) / sizeof(lines[0]), SSD1306_HEIGHT, false);
#else
    (void)qr_text;
    const char* lines[] = {"Wi-Fi setup", "Browse to", addr};
    draw_text_lines(lines, sizeof(lines) / sizeof(lines[0]), 0, true);
#endif
    ui_flush();
}

void ui_show_message(const char* line1, const char* line2) {
    if (ssd1306_addr == 0) return;
    begin_screen(ui_screen::other);
    const char* lines[] = {line1, line2};
    size16 area;
    const int lh = text_font.line_height();
    int y = (SSD1306_HEIGHT - 2 * lh) / 2;
    for (const char* l : lines) {
        text_info ti(l, text_font);
        text_font.measure((uint16_t)-1, ti, &area);
        rect16 bnds = area.bounds().center_horizontal(frame_buffer.bounds()).offset(0, y);
        draw::text(frame_buffer, bnds, ti, frame_color_t::white);
        y += lh;
    }
    ui_flush();
}

void ui_init() {
    Wire.begin(0,2);
    Wire.setClock(UI_I2C_CLOCK);
retry:
    Wire.beginTransmission(0x3C);
    uint8_t len = pgm_read_byte(ssd1306_init);
    const uint8_t *p = ssd1306_init + 1;
    while (len--)
    {
        Wire.write(0x00);
        Wire.write(pgm_read_byte(p++));
        uint8_t arglen = pgm_read_byte(p++);
        while (arglen--)
            Wire.write(pgm_read_byte(p++));
    }
    uint8_t err = Wire.endTransmission();
    if(err==2) {
        if(ssd1306_addr==0x3c) {
            ssd1306_addr = 0x3d;
            goto retry;
        }
    }
    if(err==0) {
        text_font.initialize();
#if SSD1306_HEIGHT == 64
        small_font.initialize();
#endif
    } else {
        ssd1306_addr = 0;
    }
}
#else
// PC build: no display. The portal screens are printed to the console instead,
// QR code included (light modules as blocks, so it scans off a dark terminal).
#include <stdio.h>

static void print_qr(const char* text) {
    static uint8_t buf[qr_code::sizeof_buffer(qr_code::MAX_VERSION)];
    qr_code::code c;
    if (qr_layout(text, 64, buf, &c) == 0) {
        return;
    }
    const int q = 2;  // quiet zone, in modules
    const int n = c.size + 2 * q;
    // two module rows per text line, using half blocks
    for (int y = 0; y < n; y += 2) {
        for (int x = 0; x < n; ++x) {
            bool top = !qr_code::point(&c, x - q, y - q);      // light?
            bool bot = y + 1 >= n || !qr_code::point(&c, x - q, y + 1 - q);
            fputs(top ? (bot ? "\xe2\x96\x88" : "\xe2\x96\x80") : (bot ? "\xe2\x96\x84" : " "), stdout);
        }
        fputc('\n', stdout);
    }
    fflush(stdout);
}

void ui_init() {
}
void ui_update(const web_status_t& status, const char* host_str)
{
    (void)status;
    (void)host_str;
}
bool ui_present() {
    return false;
}
bool ui_can_show_qr() {
    return false;
}
void ui_show_portal_join(const char* qr_text, const char* ssid, const char* pass, const char* url) {
    printf("ui: [join] Wi-Fi \"%s\" password \"%s\", then %s (QR: %s)\n", ssid, pass, url, qr_text);
    print_qr(qr_text);
}
void ui_show_portal_open(const char* qr_text, const char* url) {
    printf("ui: [open] %s\n", url);
    print_qr(qr_text);
}
void ui_show_message(const char* line1, const char* line2) {
    printf("ui: %s / %s\n", line1, line2);
}
#endif
