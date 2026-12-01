#include "image_plugin.h"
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

} // extern "C"
