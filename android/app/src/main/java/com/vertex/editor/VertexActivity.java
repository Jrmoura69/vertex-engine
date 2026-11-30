package com.vertex.editor;

import org.libsdl.app.SDLActivity;

/**
 * App Android do Vertex Editor. O SDL cuida da janela, do toque, do teclado
 * e do OpenGL ES; o editor inteiro roda em C++ na libmain.so.
 */
public class VertexActivity extends SDLActivity {
    @Override
    protected String[] getLibraries() {
        return new String[] {
            "c++_shared",
            "SDL3",
            "SDL3_image",
            "main"
        };
    }
}
