package com.khasinski.rageracer;

import org.libsdl.app.SDLActivity;

/**
 * SDL is linked into libmain.so, so the loader must not also open libSDL3.so.
 * A .cue, .bin, or .chd belongs in the app external files directory, or in
 * one folder directly under it.
 */
public class RageRacerActivity extends SDLActivity {
    public java.io.InputStream openPackStream(String url) throws java.io.IOException {
        java.net.HttpURLConnection connection =
            (java.net.HttpURLConnection) new java.net.URL(url).openConnection();
        connection.setInstanceFollowRedirects(false);
        connection.setConnectTimeout(10000);
        connection.setReadTimeout(60000);
        try {
            if (connection.getResponseCode() != 200) throw new java.io.IOException("Pack server unavailable");
            return new java.io.FilterInputStream(connection.getInputStream()) {
                @Override public void close() throws java.io.IOException {
                    try { super.close(); } finally { connection.disconnect(); }
                }
            };
        } catch (java.io.IOException failure) {
            connection.disconnect();
            throw failure;
        }
    }

    @Override

    protected String[] getLibraries() {
        return new String[] { "main" };
    }
}
