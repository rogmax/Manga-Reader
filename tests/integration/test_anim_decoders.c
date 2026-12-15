// tests/integration/test_anim_decoders.c
#include "unity.h"
#include "fff.h"
#include "core/plugin_manager.h"
#include <SDL3/SDL.h>
#include <webp/encode.h>
#include <webp/mux.h>
#include <avif/avif.h>
#include <jxl/encode.h>
#include <stdlib.h>
#include <string.h>

DEFINE_FFF_GLOBALS;
FAKE_VALUE_FUNC(const char *, mock_SDL_GetBasePath);

// GIF89a válido de 1x1 px, 2 fotogramas (Frame 0 = Rojo 100ms, Frame 1 = Verde 100ms, Loop infinito)
static const uint8_t SAMPLE_ANIM_GIF[] = {
    'G', 'I', 'F', '8', '9', 'a',
    0x01, 0x00, 0x01, 0x00, 0x80, 0x00, 0x00,
    0xFF, 0x00, 0x00, 0x00, 0xFF, 0x00,
    0x21, 0xFF, 0x0B, 'N', 'E', 'T', 'S', 'C', 'A', 'P', 'E', '2', '.', '0', 0x03, 0x01, 0x00, 0x00, 0x00,
    0x21, 0xF9, 0x04, 0x00, 0x0A, 0x00, 0xFF, 0x00,
    0x2C, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x01, 0x00, 0x00,
    0x02, 0x02, 0x44, 0x01, 0x00,
    0x21, 0xF9, 0x04, 0x00, 0x0A, 0x00, 0xFF, 0x00,
    0x2C, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x01, 0x00, 0x00,
    0x02, 0x02, 0x4C, 0x01, 0x00,
    0x3B};

static PluginManager g_pm;

void setUp(void)
{
    RESET_FAKE(mock_SDL_GetBasePath);
    mock_SDL_GetBasePath_fake.return_val = TEST_PLUGINS_BASE_DIR;
}

void tearDown(void) {}

// =========================================================================
// Constructores sintéticos en RAM (WebP, AVIF, JXL)
// =========================================================================

static bool build_valid_anim_webp(WebPData *out_data)
{
    WebPDataInit(out_data);

    WebPAnimEncoderOptions enc_opts;
    WebPAnimEncoderOptionsInit(&enc_opts);
    WebPAnimEncoder *enc = WebPAnimEncoderNew(1, 1, &enc_opts);
    if (!enc)
        return false;

    WebPConfig cfg;
    WebPConfigInit(&cfg);
    cfg.lossless = 1;

    WebPPicture pic;
    WebPPictureInit(&pic);
    pic.use_argb = 1;
    pic.width = 1;
    pic.height = 1;
    if (!WebPPictureAlloc(&pic))
    {
        WebPAnimEncoderDelete(enc);
        return false;
    }

    pic.argb[0] = 0xFFFF0000; // Frame 0: Rojo
    WebPAnimEncoderAdd(enc, &pic, 0, &cfg);

    pic.argb[0] = 0xFF0000FF; // Frame 1: Azul
    WebPAnimEncoderAdd(enc, &pic, 100, &cfg);

    WebPAnimEncoderAdd(enc, NULL, 200, NULL);

    bool ok = WebPAnimEncoderAssemble(enc, out_data);
    WebPPictureFree(&pic);
    WebPAnimEncoderDelete(enc);
    return ok;
}

