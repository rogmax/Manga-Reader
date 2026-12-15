#include "image_plugin.h"
#include "anim_stream.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <jxl/decode.h>
#include <jxl/decode_cxx.h>
#include <jxl/resizable_parallel_runner.h>
#include <jxl/resizable_parallel_runner_cxx.h>

#if defined(_WIN32)
#include <windows.h>
static FILE *abrir_archivo_utf8(const char *filepath)
{
    int wlen = MultiByteToWideChar(CP_UTF8, 0, filepath, -1, NULL, 0);
    if (wlen <= 0)
        return nullptr;
    wchar_t *wpath = (wchar_t *)malloc((size_t)wlen * sizeof(wchar_t));
    if (!wpath)
        return nullptr;
    MultiByteToWideChar(CP_UTF8, 0, filepath, -1, wpath, wlen);
    FILE *fp = _wfopen(wpath, L"rb");
    free(wpath);
    return fp;
}
#else
static FILE *abrir_archivo_utf8(const char *filepath)
{
    return fopen(filepath, "rb");
}
#endif

// =========================================================================
// Contexto y callbacks de streaming animado para libjxl
// =========================================================================
struct JxlStreamCtx
{
    uint8_t *raw_data;
    size_t raw_size;
    JxlResizableParallelRunnerPtr runner;
    JxlDecoderPtr dec;
    JxlBasicInfo info;
    int width;
    int height;
    bool input_set;
};

static bool jxl_setup_decoder_for_stream(JxlStreamCtx *j)
{
    if (JXL_DEC_SUCCESS != JxlDecoderSubscribeEvents(
                               j->dec.get(),
                               JXL_DEC_BASIC_INFO | JXL_DEC_FRAME | JXL_DEC_FULL_IMAGE))
    {
        return false;
    }
    if (JXL_DEC_SUCCESS != JxlDecoderSetParallelRunner(
                               j->dec.get(),
                               JxlResizableParallelRunner,
                               j->runner.get()))
    {
        return false;
    }
    if (JXL_DEC_SUCCESS != JxlDecoderSetInput(j->dec.get(), j->raw_data, j->raw_size))
    {
        return false;
    }
    JxlDecoderCloseInput(j->dec.get());
    j->input_set = true;
    return true;
}

static bool jxl_cb_next_frame(void *ctx, uint8_t *out_rgba, int pitch, int *out_delay_ms)
{
    JxlStreamCtx *j = static_cast<JxlStreamCtx *>(ctx);
    if (!j || !j->dec || !j->input_set)
        return false;

    JxlPixelFormat format = {4, JXL_TYPE_UINT8, JXL_NATIVE_ENDIAN, static_cast<size_t>(pitch)};
    JxlFrameHeader frame_header;
    memset(&frame_header, 0, sizeof(frame_header));
    bool got_frame_header = false;

    for (;;)
    {
        JxlDecoderStatus status = JxlDecoderProcessInput(j->dec.get());

        if (status == JXL_DEC_ERROR || status == JXL_DEC_NEED_MORE_INPUT)
        {
            return false;
        }
        else if (status == JXL_DEC_BASIC_INFO)
        {
            if (JXL_DEC_SUCCESS != JxlDecoderGetBasicInfo(j->dec.get(), &j->info))
                return false;
        }
        else if (status == JXL_DEC_FRAME)
        {
            if (JXL_DEC_SUCCESS == JxlDecoderGetFrameHeader(j->dec.get(), &frame_header))
            {
                got_frame_header = true;
            }
        }
        else if (status == JXL_DEC_NEED_IMAGE_OUT_BUFFER)
        {
            size_t buffer_size = static_cast<size_t>(j->height) * static_cast<size_t>(pitch);
            if (JXL_DEC_SUCCESS != JxlDecoderSetImageOutBuffer(
                                       j->dec.get(), &format, out_rgba, buffer_size))
            {
                return false;
            }
        }
        else if (status == JXL_DEC_FULL_IMAGE)
        {
            int delay_ms = 100;
            if (got_frame_header && j->info.have_animation && j->info.animation.tps_numerator > 0)
            {
                uint64_t num = static_cast<uint64_t>(frame_header.duration) * 1000ULL *
                               static_cast<uint64_t>(j->info.animation.tps_denominator);
                int calc = static_cast<int>(num / static_cast<uint64_t>(j->info.animation.tps_numerator));
                delay_ms = (calc >= 10) ? calc : 100;
            }
            *out_delay_ms = delay_ms;
            return true;
        }
        else if (status == JXL_DEC_SUCCESS)
        {
            // Fin de todos los fotogramas -> anim_stream llamará a reset()
            return false;
        }
    }
}

