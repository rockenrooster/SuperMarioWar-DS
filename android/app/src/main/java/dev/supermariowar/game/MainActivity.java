package dev.supermariowar.game;

import android.app.Activity;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.res.AssetFileDescriptor;
import android.graphics.Insets;
import android.hardware.input.InputManager;
import android.net.wifi.WifiManager;
import android.opengl.GLSurfaceView;
import android.os.Build;
import android.os.Bundle;
import android.os.ParcelFileDescriptor;
import android.provider.Settings;
import android.util.SparseIntArray;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowManager;

import java.io.IOException;
import java.util.ArrayList;
import java.util.List;

import javax.microedition.khronos.egl.EGLConfig;
import javax.microedition.khronos.opengles.GL10;

/** The window of the game: hands frames, touches and controllers to src/android/Main.cpp. */
public final class MainActivity extends Activity implements InputManager.InputDeviceListener {
    static { System.loadLibrary("supermariowar"); }

    static native void nativeInit(int fd, long offset, String folder, String name);
    static native void nativeSurface();
    static native void nativeResize(int width, int height, float density, int left, int top, int right, int bottom);
    static native boolean nativeFrame(long nanos);
    static native void nativeTouch(int action, int id, float x, float y);
    static native void nativeBack();
    static native void nativeControllers(int count);
    static native void nativeController(int which, int held);
    static native void nativeActive(boolean active);
    static native void nativeMusicDone(int serial);
    static native void nativeCommand(String words);
    static native void nativePeer(String address, int port, int listen);

    private static ParcelFileDescriptor pack;
    private static Music music;
    private GLSurfaceView view;
    private WifiManager.MulticastLock multicast;

