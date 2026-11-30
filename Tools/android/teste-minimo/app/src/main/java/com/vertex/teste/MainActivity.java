package com.vertex.teste;

import android.app.Activity;
import android.os.Bundle;
import android.widget.TextView;

// Tela unica: mostra o texto que vem do C++ (libvertexteste.so).
public class MainActivity extends Activity {
    static {
        System.loadLibrary("vertexteste");
    }

    private static native String textoDoCpp();

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        TextView texto = new TextView(this);
        texto.setTextSize(22f);
        texto.setPadding(48, 96, 48, 48);
        texto.setText(textoDoCpp());
        setContentView(texto);
    }
}
