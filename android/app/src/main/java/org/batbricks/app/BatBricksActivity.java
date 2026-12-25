package org.batbricks.app;

import android.app.Activity;
import android.os.Bundle;
import android.util.Log;
import java.io.File;

/**
 * Android entrypoint for bat-bricks (arm64-v8a, Vulkan 1.1+).
 * Will subclass org.libsdl.app.SDLActivity once SDL3 Java/JNI AAR is wired in M2-M4.
 */
public class BatBricksActivity extends Activity {
    private static final String TAG = "BatBricks";

    static {
        System.loadLibrary("batbricks");
    }

    private native boolean nativeInitializeCore(String gameDir, String saveDir);
    private native void nativeShutdownCore();

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        File extFiles = getExternalFilesDir(null);
        File gameDir = new File(extFiles != null ? extFiles : getFilesDir(), "game");
        File saveDir = new File(getFilesDir(), "saves");
        if (!gameDir.exists()) {
            // Retail files must be supplied by the owner into Android/data/org.batbricks.app/files/game/
            Log.w(TAG, "Game directory missing: " + gameDir.getAbsolutePath());
        } else {
            boolean ok = nativeInitializeCore(gameDir.getAbsolutePath(), saveDir.getAbsolutePath());
            Log.i(TAG, "nativeInitializeCore=" + ok);
        }
    }

    @Override
    protected void onDestroy() {
        nativeShutdownCore();
        super.onDestroy();
    }
}