    // Called by the game
    static void musicPlay(int serial, long offset, long length, boolean loop, int volume) { music.play(serial, offset, length, loop, volume); }
    static void musicControl(int what, int volume) { music.control(what, volume); }

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        try {
            if (pack == null) {
                // The pack lies uncompressed in the APK. The descriptor stays open as long as the process.
                AssetFileDescriptor asset = getAssets().openFd("smw.pak");
                pack = asset.getParcelFileDescriptor();
                music = new Music(pack.getFileDescriptor());
                nativeInit(pack.getFd(), asset.getStartOffset(), getFilesDir().getPath(), ownerName());
            }
        } catch (IOException e) {
            throw new IllegalStateException(e);
        }
        view = new GLSurfaceView(this);
        view.setEGLContextClientVersion(3);
        view.setEGLConfigChooser(8, 8, 8, 0, 0, 0);
        view.setPreserveEGLContextOnPause(true);
        view.setRenderer(new Frames());
        view.setFocusable(true);
        view.setOnApplyWindowInsetsListener((v, insets) -> { resized(); return insets; });
        setContentView(view);
        fullScreen();
        multicast = ((WifiManager) getApplicationContext().getSystemService(Context.WIFI_SERVICE)).createMulticastLock("smw");
        multicast.setReferenceCounted(false);
        ((InputManager) getSystemService(Context.INPUT_SERVICE)).registerInputDeviceListener(this, null);
        findControllers();
        if (BuildConfig.DEBUG) {
            command(getIntent());
            tests = new BroadcastReceiver() { @Override public void onReceive(Context c, Intent i) { command(i); } };
            IntentFilter f = new IntentFilter("dev.supermariowar.TEST");
            if (Build.VERSION.SDK_INT >= 33) registerReceiver(tests, f, RECEIVER_EXPORTED); else registerReceiver(tests, f);
        }
    }
    @Override protected void onDestroy() {
        if (tests != null) unregisterReceiver(tests);
        ((InputManager) getSystemService(Context.INPUT_SERVICE)).unregisterInputDeviceListener(this);
        super.onDestroy();
    }
    @Override protected void onResume() {
        super.onResume();
        multicast.acquire();
        view.onResume();
        view.queueEvent(() -> nativeActive(true));
        fullScreen();
    }
    @Override protected void onPause() {
        // The game's thread must have seen it before it is stopped
        final Object done = new Object();
        synchronized (done) {
            view.queueEvent(() -> { nativeActive(false); synchronized (done) { done.notify(); } });
            try { done.wait(500); } catch (InterruptedException ignored) { }
        }
        view.onPause();
        multicast.release();
        super.onPause();
    }
    @Override public void onWindowFocusChanged(boolean focus) { if (focus) fullScreen(); }

    private BroadcastReceiver tests;
    /** Tests, in debug builds only: am broadcast -a dev.supermariowar.TEST --es run "press A state", or at the start --es peer address:port:listen. */
    private void command(Intent intent) {
        String peer = intent.getStringExtra("peer"), run = intent.getStringExtra("run");
        if (peer != null) { String[] p = peer.split(":"); nativePeer(p[0], Integer.parseInt(p[1]), Integer.parseInt(p[2])); }
        if (run != null) nativeCommand(run);
    }

    private String ownerName() {
        String name = Settings.Global.getString(getContentResolver(), "device_name");
        return name == null || name.isEmpty() ? Build.MODEL : name;
    }
    @SuppressWarnings("deprecation")
    private void fullScreen() {
        if (Build.VERSION.SDK_INT >= 30) {
            getWindow().setDecorFitsSystemWindows(false);
            android.view.WindowInsetsController c = getWindow().getInsetsController();
            if (c == null) return;
            c.hide(WindowInsets.Type.systemBars());
            c.setSystemBarsBehavior(android.view.WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
        } else getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_FULLSCREEN
            | View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN);
    }

    private int width, height;
    private void resized() {
        if (width == 0) return;
        int l = 0, t = 0, r = 0, b = 0;
        WindowInsets insets = view.getRootWindowInsets();
        if (insets != null && Build.VERSION.SDK_INT >= 30) {
            Insets i = insets.getInsetsIgnoringVisibility(WindowInsets.Type.displayCutout());
            l = i.left; t = i.top; r = i.right; b = i.bottom;
        } else if (insets != null && Build.VERSION.SDK_INT >= 28 && insets.getDisplayCutout() != null) {
            l = insets.getDisplayCutout().getSafeInsetLeft(); t = insets.getDisplayCutout().getSafeInsetTop();
            r = insets.getDisplayCutout().getSafeInsetRight(); b = insets.getDisplayCutout().getSafeInsetBottom();
        }
        nativeResize(width, height, getResources().getDisplayMetrics().density, l, t, r, b);
    }

    private final class Frames implements GLSurfaceView.Renderer {
        @Override public void onSurfaceCreated(GL10 gl, EGLConfig config) {
            android.os.Process.setThreadPriority(android.os.Process.THREAD_PRIORITY_DISPLAY);
            nativeSurface();
        }
        @Override public void onSurfaceChanged(GL10 gl, int w, int h) {
            width = w; height = h;
            resized();
            runOnUiThread(MainActivity.this::resized);
            if (Build.VERSION.SDK_INT >= 30) view.getHolder().getSurface().setFrameRate(60, android.view.Surface.FRAME_RATE_COMPATIBILITY_DEFAULT);
        }
        @Override public void onDrawFrame(GL10 gl) {
            if (!nativeFrame(System.nanoTime())) runOnUiThread(MainActivity.this::finish);
        }
    }

    @Override public boolean dispatchTouchEvent(MotionEvent e) {
        int i = e.getActionIndex();
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN: case MotionEvent.ACTION_POINTER_DOWN: nativeTouch(0, e.getPointerId(i), e.getX(i), e.getY(i)); break;
            case MotionEvent.ACTION_MOVE: for (int k = 0; k < e.getPointerCount(); ++k) nativeTouch(1, e.getPointerId(k), e.getX(k), e.getY(k)); break;
            case MotionEvent.ACTION_UP: case MotionEvent.ACTION_POINTER_UP: nativeTouch(2, e.getPointerId(i), e.getX(i), e.getY(i)); break;
            case MotionEvent.ACTION_CANCEL: nativeTouch(3, 0, 0, 0); break;
            default: break;
        }
        return true;
    }
    @Override public void onBackPressed() { nativeBack(); }

    // --- Controllers: buttons by their place, as on a DS (the right one is A)
    private final List<Integer> devices = new ArrayList<>();
    private final SparseIntArray keys = new SparseIntArray(), sticks = new SparseIntArray();   // held, by device

    private static boolean isController(InputDevice d) {
        return d != null && !d.isVirtual() && (d.getSources() & (InputDevice.SOURCE_GAMEPAD & ~InputDevice.SOURCE_CLASS_BUTTON)) != 0 && d.hasKeys(KeyEvent.KEYCODE_BUTTON_A)[0];
    }
    private void findControllers() {
        devices.clear();
        for (int id : InputDevice.getDeviceIds()) if (isController(InputDevice.getDevice(id)) && devices.size() < 3) devices.add(id);
        for (int i = 0; i < 4; ++i) nativeController(i, 0);
        nativeControllers(devices.size());
    }
    @Override public void onInputDeviceAdded(int id) { findControllers(); }
    @Override public void onInputDeviceRemoved(int id) { findControllers(); }
    @Override public void onInputDeviceChanged(int id) { findControllers(); }

    private static int bit(int key) {
        switch (key) {
            case KeyEvent.KEYCODE_BUTTON_B: return 1;           // DS A: right
            case KeyEvent.KEYCODE_BUTTON_A: return 1 << 1;      // DS B: below
            case KeyEvent.KEYCODE_BUTTON_SELECT: return 1 << 2;
            case KeyEvent.KEYCODE_BUTTON_START: return 1 << 3;
            case KeyEvent.KEYCODE_DPAD_RIGHT: return 1 << 4;
            case KeyEvent.KEYCODE_DPAD_LEFT: return 1 << 5;
            case KeyEvent.KEYCODE_DPAD_UP: return 1 << 6;
            case KeyEvent.KEYCODE_DPAD_DOWN: return 1 << 7;
            case KeyEvent.KEYCODE_BUTTON_R1: case KeyEvent.KEYCODE_BUTTON_R2: return 1 << 8;
            case KeyEvent.KEYCODE_BUTTON_L1: case KeyEvent.KEYCODE_BUTTON_L2: return 1 << 9;
            case KeyEvent.KEYCODE_BUTTON_Y: return 1 << 10;     // DS X: above
            case KeyEvent.KEYCODE_BUTTON_X: return 1 << 11;     // DS Y: left
            default: return 0;
        }
    }
    private void report(int id) {
        int which = devices.indexOf(id);
        if (which >= 0) nativeController(which, keys.get(id) | sticks.get(id));
    }
    @Override public boolean dispatchKeyEvent(KeyEvent e) {
        int b = bit(e.getKeyCode());
        if (b != 0 && devices.contains(e.getDeviceId())) {
            if (e.getAction() == KeyEvent.ACTION_DOWN) keys.put(e.getDeviceId(), keys.get(e.getDeviceId()) | b);
            else keys.put(e.getDeviceId(), keys.get(e.getDeviceId()) & ~b);
            report(e.getDeviceId());
            return true;
        }
        return super.dispatchKeyEvent(e);
    }
    @Override public boolean dispatchGenericMotionEvent(MotionEvent e) {
        if ((e.getSource() & InputDevice.SOURCE_JOYSTICK) != InputDevice.SOURCE_JOYSTICK || !devices.contains(e.getDeviceId())) return super.dispatchGenericMotionEvent(e);
        float x = e.getAxisValue(MotionEvent.AXIS_HAT_X), y = e.getAxisValue(MotionEvent.AXIS_HAT_Y), sx = e.getAxisValue(MotionEvent.AXIS_X), sy = e.getAxisValue(MotionEvent.AXIS_Y);
        if (Math.abs(sx) > 0.4f && Math.abs(sx) > Math.abs(sy) * 0.6f) x = sx;
        if (Math.abs(sy) > 0.5f && Math.abs(sy) > Math.abs(sx)) y = sy;
        int b = (x > 0.3f ? 1 << 4 : x < -0.3f ? 1 << 5 : 0) | (y < -0.3f ? 1 << 6 : y > 0.3f ? 1 << 7 : 0);
        if (e.getAxisValue(MotionEvent.AXIS_LTRIGGER) > 0.5f || e.getAxisValue(MotionEvent.AXIS_BRAKE) > 0.5f) b |= 1 << 9;
        if (e.getAxisValue(MotionEvent.AXIS_RTRIGGER) > 0.5f || e.getAxisValue(MotionEvent.AXIS_GAS) > 0.5f) b |= 1 << 8;
        sticks.put(e.getDeviceId(), b);
        report(e.getDeviceId());
        return true;
    }
}
