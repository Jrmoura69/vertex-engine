package com.vertex.editor;

import org.libsdl.app.SDLActivity;

/**
 * App Android do Vertex Editor. O SDL cuida da janela, do toque, do teclado
 * e do OpenGL ES; o editor inteiro roda em C++ na libmain.so.
 */
public class VertexActivity extends SDLActivity {
    /**
     * Argumentos para o editor (os mesmos do PC), vindos do extra "vertex_args"
     * (ex.: o teste no emulador abre um projeto direto:
     * am start -n com.vertex.editor/.VertexActivity --es vertex_args "/caminho/projeto").
     */
    @Override
    protected String[] getArguments() {
        String args = getIntent() != null ? getIntent().getStringExtra("vertex_args") : null;
        if (args == null || args.trim().isEmpty()) {
            return new String[0];
        }
        return args.trim().split("\\s+");
    }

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