static bool build_valid_anim_avif(avifRWData *out_data)
{
    memset(out_data, 0, sizeof(avifRWData));

    avifEncoder *encoder = avifEncoderCreate();
    if (!encoder)
        return false;
    encoder->timescale = 1000;
    encoder->speed = AVIF_SPEED_FASTEST;

    avifImage *img = avifImageCreate(2, 2, 8, AVIF_PIXEL_FORMAT_YUV444);
    if (!img)
    {
        avifEncoderDestroy(encoder);
        return false;
    }

    uint8_t pixels[2 * 2 * 4];
    avifRGBImage rgb;
    avifRGBImageSetDefaults(&rgb, img);
    rgb.format = AVIF_RGB_FORMAT_RGBA;
    rgb.depth = 8;
    rgb.pixels = pixels;
    rgb.rowBytes = 2 * 4;

    for (int i = 0; i < 4; i++)
    {
        pixels[i * 4 + 0] = 255;
        pixels[i * 4 + 1] = 0;
        pixels[i * 4 + 2] = 0;
        pixels[i * 4 + 3] = 255;
    }
    avifImageRGBToYUV(img, &rgb);
    avifEncoderAddImage(encoder, img, 100, AVIF_ADD_IMAGE_FLAG_NONE);

    for (int i = 0; i < 4; i++)
    {
        pixels[i * 4 + 0] = 0;
        pixels[i * 4 + 1] = 255;
        pixels[i * 4 + 2] = 0;
        pixels[i * 4 + 3] = 255;
    }
    avifImageRGBToYUV(img, &rgb);
    avifEncoderAddImage(encoder, img, 100, AVIF_ADD_IMAGE_FLAG_NONE);

    avifResult res = avifEncoderFinish(encoder, out_data);
    avifImageDestroy(img);
    avifEncoderDestroy(encoder);
    return (res == AVIF_RESULT_OK && out_data->size > 0);
}

static bool build_valid_anim_jxl(uint8_t **out_buf, size_t *out_size)
{
    *out_buf = NULL;
    *out_size = 0;

    JxlEncoder *enc = JxlEncoderCreate(NULL);
    if (!enc)
        return false;

    JxlBasicInfo basic_info;
    JxlEncoderInitBasicInfo(&basic_info);
    basic_info.xsize = 1;
    basic_info.ysize = 1;
    basic_info.bits_per_sample = 8;
    basic_info.num_color_channels = 3;
    basic_info.num_extra_channels = 1;
    basic_info.alpha_bits = 8;
    basic_info.uses_original_profile = JXL_TRUE;
    basic_info.have_animation = JXL_TRUE;
    basic_info.animation.tps_numerator = 1000; // 1 tick = 1 ms
    basic_info.animation.tps_denominator = 1;
    basic_info.animation.num_loops = 0;

    if (JxlEncoderSetBasicInfo(enc, &basic_info) != JXL_ENC_SUCCESS)
    {
        JxlEncoderDestroy(enc);
        return false;
    }

    JxlColorEncoding color_enc;
    JxlColorEncodingSetToSRGB(&color_enc, JXL_FALSE);
    JxlEncoderSetColorEncoding(enc, &color_enc);

    JxlEncoderFrameSettings *settings = JxlEncoderFrameSettingsCreate(enc, NULL);
    JxlEncoderSetFrameLossless(settings, JXL_TRUE);

    JxlPixelFormat fmt = {4, JXL_TYPE_UINT8, JXL_NATIVE_ENDIAN, 0};
    JxlFrameHeader fh;
    JxlEncoderInitFrameHeader(&fh);
    fh.duration = 100; // 100 ms

    // Frame 0: Rojo
    uint8_t frame0[4] = {255, 0, 0, 255};
    JxlEncoderSetFrameHeader(settings, &fh);
    JxlEncoderAddImageFrame(settings, &fmt, frame0, sizeof(frame0));

    // Frame 1: Azul
    uint8_t frame1[4] = {0, 0, 255, 255};
    JxlEncoderSetFrameHeader(settings, &fh);
    JxlEncoderAddImageFrame(settings, &fmt, frame1, sizeof(frame1));

    JxlEncoderCloseInput(enc);

    size_t cap = 4096;
    uint8_t *buf = (uint8_t *)malloc(cap);
    if (!buf)
    {
        JxlEncoderDestroy(enc);
        return false;
    }

    uint8_t *next_out = buf;
    size_t avail_out = cap;
    for (;;)
    {
        JxlEncoderStatus st = JxlEncoderProcessOutput(enc, &next_out, &avail_out);
        if (st == JXL_ENC_NEED_MORE_OUTPUT)
        {
            size_t offset = (size_t)(next_out - buf);
            cap *= 2;
            uint8_t *tmp = (uint8_t *)realloc(buf, cap);
            if (!tmp)
            {
                free(buf);
                JxlEncoderDestroy(enc);
                return false;
            }
            buf = tmp;
            next_out = buf + offset;
            avail_out = cap - offset;
        }
        else if (st == JXL_ENC_SUCCESS)
        {
            *out_buf = buf;
            *out_size = (size_t)(next_out - buf);
            JxlEncoderDestroy(enc);
            return true;
        }
        else
        {
            free(buf);
            JxlEncoderDestroy(enc);
            return false;
        }
    }
}