static void jxl_cb_reset(void *ctx)
{
    JxlStreamCtx *j = static_cast<JxlStreamCtx *>(ctx);
    if (!j || !j->dec)
        return;

    JxlDecoderReset(j->dec.get());
    j->input_set = false;
    jxl_setup_decoder_for_stream(j);
}

static void jxl_cb_destroy(void *ctx)
{
    JxlStreamCtx *j = static_cast<JxlStreamCtx *>(ctx);
    if (!j)
        return;
    free(j->raw_data);
    delete j;
}

extern "C"
{

    PLUGIN_EXPORT const char *plugin_get_extensions(void)
    {
        return "jxl";
    }

    PLUGIN_EXPORT bool plugin_decode_memory(const uint8_t *data, size_t size, ImageBuffer *out_buffer)
    {
        if (!data || size == 0 || !out_buffer)
            return false;

        JxlSignature sig = JxlSignatureCheck(data, size);
        if (sig != JXL_SIG_CODESTREAM && sig != JXL_SIG_CONTAINER)
        {
            return false;
        }
        auto runner = JxlResizableParallelRunnerMake(nullptr);
        auto dec = JxlDecoderMake(nullptr);

        if (JXL_DEC_SUCCESS != JxlDecoderSubscribeEvents(dec.get(), JXL_DEC_BASIC_INFO | JXL_DEC_FULL_IMAGE))
        {
            fprintf(stderr, "[JXL ERROR] Fallo al suscribir eventos\n");
            return false;
        }
        if (JXL_DEC_SUCCESS != JxlDecoderSetParallelRunner(dec.get(), JxlResizableParallelRunner, runner.get()))
        {
            fprintf(stderr, "[JXL ERROR] Fallo al configurar parallel runner\n");
            return false;
        }

        JxlBasicInfo info;
        memset(&info, 0, sizeof(info));
        JxlPixelFormat format = {4, JXL_TYPE_UINT8, JXL_NATIVE_ENDIAN, 0};

        uint8_t *pixels = nullptr;
        int width = 0, height = 0, pitch = 0;

        if (JXL_DEC_SUCCESS != JxlDecoderSetInput(dec.get(), data, size))
        {
            fprintf(stderr, "[JXL ERROR] JxlDecoderSetInput fallo\n");
            return false;
        }
        JxlDecoderCloseInput(dec.get());

        for (;;)
        {
            JxlDecoderStatus status = JxlDecoderProcessInput(dec.get());

            if (status == JXL_DEC_ERROR)
            {
                fprintf(stderr, "[JXL ERROR] Error interno decodificando stream JXL\n");
                free(pixels);
                return false;
            }
            else if (status == JXL_DEC_NEED_MORE_INPUT)
            {
                fprintf(stderr, "[JXL ERROR] Stream JXL incompleto o truncado\n");
                free(pixels);
                return false;
            }
            else if (status == JXL_DEC_BASIC_INFO)
            {
                if (JXL_DEC_SUCCESS != JxlDecoderGetBasicInfo(dec.get(), &info))
                {
                    fprintf(stderr, "[JXL ERROR] No se pudo leer BasicInfo\n");
                    return false;
                }
                width = (int)info.xsize;
                height = (int)info.ysize;
                pitch = width * 4;
                JxlResizableParallelRunnerSetThreads(
                    runner.get(),
                    JxlResizableParallelRunnerSuggestThreads(info.xsize, info.ysize));
            }
            else if (status == JXL_DEC_NEED_IMAGE_OUT_BUFFER)
            {
                size_t buffer_size = 0;
                if (JXL_DEC_SUCCESS != JxlDecoderImageOutBufferSize(dec.get(), &format, &buffer_size))
                {
                    fprintf(stderr, "[JXL ERROR] ImageOutBufferSize fallo\n");
                    return false;
                }
                pixels = (uint8_t *)malloc(buffer_size);
                if (!pixels)
                    return false;

                if (JXL_DEC_SUCCESS != JxlDecoderSetImageOutBuffer(dec.get(), &format, pixels, buffer_size))
                {
                    fprintf(stderr, "[JXL ERROR] SetImageOutBuffer fallo\n");
                    free(pixels);
                    return false;
                }
            }
            else if (status == JXL_DEC_FULL_IMAGE)
            {
                break;
            }
            else if (status == JXL_DEC_SUCCESS)
            {
                break;
            }
        }

        if (!pixels || width <= 0 || height <= 0)
        {
            free(pixels);
            return false;
        }

        out_buffer->pixels = pixels;
        out_buffer->width = width;
        out_buffer->height = height;
        out_buffer->pitch = pitch;
        return true;
    }

    PLUGIN_EXPORT bool plugin_decode(const char *filepath, ImageBuffer *out_buffer)
    {
        if (!filepath || !out_buffer)
            return false;
        FILE *fp = abrir_archivo_utf8(filepath);
        if (!fp)
            return false;

        fseek(fp, 0, SEEK_END);
        long fsize = ftell(fp);
        rewind(fp);

        if (fsize <= 0)
        {
            fclose(fp);
            return false;
        }

        uint8_t *buf = (uint8_t *)malloc((size_t)fsize);
        if (!buf)
        {
            fclose(fp);
            return false;
        }

        size_t read_bytes = fread(buf, 1, (size_t)fsize, fp);
        fclose(fp);

        bool ok = (read_bytes == (size_t)fsize) && plugin_decode_memory(buf, (size_t)fsize, out_buffer);
        free(buf);
        return ok;
    }

    PLUGIN_EXPORT void plugin_free(ImageBuffer *buffer)
    {
        if (buffer && buffer->pixels)
        {
            free(buffer->pixels);
            buffer->pixels = nullptr;
            buffer->width = 0;
            buffer->height = 0;
            buffer->pitch = 0;
        }
    }

    PLUGIN_EXPORT AnimStreamPlayer *plugin_open_stream(const AnimStreamAPI *api, const uint8_t *data, size_t size)
    {
        if (!api || !api->create || !data || size == 0)
            return nullptr;

        JxlSignature sig = JxlSignatureCheck(data, size);
        if (sig != JXL_SIG_CODESTREAM && sig != JXL_SIG_CONTAINER)
            return nullptr;

        // Sondeo rápido para comprobar si have_animation == JXL_TRUE antes de reservar buffers
        auto probe_dec = JxlDecoderMake(nullptr);
        if (JXL_DEC_SUCCESS != JxlDecoderSubscribeEvents(probe_dec.get(), JXL_DEC_BASIC_INFO))
            return nullptr;
        JxlDecoderSetInput(probe_dec.get(), data, size);
        JxlDecoderCloseInput(probe_dec.get());
        JxlBasicInfo info;
        memset(&info, 0, sizeof(info));
        bool has_info = false;
        for (;;)
        {
            JxlDecoderStatus st = JxlDecoderProcessInput(probe_dec.get());
            if (st == JXL_DEC_BASIC_INFO)
            {
                if (JXL_DEC_SUCCESS == JxlDecoderGetBasicInfo(probe_dec.get(), &info))
                    has_info = true;
                break;
            }
            else if (st == JXL_DEC_ERROR || st == JXL_DEC_NEED_MORE_INPUT || st == JXL_DEC_SUCCESS)
            {
                break;
            }
        }
        // Si no tiene animación, retorna nullptr para usar el flujo estático normal
        if (!has_info || !info.have_animation || info.xsize == 0 || info.ysize == 0)
            return nullptr;
        JxlStreamCtx *ctx = new JxlStreamCtx();
        ctx->raw_data = static_cast<uint8_t *>(malloc(size));
        if (!ctx->raw_data)
        {
            delete ctx;
            return nullptr;
        }
        memcpy(ctx->raw_data, data, size);
        ctx->raw_size = size;
        ctx->info = info;
        ctx->width = static_cast<int>(info.xsize);
        ctx->height = static_cast<int>(info.ysize);
        ctx->runner = JxlResizableParallelRunnerMake(nullptr);
        ctx->dec = JxlDecoderMake(nullptr);
        JxlResizableParallelRunnerSetThreads(
            ctx->runner.get(),
            JxlResizableParallelRunnerSuggestThreads(info.xsize, info.ysize));
        if (!jxl_setup_decoder_for_stream(ctx))
        {
            jxl_cb_destroy(ctx);
            return nullptr;
        }
        AnimDecoderCallbacks cbs = {
            .decoder_ctx = ctx,
            .next_frame = jxl_cb_next_frame,
            .reset = jxl_cb_reset,
            .destroy = jxl_cb_destroy};
        return api->create(ctx->width, ctx->height, cbs);
    }
} // extern "C"