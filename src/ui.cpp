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
    0x81, 1, 0x7F,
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
    0x81, 1, 0x7F,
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

// sends the frame buffer to the display
static void ui_flush()
{
    const uint8_t *data = (const uint8_t*)frame_buffer_data;
    Wire.beginTransmission(ssd1306_addr);

    Wire.write(0x00);
    Wire.write(0x22);
    Wire.write(0x00);
    Wire.write(SSD1306_HEIGHT / 8 - 1);   // 3 for 32 rows, 7 for 64


    Wire.write(0x00);
    Wire.write(0x21);
    Wire.write(0x00);
    Wire.write(0x7F);

    Wire.endTransmission();
    const int WIDTH_BYTES = 128 / 8;   // 16 bytes per bitmap row
    size_t rem = I2C_BUFFER_LENGTH - 1;
    Wire.beginTransmission(ssd1306_addr);
    Wire.write(0x40);

    for (int page = 0; page < SSD1306_HEIGHT / 8; ++page)
    {
        const uint8_t *band = data + page * 8 * WIDTH_BYTES;
        for (int col = 0; col < WIDTH_BYTES; ++col) // 16 blocks of 8x8 pixels per page
        {
            // Grab the 8x8 block: 8 rows, same byte column
            uint8_t src[8];
            for (int r = 0; r < 8; ++r)
                src[r] = pgm_read_byte(band + r * WIDTH_BYTES + col);

            // Each of the 8 pixel columns in the block becomes one output byte
            for (int bit = 7; bit >= 0; --bit)      // MSB = leftmost pixel
            {
                uint8_t out = 0;
                for (int r = 0; r < 8; ++r)
                    out |= ((src[r] >> bit) & 1) << r;  // top row goes in the LSB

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
    }
    Wire.endTransmission();
}

void ui_update(const web_status_t& status, const char* host)
{
    if(ssd1306_addr == 0) return;
    size16 txtarea;
    text_info txtinf("Connecting...", text_font);
    frame_buffer.clear(frame_buffer.bounds());
    if(host[0]=='\0') {
        text_font.measure((uint16_t)-1,txtinf,&txtarea);
        rect16 bnds = txtarea.bounds().center(frame_buffer.bounds());
        draw::text(frame_buffer,bnds,txtinf,frame_color_t::white);
    } else {
#if SSD1306_HEIGHT == 64
        txtinf.text_sz(host);
        text_font.measure((uint16_t)-1,txtinf,&txtarea);
        int16_t txtwid = txtarea.width;
        txtarea.width += (1+icons_link.dimensions().width);
        txtarea.height = gfx::math::max_(txtarea.height,icons_height);
        rect16 bnds = txtarea.bounds().center_horizontal(frame_buffer.bounds());
        draw::icon(frame_buffer,bnds.point1(),icons_link,frame_color_t::white);
        uint16_t left = bnds.x1+icons_link.dimensions().width+1;
        draw::text(frame_buffer,rect16(left,bnds.y1,left+txtwid,bnds.y2),txtinf,frame_color_t::white);
        char tmp[32];
        const int hours = status.uptime_seconds / 3600;
        const int minutes = (status.uptime_seconds % 3600) / 60;
        const int seconds = status.uptime_seconds % 60;
        snprintf(tmp,sizeof(tmp),"%02d:%02d:%02d",hours,minutes,seconds);
        txtinf.text_sz(tmp);
        text_font.measure((uint16_t)-1,txtinf,&txtarea);
        txtwid = txtarea.width;
        txtarea.width += (1+icons_clock.dimensions().width);
        txtarea.height = gfx::math::max_(txtarea.height,icons_height);
        bnds = txtarea.bounds().center_horizontal(frame_buffer.bounds()).offset(0,bnds.y2+1);
        draw::icon(frame_buffer,bnds.point1(),icons_clock,frame_color_t::white);
        left = bnds.x1+icons_clock.dimensions().width+1;
        draw::text(frame_buffer,rect16(left,bnds.y1,left+txtwid,bnds.y2),txtinf,frame_color_t::white);
        snprintf(tmp,sizeof(tmp),"%0.2fKB",status.free_bytes/1024.f);
        txtinf.text_sz(tmp);
        text_font.measure((uint16_t)-1,txtinf,&txtarea);
        txtwid = txtarea.width;
        txtarea.width += (1+icons_memory.dimensions().width);
        txtarea.height = gfx::math::max_(txtarea.height,icons_height);
        bnds = txtarea.bounds().center_horizontal(frame_buffer.bounds()).offset(0,bnds.y2+1);
        draw::icon(frame_buffer,bnds.point1(),icons_memory,frame_color_t::white);
        left = bnds.x1+icons_memory.dimensions().width+1;
        draw::text(frame_buffer,rect16(left,bnds.y1,left+txtwid,bnds.y2),txtinf,frame_color_t::white);
        // open WebSocket connections
        snprintf(tmp,sizeof(tmp),"%u",(unsigned)status.ws_clients);
        txtinf.text_sz(tmp);
        text_font.measure((uint16_t)-1,txtinf,&txtarea);
        txtwid = txtarea.width;
        txtarea.width += (1+icons_plug.dimensions().width);
        txtarea.height = gfx::math::max_(txtarea.height,icons_height);
        bnds = txtarea.bounds().center_horizontal(frame_buffer.bounds()).offset(0,bnds.y2+1);
        draw::icon(frame_buffer,bnds.point1(),icons_plug,frame_color_t::white);
        left = bnds.x1+icons_plug.dimensions().width+1;
        draw::text(frame_buffer,rect16(left,bnds.y1,left+txtwid,bnds.y2),txtinf,frame_color_t::white);
        

#else
        txtinf.text_sz(host);
        text_font.measure((uint16_t)-1,txtinf,&txtarea);
        rect16 bnds = txtarea.bounds().center_horizontal(frame_buffer.bounds());
        draw::text(frame_buffer,bnds,txtinf,frame_color_t::white);
        char tmp[32];
        const int hours = status.uptime_seconds / 3600;
        const int minutes = (status.uptime_seconds % 3600) / 60;
        const int seconds = status.uptime_seconds % 60;
        snprintf(tmp,sizeof(tmp),"%02d:%02d:%02d",hours,minutes,seconds);
        txtinf.text_sz(tmp);
        text_font.measure((uint16_t)-1,txtinf,&txtarea);
        bnds = txtarea.bounds().center_horizontal(frame_buffer.bounds());
        bnds.offset_inplace(0,8);
        draw::text(frame_buffer,bnds,txtinf,frame_color_t::white);
        snprintf(tmp,sizeof(tmp),"%0.2fKB",status.free_bytes/1024.f);
        txtinf.text_sz(tmp);
        text_font.measure((uint16_t)-1,txtinf,&txtarea);
        bnds = txtarea.bounds().center_horizontal(frame_buffer.bounds());
        bnds.offset_inplace(0,16);
        draw::text(frame_buffer,bnds,txtinf,frame_color_t::white);
        snprintf(tmp,sizeof(tmp),"%u connected",(unsigned)status.ws_clients);
        txtinf.text_sz(tmp);
        text_font.measure((uint16_t)-1,txtinf,&txtarea);
        bnds = txtarea.bounds().center_horizontal(frame_buffer.bounds());
        bnds.offset_inplace(0,24);
        draw::text(frame_buffer,bnds,txtinf,frame_color_t::white);
#endif
    }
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
    frame_buffer.clear(frame_buffer.bounds());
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
    frame_buffer.clear(frame_buffer.bounds());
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
    frame_buffer.clear(frame_buffer.bounds());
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