// =========================================================================
// Casos de prueba
// =========================================================================

void test_gif_decoder_static_and_animated_stream(void)
{
    TEST_ASSERT_NOT_NULL_MESSAGE(g_pm.anim_api, "anim_stream no fue cargado por PluginManager");

    SDL_Window *win = SDL_CreateWindow("test", 16, 16, SDL_WINDOW_HIDDEN);
    SDL_Renderer *renderer = SDL_CreateRenderer(win, NULL);

    int w = 0, h = 0;
    SDL_Texture *tex = plugin_manager_load_texture_from_memory(
        &g_pm, renderer, "test.gif", SAMPLE_ANIM_GIF, sizeof(SAMPLE_ANIM_GIF), &w, &h);
    TEST_ASSERT_NOT_NULL(tex);
    TEST_ASSERT_EQUAL_INT(1, w);
    TEST_ASSERT_EQUAL_INT(1, h);
    SDL_DestroyTexture(tex);

    AnimStreamPlayer *stream = plugin_manager_open_stream_from_memory(
        &g_pm, "test.gif", SAMPLE_ANIM_GIF, sizeof(SAMPLE_ANIM_GIF));
    TEST_ASSERT_NOT_NULL_MESSAGE(stream, "decoder_gif no abrio el stream animado");

    ImageBuffer frame = {0};
    TEST_ASSERT_TRUE(g_pm.anim_api->update(stream, 0, &frame));
    TEST_ASSERT_EQUAL_UINT8(255, frame.pixels[0]); // Frame 0: Rojo
    TEST_ASSERT_EQUAL_UINT8(0, frame.pixels[1]);

    TEST_ASSERT_TRUE(g_pm.anim_api->update(stream, 100, &frame));
    TEST_ASSERT_EQUAL_UINT8(0, frame.pixels[0]); // Frame 1: Verde
    TEST_ASSERT_EQUAL_UINT8(255, frame.pixels[1]);

    g_pm.anim_api->destroy(stream);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(win);
}

void test_webp_decoder_animated_stream(void)
{
    TEST_ASSERT_NOT_NULL(g_pm.anim_api);

    WebPData webp_data;
    TEST_ASSERT_TRUE_MESSAGE(build_valid_anim_webp(&webp_data), "Fallo creando WebP de prueba");

    AnimStreamPlayer *stream = plugin_manager_open_stream_from_memory(
        &g_pm, "test.webp", webp_data.bytes, webp_data.size);
    TEST_ASSERT_NOT_NULL_MESSAGE(stream, "decoder_webp no abrio el stream animado");

    int w = 0, h = 0;
    g_pm.anim_api->get_size(stream, &w, &h);
    TEST_ASSERT_EQUAL_INT(1, w);
    TEST_ASSERT_EQUAL_INT(1, h);

    ImageBuffer frame = {0};
    TEST_ASSERT_TRUE(g_pm.anim_api->update(stream, 0, &frame));
    TEST_ASSERT_EQUAL_UINT8(255, frame.pixels[0]); // Frame 0: Rojo
    TEST_ASSERT_EQUAL_UINT8(0, frame.pixels[2]);

    TEST_ASSERT_TRUE(g_pm.anim_api->update(stream, 100, &frame));
    TEST_ASSERT_EQUAL_UINT8(0, frame.pixels[0]); // Frame 1: Azul
    TEST_ASSERT_EQUAL_UINT8(255, frame.pixels[2]);

    g_pm.anim_api->destroy(stream);
    WebPDataClear(&webp_data);
}

