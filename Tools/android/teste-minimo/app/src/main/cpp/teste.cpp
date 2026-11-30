// Biblioteca nativa do teste: prova que NDK + CMake + Clang + C++20 funcionam.
#include <jni.h>
#include <android/log.h>

#include <cstdio>
#include <string>

extern "C" JNIEXPORT jstring JNICALL
Java_com_vertex_teste_MainActivity_textoDoCpp(JNIEnv* env, jclass)
{
#if defined(__aarch64__)
    const char* abi = "arm64-v8a";
#elif defined(__x86_64__)
    const char* abi = "x86_64";
#else
    const char* abi = "outra";
#endif
    char buffer[256];
    std::snprintf(buffer, sizeof(buffer), "Vertex Engine\nC++ funcionando no Android\nABI: %s\nClang %d.%d\nAPI minima: %d",
                  abi, __clang_major__, __clang_minor__, __ANDROID_MIN_SDK_VERSION__);
    const std::string texto = buffer;
    __android_log_print(ANDROID_LOG_INFO, "VertexTeste", "%s", texto.c_str());
    return env->NewStringUTF(texto.c_str());
}
