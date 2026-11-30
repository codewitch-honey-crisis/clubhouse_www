#include <ui.hpp>
#ifdef ESP8266
#include <Wire.h>
#include <gfx.h>
#define BM_6X8_IMPLEMENTATION
#include "bm_6x8.h"
#define FONT_NAME bm_6x8
using namespace gfx;
using frame_buffer_t = gfx::bitmap<gfx::gsc_pixel<1>>;
using frame_color_t = gfx::color<frame_buffer_t::pixel_type>;

static const uint8_t ssd1306_init[] PROGMEM = {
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
static constexpr const gfx::size16 frame_buffer_size(128,64);
static uint8_t frame_buffer_data[frame_buffer_t::sizeof_buffer(frame_buffer_size)];
static frame_buffer_t frame_buffer(frame_buffer_size,frame_buffer_data);
static const_buffer_stream text_font_stream(FONT_NAME,sizeof(FONT_NAME));
static win_font text_font(text_font_stream);
void ui_update(const web_status_t& status, const char* host)
{
    const uint8_t *data = (const uint8_t*)frame_buffer_data;
    Wire.beginTransmission(0x3C);

    Wire.write(0x00);
    Wire.write(0x22);
    Wire.write(0x00);
    Wire.write(0xFF);

    Wire.write(0x00);
    Wire.write(0x21);
    Wire.write(0x00);
    Wire.write(0x7F);

    Wire.endTransmission();
    size16 txtarea;
    text_info txtinf("Connecting...", text_font);
    frame_buffer.clear(frame_buffer.bounds());
    if(host[0]=='\0') {
        text_font.measure((uint16_t)-1,txtinf,&txtarea);
        rect16 bnds = txtarea.bounds().center(frame_buffer.bounds());
        draw::text(frame_buffer,bnds,txtinf,frame_color_t::white);
    } else {
        txtinf.text_sz(host);
        text_font.measure((uint16_t)-1,txtinf,&txtarea);
        rect16 bnds = txtarea.bounds().center_horizontal(frame_buffer.bounds());
        draw::text(frame_buffer,bnds,txtinf,frame_color_t::white);
        char tmp[32];
        const int hours = status.uptime_seconds / 3600;
        const int minutes = (status.uptime_seconds % 3600) / 60;
        const int seconds = status.uptime_seconds % 60;
        snprintf(tmp,sizeof(tmp),"Uptime: %02d:%02d:%02d",hours,minutes,seconds);
        txtinf.text_sz(tmp);
        text_font.measure((uint16_t)-1,txtinf,&txtarea);
        bnds = txtarea.bounds().center_horizontal(frame_buffer.bounds());
        bnds.offset_inplace(0,10);
        draw::text(frame_buffer,bnds,txtinf,frame_color_t::white);
        snprintf(tmp,sizeof(tmp),"Free: %0.2fKB",status.free_bytes/1024.f);
        txtinf.text_sz(tmp);
        text_font.measure((uint16_t)-1,txtinf,&txtarea);
        bnds = txtarea.bounds().center_horizontal(frame_buffer.bounds());
        bnds.offset_inplace(0,20);
        draw::text(frame_buffer,bnds,txtinf,frame_color_t::white);
    }
    const int WIDTH_BYTES = 128 / 8;   // 16 bytes per bitmap row
    size_t rem = I2C_BUFFER_LENGTH - 1;
    Wire.beginTransmission(0x3C);
    Wire.write(0x40);

    for (int page = 0; page < 8; ++page)            // 8 pages of 8 rows each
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
                    Wire.beginTransmission(0x3C);
                    Wire.write(0x40);
                }
            }
        }
    }
    Wire.endTransmission();
}

void ui_init() {
    Wire.begin(0,2);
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
    Wire.endTransmission();
    text_font.initialize();
}
#else 
void ui_init() {
}
void ui_update(const web_status_t& status, const char* host_str)
{
}
#endif