void test_avif_decoder_animated_stream(void)
{
    TEST_ASSERT_NOT_NULL(g_pm.anim_api);

    avifRWData avif_data;
    TEST_ASSERT_TRUE_MESSAGE(build_valid_anim_avif(&avif_data), "Fallo creando AVIF de prueba");

    AnimStreamPlayer *stream = plugin_manager_open_stream_from_memory(
        &g_pm, "test.avif", avif_data.data, avif_data.size);
    TEST_ASSERT_NOT_NULL_MESSAGE(stream, "decoder_avif no abrio el stream animado");

    int w = 0, h = 0;
    g_pm.anim_api->get_size(stream, &w, &h);
    TEST_ASSERT_EQUAL_INT(2, w);
    TEST_ASSERT_EQUAL_INT(2, h);

    ImageBuffer frame = {0};
    TEST_ASSERT_TRUE(g_pm.anim_api->update(stream, 0, &frame));
    TEST_ASSERT_TRUE(frame.pixels[0] > 200); // Frame 0: Rojo
    TEST_ASSERT_TRUE(frame.pixels[1] < 50);

    TEST_ASSERT_TRUE(g_pm.anim_api->update(stream, 100, &frame));
    TEST_ASSERT_TRUE(frame.pixels[0] < 50); // Frame 1: Verde
    TEST_ASSERT_TRUE(frame.pixels[1] > 200);

    g_pm.anim_api->destroy(stream);
    avifRWDataFree(&avif_data);
}

void test_jxl_decoder_animated_stream(void)
{
    TEST_ASSERT_NOT_NULL(g_pm.anim_api);
    uint8_t *jxl_buf = NULL;
    size_t jxl_size = 0;
    TEST_ASSERT_TRUE_MESSAGE(build_valid_anim_jxl(&jxl_buf, &jxl_size), "Fallo creando JXL de prueba");
    AnimStreamPlayer *stream = plugin_manager_open_stream_from_memory(
        &g_pm, "test.jxl", jxl_buf, jxl_size);
    TEST_ASSERT_NOT_NULL_MESSAGE(stream, "decoder_jxl no abrio el stream animado");
    int w = 0, h = 0;
    g_pm.anim_api->get_size(stream, &w, &h);
    TEST_ASSERT_EQUAL_INT(1, w);
    TEST_ASSERT_EQUAL_INT(1, h);
    ImageBuffer frame = {0};
    TEST_ASSERT_TRUE(g_pm.anim_api->update(stream, 0, &frame));
    TEST_ASSERT_EQUAL_UINT8(255, frame.pixels[0]); // Frame 0: Rojo
    TEST_ASSERT_EQUAL_UINT8(0, frame.pixels[2]);
    TEST_ASSERT_TRUE(g_pm.anim_api->update(stream, 100, &frame));
    TEST_ASSERT_EQUAL_UINT8(0, frame.pixels[0]); // Frame 1: Azul
    TEST_ASSERT_EQUAL_UINT8(255, frame.pixels[2]);
    g_pm.anim_api->destroy(stream);
    free(jxl_buf);
}
int main(void)
{
    SDL_Init(SDL_INIT_VIDEO);
    mock_SDL_GetBasePath_fake.return_val = TEST_PLUGINS_BASE_DIR;
    plugin_manager_init(&g_pm);
    UNITY_BEGIN();
    RUN_TEST(test_gif_decoder_static_and_animated_stream);
    RUN_TEST(test_webp_decoder_animated_stream);
    RUN_TEST(test_avif_decoder_animated_stream);
    RUN_TEST(test_jxl_decoder_animated_stream);
    int res = UNITY_END();
    plugin_manager_destroy(&g_pm);
    SDL_Quit();
    return res;
}