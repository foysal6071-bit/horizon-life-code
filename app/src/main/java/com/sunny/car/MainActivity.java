package com.sunny.car;

import android.app.Activity;
import android.content.res.AssetManager;
import android.graphics.Color;
import android.opengl.GLSurfaceView;
import android.os.Bundle;
import android.os.Handler;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.LinearGradient;
import android.graphics.Matrix;
import android.graphics.RadialGradient;
import android.graphics.SweepGradient;
import android.graphics.BitmapShader;
import android.content.Context;
import android.content.SharedPreferences;
import android.graphics.drawable.GradientDrawable;
import android.media.AudioAttributes;
import android.media.AudioFormat;
import android.media.AudioTrack;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.graphics.Path;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.ScaleGestureDetector;
import android.view.View;
import android.widget.FrameLayout;
import java.nio.ByteBuffer;
import javax.microedition.khronos.egl.EGLConfig;
import javax.microedition.khronos.opengles.GL10;

public class MainActivity extends Activity {
    static volatile boolean bootDone = false;
    static {   // start-up watchdog: if the lobby is not on screen after 8 s, show (as a system toast) where the app is stuck
        Thread w = new Thread(new Runnable() { public void run() {
            try { android.os.Looper.prepare(); } catch (Throwable t) { }
            final android.os.Handler hh = new android.os.Handler();
            hh.postDelayed(new Runnable() { int n = 0; public void run() {
                if (bootDone || n++ >= 4) { android.os.Looper.myLooper().quit(); return; }
                try {
                    StringBuilder sb = new StringBuilder("STUCK " + n + ": ");
                    for (java.util.Map.Entry<Thread, StackTraceElement[]> e : Thread.getAllStackTraces().entrySet()) {
                        String nm = e.getKey().getName(); if (!nm.equals("main") && !nm.startsWith("GLThread")) continue;
                        sb.append(nm.startsWith("GL") ? "GL: " : "UI: "); StackTraceElement[] st = e.getValue();
                        for (int i = 0; i < Math.min(5, st.length); i++) sb.append(st[i].getClassName().replaceAll(".*\\.", "")).append('.').append(st[i].getMethodName()).append(':').append(st[i].getLineNumber()).append(" < ");
                        sb.append("\n");
                    }
                    android.content.Context c = (android.content.Context) Class.forName("android.app.ActivityThread").getMethod("currentApplication").invoke(null);
                    android.widget.Toast.makeText(c, sb.toString(), android.widget.Toast.LENGTH_LONG).show();
                } catch (Throwable t) { }
                hh.postDelayed(this, 6000);
            } }, 8000);
            try { android.os.Looper.loop(); } catch (Throwable t) { }
        } }, "boot-watchdog"); w.setDaemon(true); w.start();
    }
    static { System.loadLibrary("car"); }
    static native void nInit(AssetManager am);
    static native void nInitLobby(AssetManager am);   // start-up: only the car + showroom (the lobby is ready in a moment); nInit builds the rest of the world when PLAY is pressed
    static native void nSkip(int mask);          // auto-recovery: 1 = skip houses, 2 = skip waterfall / clouds (steps that closed the game last time)
    static native int nLoadProgress();           // loading screen: 0..100, 100 = world ready, -1 = failed
    static native void nResize(int w, int h);
    static native void nDraw();
    static native void nInput(int mask);
    static native float nNosLevel();                 // N2O tank 0..1
    static native void nPedals(float thr, float brk);                       // analog pedals 0..1 (< 0 = plain on/off)
    static native void nAssists(int abs, int tcs, int esc, float thrCurve, float brkCurve);   // driver aids + pedal response
    static native void nDriveCfg(int driftAssist, int steerAssist, int manual, int roadCond, int brakeFade, float handbrake, float counterSteer);   // drive options: assists, gearbox, road condition
    static native void nShift(int dir);                                     // manual gearbox: +1 up, -1 down (one pulse)
    static native void nTelemetry(float[] out);                             // development telemetry (18 values, see telemetryText)
    static float pedT = -1, pedB = -1;
    static native void nRainRoad(boolean on);   // wet reflective road with puddle ripples
    static native void nTimeOfDay(int idx);   // time of day: 0 morning, 1 noon, 2 afternoon, 3 sunset, 4 dusk, 5 night
    static native float nSpeed();
    static native void nDrift(float[] out);     // drift score inputs: drift 0..1, km/h (signed), rear slip angle in degrees (signed), handbrake 0..1
    static native void nSkyImg(int id, int w, int h, ByteBuffer rgba);   // sky pictures: 0..4 cube faces, 5 mountain colour, 6 mountain data
    static native void nSens(float v);          // steering sensitivity (HTML steerSens, 0.6 ... 3, default 1.8)
    static native void nTeleport(float x, float z);   // map pin: go there (nearest road to the pin)
    static native void nReset();                // HTML resetCar()
    static native void nWheelMode(int on);      // HTML Settings > Controls: buttons / wheel
    static native void nWheelDown(float deg);
    static native void nWheelMove(float deg);
    static native void nWheelUp();
    static native float nWheelRot();            // wheel angle in degrees (+ = clockwise)
    static native float[] nMapData();           // minimap: roads, river, track, lake, village  [kind, n, payload...]
    static native void nCamDrag(float dx, float dy);   // free camera: finger drag in pixels
    static native void nCamRelease();
    static native void nCamMode(int mode);      // camera: 0 chase, 1 close chase, 2 bonnet, 3 cockpit, 4 dashboard
    static native int nCamGetMode();
    static native void nCamSet(float smooth, float dist, float height, float look, int shake);   // camera settings (see applyCam)
    static native void nShadows(int on);                                                          // settings: shadows on / off
    static native void nTaau(int mode);                                                            // settings: TAAU (temporal upscaling + anti-aliasing) on / off
    static native void nBloom(int on);                                                            // settings: bloom (glow) fully on / off
    static native void nSpeedFx(int on);                                                          // settings: motion blur, speed lines, speed FOV, drift shake
    static native void nBackfire(int on);                                   // settings: exhaust flames + pops
    static native void nTraffic(int on);                                    // settings: AI traffic on / off
    static native void nGfx(float fovRad, int tyreFx, int natureFx);        // settings: field of view + effects on/off
    static native void nSuperSmooth(int on);                               // settings: Super smooth mode (trees only as 2D pictures, no grass / flowers, little tyre smoke)
    static native void nViewDist(float scale);                              // settings: world draw distance 0.4 .. 2 (houses, fences, boulders, tree detail)
    static native void nGrassOff(int off);                                 // settings: 1 = all grass, flowers and tall grass switched off
    static native void nGrassMode(int mode);                                // settings: 0 mixed, 1 all grass 3D, 2 all grass 2D
    static native void nSoilTex(float amount);                              // soil texture strength from the quality preset, 0 .. 2
    static native void nGrassDist(float scale);                             // settings: grass / flower range, 0.1 .. 1
    static native void nTexQ(int q);                                       // texture quality: -1 follow preset, 0..2
    static native void nQuality(int level);                                // settings: graphics quality 0 low / 1 normal / 2 high (draw distance)
    static native void nTreeDist(float farMetres, float nearMetres);                            // settings: how far trees are drawn (far ones as 2D pictures)
    static native void nCarColor(int rgb);                                 // body paint colour (0xRRGGBB)
    static native void nLobbyBg(int w, int h, ByteBuffer rgba);   // showroom picture drawn behind the 3D car
    static native void nPreMap(int m);                                    // selected map, set BEFORE loading
    static native void nRally(boolean on);   // optional rally loop, read once when the world is built
    static native void nDense(boolean on);   // cherry trees, paddy, shops; read once when the world is built
    static native void nShore(boolean on);   // rocks, reeds, sea foam; read once when the world is built
    static native void nSnowIsle(boolean on);   // snowy small island with a viaduct
    static native void nMap(int m);                                       // 0 Horizon Valley, 1 Straight Highway, 4 Low Poly Racing
    static native void nCarModel(int id);                                  // car model: 0 Audi R8, 1 Jaguar XKR GT2 (rebuilt on the GL thread)
    static native void nWing(int mode);                                    // rear wing: 0 standard, 1 carbon, 2 body colour, 3 none
    static native void nLobby(int on);                                     // home lobby: the camera circles the car
    static native void nPause(int on);                                     // settings open = game paused
    static native void nCamCfg(float sens, int autoReturn, int invertY);   // settings: free-camera options
    static native void nSound(float[] out);                                // sound inputs (9): rpm, throttle, skid, km/h, brake, gear-change flash, gear, rev limiter, water spray
    static native int[] nMapSatellite(int w, int h, float x0, float z0, float x1, float z1);   // satellite picture of the world
    static native float[] nMapHeights(int n, float half);
    static native void nNetPose(float[] out);   // local Wi-Fi play: my car (x, y, z, heading, pitch, speed m/s)
    static native void nRaceReset(int on);      // friends race (Low Poly loop): 1 = new race, 0 = none
    static native void nRace(float[] out);      // race state: see race.h
    static native void nPeers(float[] cars);    // friends' cars, 8 values each (see net_play.h)
    static native void nPeerScreen(float[] out);   // name tags: per friend id, screen x, screen y, distance (see net_play.h)
    static native void nNetSpawn(int slot);     // my place in the starting line
    static native void nCarPose(float[] out);   // minimap: car x, z, heading (rad)

    static boolean glBuilt = false; static int prevLoad = 100, skipMask = 0;
    int mask = 0, kmask = 0;   // 1=left 2=right 4=gas 8=brake 16=handbrake 32=key left 64=key right   (mask = touch, kmask = keyboard)
    final float[] tele = new float[18]; TextView teleTv; View shiftUp, shiftDn;
    GLSurfaceView gl; SpeedView speed; StraightHud strHud; boolean strHudOn; MiniMapView miniMap; DriftView driftView; View wheelView, bl, br;
    SharedPreferences sp; FrameLayout rootView; View settingsLayer; IconBtn wheelBtn; TextView fpsTv; EngineSound engine = new EngineSound();
    final java.util.ArrayList<View> ctlViews = new java.util.ArrayList<>(), topList = new java.util.ArrayList<>();
    boolean haptic = true, mapShown = true; int mapDp = 128; volatile int frames;

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        android.view.Window win = getWindow();
        win.addFlags(android.view.WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON | android.view.WindowManager.LayoutParams.FLAG_FULLSCREEN);
        win.setBackgroundDrawable(new android.graphics.drawable.ColorDrawable(Color.BLACK));
        if (android.os.Build.VERSION.SDK_INT >= 28) {            // draw into the camera notch area as well (no black bar beside the notch)
            android.view.WindowManager.LayoutParams wl = win.getAttributes();
            wl.layoutInDisplayCutoutMode = android.os.Build.VERSION.SDK_INT >= 30
                ? android.view.WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS
                : android.view.WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            win.setAttributes(wl);
        }
        sp = getSharedPreferences("sunny_settings", MODE_PRIVATE);
        if (!sp.getBoolean("perf60_v1", false)) {   // one-time: turn on Smart Auto with a 60 FPS target (it lowers quality step by step until the phone holds 60)
            sp.edit().putBoolean("gfx_auto", true).putInt("auto_target", 2).putInt("fps_cap", 0).putInt("auto_step", 0).putBoolean("perf60_v1", true).apply();
        }
        prevLoad = sp.getInt("last_load", 100);   // where the last start stopped; a stop at 87 / 88 switches that step off for the next start
        { int stuck = sp.getInt("stuck", 0); if (stuck == 0 && (prevLoad == 87 || prevLoad == 88 || (prevLoad >= 92 && prevLoad < 100))) stuck = prevLoad;
          int m = sp.getInt("skip_mask", 0); if (stuck == 87) m |= 1; else if (stuck == 88) m |= 2;
          else if (stuck >= 92 && stuck < 100) { if ((m & 1) == 0) m |= 1; else m |= 2; }   // died in the last steps (graphics set-up, 92..99 %): first retry without houses, the next one also without the waterfall
          sp.edit().putInt("skip_mask", m).putInt("stuck", 0).commit(); skipMask = m; }
        final FrameLayout outer = new FrameLayout(this); outer.setBackgroundColor(Color.BLACK); rootView = outer;
        // the 3D view (GLSurfaceView) is created only when PLAY is pressed (see startGame): the lobby does not load or run the game
        final FrameLayout root = new FrameLayout(this);       // HUD layer: pushed in only as far as the notch / rounded corners need, so no button is hidden
        final float dn = getResources().getDisplayMetrics().density;

        // ---- driving controls: steering arrows (left), brake + gas pedals and handbrake (right) ----
        // left: handbrake + N2O (stacked squares) and two round steering buttons; right: one tall pedal panel (gas on top, brake below)
        bl  = addCtl(root, Ctl.LEFT,  1, 0, 28, 28, 96, 96);
        br  = addCtl(root, Ctl.RIGHT, 2, 0, 28 + 96 + 14, 28, 96, 96);
        addCtl(root, Ctl.NOS, 128,  Gravity.END, 28 + 104 + 14, 28 + 128 + 6 + 22, 84, 84);   // round N2O: left of the gas pad
        addCtl(root, Ctl.HAND, 16,  Gravity.END, 28 + 104 + 14, 28 + 22, 84, 84);            // round handbrake: lower, left of the brake pad
        addCtl(root, Ctl.GAS,   4,  Gravity.END, 28, 28 + 128 + 6, 104, 128);
        addCtl(root, Ctl.BRAKE, 8,  Gravity.END, 28, 28, 104, 128);
        // manual gearbox buttons (only visible with Settings > Controls > Gearbox = Manual): left of the round buttons
        shiftUp = addShift(root, 1, 28 + 104 + 14 + 84 + 14, 28 + 128 + 6);
        shiftDn = addShift(root, -1, 28 + 104 + 14 + 84 + 14, 28);

        // ---- top-left round icon buttons: time of day / wheel / reset ----
        final IconBtn nb = new IconBtn(this, IconBtn.NIGHT); todBtn = nb;
        nb.setOnClickListener(new View.OnClickListener() {
            public void onClick(View v) {                                   // tap = next time of day: morning > noon > afternoon > sunset > dusk > night > morning
                int i = (gi("tod_idx", 1) + 1) % TOD_EN.length; pi("tod_idx", i); applyTod();
                android.widget.Toast.makeText(MainActivity.this, TOD_EN[i], android.widget.Toast.LENGTH_SHORT).show();
            }
        });
        addTop(root, nb, 0);
        final IconBtn wb = new IconBtn(this, IconBtn.WHEEL); wheelBtn = wb;
        addTop(root, wb, 1);
        final IconBtn rb = new IconBtn(this, IconBtn.RESET);
        rb.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { nReset(); driftView.reset(); } });
        addTop(root, rb, 2);
        final IconBtn sb = new IconBtn(this, IconBtn.SETTINGS);
        sb.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { openSettings(); } });
        addTop(root, sb, 3);

        wheelView = new View(this) {      // drag-to-turn steering wheel (HTML #tWheel): rotation comes from the C++ Ctrl::Wheel
            final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG); final RectF mark = new RectF();
            @Override protected void onDraw(Canvas c) {
                float w = getWidth(), h = getHeight(), cx = w / 2, cy = h / 2, r = Math.min(w, h) / 2 - dp(6);
                // frosted sport wheel (colourless): thick milky rim, three spokes (left + right tilted slightly up, one straight down), hub with bolts
                c.save(); c.rotate(nWheelRot(), cx, cy);
                final float rim = r * 0.18f, rc = r - rim / 2;
                p.setStyle(Paint.Style.STROKE); p.setStrokeCap(Paint.Cap.BUTT);
                p.setStrokeWidth(rim); p.setColor(0x59FFFFFF); c.drawCircle(cx, cy, rc, p);                                 // rim body
                p.setStrokeWidth(dp(1.3f)); p.setColor(0xA6FFFFFF); c.drawCircle(cx, cy, r, p); c.drawCircle(cx, cy, r - rim, p);   // rim edges
                final float sw = r * 0.15f, len = r - rim + dp(1);
                for (int a = 0; a < 3; a++) {      // spokes: 0 = down, 105 = left (tilted up), -105 = right (tilted up)
                    final int ang = a == 0 ? 0 : a == 1 ? 105 : -105;
                    c.save(); c.rotate(ang, cx, cy);
                    mark.set(cx - sw / 2, cy, cx + sw / 2, cy + len);
                    p.setStyle(Paint.Style.FILL); p.setColor(0x4DFFFFFF); c.drawRoundRect(mark, sw * 0.4f, sw * 0.4f, p);
                    p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(dp(1.2f)); p.setColor(0x99FFFFFF); c.drawRoundRect(mark, sw * 0.4f, sw * 0.4f, p);
                    if (a > 0) {   // two slots in each side spoke
                        for (int k = 0; k < 2; k++) {
                            final float y0 = cy + r * (0.34f + k * 0.17f);
                            mark.set(cx - sw * 0.16f, y0, cx + sw * 0.16f, y0 + r * 0.12f);
                            p.setColor(0x80FFFFFF); c.drawRoundRect(mark, sw * 0.16f, sw * 0.16f, p);
                        }
                    }
                    c.restore();
                }
                p.setStyle(Paint.Style.FILL); p.setColor(0x66FFFFFF); c.drawCircle(cx, cy, r * 0.25f, p);                    // hub
                p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(dp(1.4f)); p.setColor(0xCCFFFFFF); c.drawCircle(cx, cy, r * 0.25f, p);
                p.setColor(0xB3FFFFFF); c.drawCircle(cx, cy, r * 0.12f, p);
                p.setStyle(Paint.Style.FILL); p.setColor(0xE6FFFFFF);
                for (int k = 0; k < 6; k++) { final double t = Math.toRadians(k * 60 + 30); c.drawCircle(cx + (float) Math.cos(t) * r * 0.185f, cy + (float) Math.sin(t) * r * 0.185f, dp(1.1f), p); }   // bolts
                c.restore();
            }
            @Override public boolean onTouchEvent(MotionEvent e) {
                float deg = (float) Math.toDegrees(Math.atan2(e.getY() - getHeight() / 2f, e.getX() - getWidth() / 2f));
                switch (e.getActionMasked()) {
                    case MotionEvent.ACTION_DOWN: nWheelDown(deg); break;
                    case MotionEvent.ACTION_MOVE: for (int i = 0; i < e.getHistorySize(); i++) nWheelMove((float) Math.toDegrees(Math.atan2(e.getHistoricalY(i) - getHeight() / 2f, e.getHistoricalX(i) - getWidth() / 2f))); nWheelMove(deg); invalidate(); break;
                    case MotionEvent.ACTION_UP: case MotionEvent.ACTION_CANCEL: nWheelUp(); break;
                }
                return true;
            }
        };
        FrameLayout.LayoutParams wlp = new FrameLayout.LayoutParams((int) dp(170), (int) dp(170), Gravity.BOTTOM | Gravity.START);
        wlp.leftMargin = (int) dp(28); wlp.bottomMargin = (int) dp(20);
        wheelView.setLayoutParams(wlp); wheelView.setVisibility(View.GONE); root.addView(wheelView);
        wb.setOnClickListener(new View.OnClickListener() {      // controls switch: buttons <-> steering wheel (HTML Settings > Controls)
            public void onClick(View v) { setWheelMode(!wb.on); pi("ctl_mode", wb.on ? 1 : 0); }
        });
        final Handler wh = new Handler();
        wh.post(new Runnable() { float last = Float.NaN; public void run() { if (wheelView.getVisibility() == View.VISIBLE) { float r = nWheelRot(); if (Float.isNaN(last) || Math.abs(r - last) > 0.05f) { last = r; wheelView.invalidate(); } } else last = Float.NaN; wheelView.postOnAnimation(this); } });

        speed = new SpeedView(this);
        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams((int) dp(118), (int) dp(118), Gravity.TOP | Gravity.END);
        lp.setMargins(0, (int) dp(8), (int) dp(20), 0);
        root.addView(speed, lp);
        // ---- camera button (top right, left of the speedometer, clear of gas / brake / steering): tap = next camera ----
        final IconBtn cb = new IconBtn(this, IconBtn.CAMERA);
        FrameLayout.LayoutParams cblp = new FrameLayout.LayoutParams((int) dp(52), (int) dp(52), Gravity.TOP | Gravity.END);
        cblp.rightMargin = (int) dp(152); cblp.topMargin = (int) dp(20);
        cb.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { int m = (nCamGetMode() + 1) % (sp.getInt("car_model", 0) == 0 ? CAM_NAMES.length : 2); nCamMode(m); pi("cam_mode", m); showCamLabel(m); } });
        root.addView(cb, cblp);
        camTv = new TextView(this); camTv.setTextColor(0xFFFFFFFF); camTv.setTextSize(15); camTv.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD));
        camTv.setShadowLayer(4, 0, 0, 0xFF000000); camTv.setPadding((int) dp(14), (int) dp(6), (int) dp(14), (int) dp(6)); camTv.setBackground(pill(0x55000000, 0x66FFFFFF, 16)); camTv.setAlpha(0f);
        FrameLayout.LayoutParams ctlp = new FrameLayout.LayoutParams(FrameLayout.LayoutParams.WRAP_CONTENT, FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.TOP | Gravity.CENTER_HORIZONTAL);
        ctlp.topMargin = (int) dp(62); root.addView(camTv, ctlp);
        // ---- drift score + combo: top centre, only shown while a drift chain is alive ----
        driftView = new DriftView(this);
        FrameLayout.LayoutParams dlp = new FrameLayout.LayoutParams((int) dp(224), (int) dp(92), Gravity.TOP | Gravity.CENTER_HORIZONTAL);
        dlp.topMargin = (int) dp(70);
        // drift score + combo HUD removed (the view is not added to the screen any more)
        // ---- minimap, top-left corner (tap it to switch between the zoomed follow view and the whole map) ----
        miniMap = new MiniMapView(this);
        FrameLayout.LayoutParams mlp = new FrameLayout.LayoutParams((int) dp(mapDp), (int) dp(mapDp), Gravity.TOP | Gravity.START);
        mlp.setMargins((int) dp(14), (int) dp(12), 0, 0);
        root.addView(miniMap, mlp);
        strHud = new StraightHud(this);   // Straight Highway only: road map + collision zone + Maintain Drift timer
        FrameLayout.LayoutParams slp = new FrameLayout.LayoutParams((int) dp(260), (int) dp(190), Gravity.TOP | Gravity.START);
        slp.setMargins((int) dp(14), (int) dp(12), 0, 0); root.addView(strHud, slp); strHud.setVisibility(View.GONE);
        fpsTv = new TextView(this); fpsTv.setTextColor(0xFFA3E635); fpsTv.setTextSize(12); fpsTv.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD));
        fpsTv.setShadowLayer(3, 0, 0, 0xFF000000); fpsTv.setVisibility(View.VISIBLE);
        FrameLayout.LayoutParams flp = new FrameLayout.LayoutParams(FrameLayout.LayoutParams.WRAP_CONTENT, FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL);
        flp.bottomMargin = (int) dp(8);
        root.addView(fpsTv, flp);
        teleTv = new TextView(this); teleTv.setTextColor(0xFFE2F3FF); teleTv.setTextSize(11); teleTv.setTypeface(Typeface.MONOSPACE); teleTv.setShadowLayer(3, 0, 0, 0xFF000000);
        teleTv.setBackgroundColor(0x66000000); teleTv.setPadding((int) dp(6), (int) dp(3), (int) dp(6), (int) dp(3)); teleTv.setVisibility(View.GONE);   // development telemetry: hidden unless switched on in Settings
        FrameLayout.LayoutParams tlp = new FrameLayout.LayoutParams(FrameLayout.LayoutParams.WRAP_CONTENT, FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.TOP | Gravity.CENTER_HORIZONTAL);
        tlp.topMargin = (int) dp(8); root.addView(teleTv, tlp);
        outer.addView(root, new FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
        outer.setOnApplyWindowInsetsListener(new View.OnApplyWindowInsetsListener() {
            public android.view.WindowInsets onApplyWindowInsets(View v, android.view.WindowInsets ins) {
                int l = 0, t = 0, r = 0, bt = 0;
                if (android.os.Build.VERSION.SDK_INT >= 28 && ins.getDisplayCutout() != null) {
                    android.view.DisplayCutout dc = ins.getDisplayCutout();
                    l = dc.getSafeInsetLeft(); t = dc.getSafeInsetTop(); r = dc.getSafeInsetRight(); bt = dc.getSafeInsetBottom();
                }
                cutPad[0] = l; cutPad[1] = t; cutPad[2] = r; cutPad[3] = bt;
                root.setPadding(l, t, r, bt);
                if (settingsLayer != null) settingsLayer.setPadding(l, t, r, bt);
                if (lobbyUi != null) lobbyUi.setPadding(l, t, r, bt);
                return ins;
            }
        });
        hudRoot = root; root.setVisibility(View.GONE);   // no driving controls until the game has started
        setContentView(outer); if (android.os.Build.VERSION.SDK_INT >= 24) { try { getWindow().setSustainedPerformanceMode(true); } catch (Throwable t) {} }
        goFullscreen();
        applyAll();
        showGarage(outer);                      // home lobby first: a plain 2D screen, the game world is NOT loaded yet
        final Handler h = new Handler();
        h.post(new Runnable() { int n = 0; public void run() { speed.set(nSpeed()); miniMap.tick(); strHud.tick(); if ((++n & 1) == 0 && teleTv.getVisibility() == View.VISIBLE) { nTelemetry(tele); teleTv.setText(telemetryText()); } h.postDelayed(this, 50); } });
        final Handler dh = new Handler();
        final Handler fh = new Handler();
        fh.post(new Runnable() { int last = 0; long lastNs = System.nanoTime(); public void run() { int f = frames; final long nowNs = System.nanoTime(); if (fpsTv.getVisibility() == View.VISIBLE) { final int fp = (int) Math.round((f - last) * 1e9 / Math.max(1L, nowNs - lastNs)); fpsTv.setText(fp + " FPS"); fpsTv.setTextColor(fp >= 50 ? 0xFFA3E635 : fp >= 30 ? 0xFFFACC15 : 0xFFF87171); } last = f; lastNs = nowNs; fh.postDelayed(this, 500); } });
    }

    void makeGl() {
        final android.view.Window win = getWindow();
        gl = new GLSurfaceView(MainActivity.this);
        gl.setEGLContextClientVersion(3);
        gl.setEGLConfigChooser(new GLSurfaceView.EGLConfigChooser() {   // 4x MSAA (for alpha-to-coverage leaves); falls back to no MSAA
            public javax.microedition.khronos.egl.EGLConfig chooseConfig(javax.microedition.khronos.egl.EGL10 egl, javax.microedition.khronos.egl.EGLDisplay d) {
                final boolean low = gi("gfx_quality2", sp.contains("gfx_quality") ? gi("gfx_quality", 1) + 1 : recommendQuality()) <= 1;   // Super smooth / Low: no MSAA
                for (int dep : new int[]{24, 16}) for (int smp : low ? new int[]{0} : new int[]{4, 0}) {   // fallback: 24 -> 16 bit depth, so phones without a 24-bit config still start
                    int[] at = {0x3024,8,0x3023,8,0x3022,8,0x3021,8,0x3025,dep,0x3040,0x40,0x3032,smp > 0 ? 1 : 0,0x3031,smp,0x3038};
                    javax.microedition.khronos.egl.EGLConfig[] c = new javax.microedition.khronos.egl.EGLConfig[1]; int[] n = new int[1];
                    if (egl.eglChooseConfig(d, at, c, 1, n) && n[0] > 0) return c[0];
                }
                { int[] at = {0x3040,0x40,0x3038}; javax.microedition.khronos.egl.EGLConfig[] c = new javax.microedition.khronos.egl.EGLConfig[1]; int[] n = new int[1];   // last resort: any ES3 config
                  if (egl.eglChooseConfig(d, at, c, 1, n) && n[0] > 0) return c[0]; }
                return null;
            }
        });
        gl.setPreserveEGLContextOnPause(true);
        gl.getHolder().addCallback(new android.view.SurfaceHolder.Callback() {   // ask 90 / 120 Hz phones for a 90 Hz screen mode (the frame limiter in onDrawFrame caps at 60 fps)
            public void surfaceCreated(android.view.SurfaceHolder h) { if (android.os.Build.VERSION.SDK_INT >= 30) { try { h.getSurface().setFrameRate(60f, android.view.Surface.FRAME_RATE_COMPATIBILITY_DEFAULT); } catch (Throwable t) {} } }
            public void surfaceChanged(android.view.SurfaceHolder h, int f, int w, int hh) {}
            public void surfaceDestroyed(android.view.SurfaceHolder h) {}
        });
        try {   // pick the display mode closest to 90 Hz at the current resolution (needed on phones that ignore setFrameRate)
            android.view.Display d = getWindowManager().getDefaultDisplay(); android.view.Display.Mode cur = d.getMode(), best = null;
            for (android.view.Display.Mode m : d.getSupportedModes()) if (m.getPhysicalWidth() == cur.getPhysicalWidth() && m.getPhysicalHeight() == cur.getPhysicalHeight() && m.getRefreshRate() > 59f && (best == null || m.getRefreshRate() < best.getRefreshRate())) best = m;
            if (best != null && best.getRefreshRate() < 61f) { android.view.WindowManager.LayoutParams lp = win.getAttributes(); lp.preferredDisplayModeId = best.getModeId(); win.setAttributes(lp); }
        } catch (Throwable t) {}
        if (android.os.Build.VERSION.SDK_INT >= 24) { try { getWindow().setSustainedPerformanceMode(true); } catch (Throwable t) {} }          // keep the GL context when the app goes to the background (a lost context = the world would have to be rebuilt)
        gl.setRenderer(new GLSurfaceView.Renderer() {
            public void onSurfaceCreated(GL10 g, EGLConfig c) {
                if (glBuilt) { restartApp(); return; }      // the GL context was lost and re-created: every GPU buffer of the world is gone -> clean restart instead of a crash / frozen screen
                glBuilt = true; loadSky(); nCarModel(sp.getInt("car_model", 0)); nInitLobby(getAssets());   // only the car now: the world is built after PLAY
            }
            public void onSurfaceChanged(GL10 g, int w, int h) { nResize(w, h); }
            long nextNs = 0;
            public void onDrawFrame(GL10 g) {
                final long step = 1000000000L / (sp.getInt("fps_cap", 0) == 1 ? 30 : 60);                       // 60 fps limit (lighter on GPU/battery/heat; change 60 -> 90 to go back)
                long now = System.nanoTime();
                if (nextNs - now > 1000000L) { java.util.concurrent.locks.LockSupport.parkNanos(nextNs - now - 1000000L); now = System.nanoTime(); }   // 1 ms early: never miss the 90 Hz vsync
                nextNs = Math.max(nextNs + step, now + step - 2000000L);
                frames++; nDraw();
            }
        });
        gl.setOnTouchListener(new View.OnTouchListener() {   // drag on the free part of the screen = orbit the camera round the car
            int pid = -1; float lx, ly;
            public boolean onTouch(View v, MotionEvent e) {
                switch (e.getActionMasked()) {
                    case MotionEvent.ACTION_DOWN: case MotionEvent.ACTION_POINTER_DOWN:
                        if (pid < 0) { int i = e.getActionIndex(); pid = e.getPointerId(i); lx = e.getX(i); ly = e.getY(i); }
                        return true;
                    case MotionEvent.ACTION_MOVE: {
                        int i = e.findPointerIndex(pid); if (i < 0) return true;
                        float x = e.getX(i), y = e.getY(i); nCamDrag(x - lx, y - ly); lx = x; ly = y; return true;
                    }
                    case MotionEvent.ACTION_UP: case MotionEvent.ACTION_CANCEL: pid = -1; nCamRelease(); return true;
                    case MotionEvent.ACTION_POINTER_UP:
                        if (e.getPointerId(e.getActionIndex()) == pid) { pid = -1; nCamRelease(); }
                        return true;
                }
                return true;
            }
        });
    }

    void startGame(final FrameLayout outer) {   // PLAY pressed: only now is the 3D view created and the world built (loading screen on top)
        if (gl == null) { makeGl(); outer.addView(gl, 0, new FrameLayout.LayoutParams(-1, -1)); applyAll(); }
        if (nLoadProgress() >= 100) { onWorldReady(outer); return; }   // world already built
        final android.content.res.AssetManager amg = getAssets();
        gl.queueEvent(new Runnable() { public void run() { nRally(sp.getBoolean("road_rally", false)); nDense(sp.getBoolean("road_dense", false)); nShore(sp.getBoolean("nat_shore", false)); nSnowIsle(sp.getBoolean("isle_snow", true)); nSkip(skipMask); nPreMap(sp.getInt("map_idx", 0)); nInit(amg); } });   // build the world on the GL thread now
        buildLoading(outer);
    }

    // Adventure Loop (Horizon Valley): checkpoints, direction arrow, lap timer
    static final float[][] CP = {{320.4f,411.8f},{176.8f,568.6f},{10.2f,212.0f},{-118.6f,435.2f},{-496.0f,464.0f},{-784.0f,110.0f},{-1036.0f,-280.0f},{-721.7f,-134.5f},{-456.8f,-140.7f},{-771.4f,-406.0f},{-361.1f,-377.0f},{-5.8f,-155.2f},{35.8f,95.4f}};
    TextView cpTv; int cpI; long cpT0; float cpBest;
    // Activities: speed traps (indices into CP) and drift zones, shown as S / D icons on the map
    static final int[] TRAPS = {4, 7}, ZONES = {1, 9};
    final float[] actIn = new float[4]; final float[] trapBest = new float[2], zoneBest = new float[2];
    int inTrap = -1, inZ = -1; float zScore; String actMsg = ""; long actUntil;
    String activities(float[] c, long now) {   // called every 100 ms
        nDrift(actIn); final float kmh = Math.abs(actIn[1]);
        int t = -1, z = -1;
        for (int i = 0; i < TRAPS.length; i++) if (Math.hypot(CP[TRAPS[i]][0] - c[0], CP[TRAPS[i]][1] - c[1]) < 18) t = i;
        for (int i = 0; i < ZONES.length; i++) if (Math.hypot(CP[ZONES[i]][0] - c[0], CP[ZONES[i]][1] - c[1]) < 60) z = i;
        if (t >= 0 && inTrap != t) { final boolean rec = kmh > trapBest[t]; if (rec) trapBest[t] = kmh; actMsg = "SPEED TRAP " + Math.round(kmh) + " km/h" + (rec ? "  NEW BEST" : "  Best " + Math.round(trapBest[t])); actUntil = now + 3000; }
        inTrap = t;
        if (z < 0 && inZ >= 0) { final boolean rec = zScore > zoneBest[inZ]; if (rec) zoneBest[inZ] = zScore; actMsg = "DRIFT ZONE " + Math.round(zScore) + (rec ? "  NEW BEST" : "  Best " + Math.round(zoneBest[inZ])); actUntil = now + 3000; zScore = 0; }
        inZ = z;
        if (z >= 0) { if (kmh > 30 && Math.abs(actIn[2]) > 11 && actIn[0] > 0.3f) zScore += Math.abs(actIn[2]) * kmh * 0.002f; return "\nDRIFT ZONE  " + Math.round(zScore); }
        return now < actUntil ? "\n" + actMsg : "";
    }
    void startAdventure(FrameLayout outer) {
        if (cpTv != null) return;
        cpTv = new TextView(this); cpTv.setTextColor(Color.WHITE); cpTv.setTextSize(18); cpTv.setShadowLayer(6, 0, 1, 0xFF000000);
        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(-2, -2, Gravity.TOP | Gravity.CENTER_HORIZONTAL); lp.topMargin = (int) (96 * getResources().getDisplayMetrics().density);
        outer.addView(cpTv, lp);
        final float[] c = new float[3];
        cpTv.post(new Runnable() { public void run() {
            boolean on = sp.getInt("map_idx", 0) == 0 && settingsLayer == null;
            cpTv.setVisibility(on ? View.VISIBLE : View.GONE);
            if (on) {
                nCarPose(c);
                double dx = CP[cpI][0] - c[0], dz = CP[cpI][1] - c[1], d = Math.hypot(dx, dz);
                long now = android.os.SystemClock.elapsedRealtime();
                if (d < 30) {
                    if (cpI == CP.length - 1) { if (cpT0 > 0) { float s = (now - cpT0) / 1000f; if (cpBest == 0 || s < cpBest) cpBest = s; } cpT0 = now; cpI = 0; }
                    else { if (cpT0 == 0) cpT0 = now; cpI++; }
                }
                double a = Math.atan2(dx, dz) - c[2]; a = Math.atan2(Math.sin(a), Math.cos(a));   // + = left
                String arrow = Math.abs(a) < 0.5 ? "\u2191" : Math.abs(a) > 2.5 ? "\u2193" : a > 0 ? "\u2190" : "\u2192";
                cpTv.setText(arrow + "  CP " + (cpI + 1) + "/" + CP.length + "  " + Math.round(d) + " m" + (cpT0 > 0 ? "  " + raceTime((now - cpT0) / 1000f) : "") + (cpBest > 0 ? "  Best " + raceTime(cpBest) : "") + activities(c, now));
            }
            cpTv.postDelayed(this, 100);
        } });
    }

    boolean gameStarted = false, lobbyReady = false;
    void onWorldReady(FrameLayout outer) {
        if (garageView != null) { outer.removeView(garageView); garageView = null; }
        lobbyUi = null; nLobby(0); nCamRelease();
        final int mapIdx = sp.getInt("map_idx", 0), carModel = sp.getInt("car_model", 0), carColor = sp.getInt("car_color", 0xE8E9EC);
        if (gl != null) gl.queueEvent(new Runnable() { public void run() { nCarModel(carModel); nCarColor(carColor); nMap(mapIdx); } });   // GL-thread state (gMap, gCar, car model) changes on the GL thread only
        else { nCarModel(carModel); nCarColor(carColor); nMap(mapIdx); }
        applyHud();
        if (hudRoot != null) hudRoot.setVisibility(View.VISIBLE);
        startAdventure(outer);
        nPause(settingsLayer != null ? 1 : 0);
        if (inviteBox != null) { inviteBox.dismiss(); inviteBox = null; }
        if (lan != null && lan.inRoom()) { nTraffic(0); nNetSpawn(lan.mySlot + 1); startNetHud(outer); } else goOffline();   // AI traffic differs on every phone: off while playing with friends
        gameStarted = true; engine.am = getAssets(); engine.start();
    }

    final int[] cutPad = new int[4]; FrameLayout lobbyUi;

    // true full screen: no status bar, no navigation bar (a swipe from the edge shows them for a moment, then they hide again)
    void goFullscreen() {
        final android.view.Window w = getWindow();
        if (android.os.Build.VERSION.SDK_INT >= 30) {
            w.setDecorFitsSystemWindows(false);
            android.view.WindowInsetsController c = w.getInsetsController();
            if (c != null) {
                c.hide(android.view.WindowInsets.Type.systemBars());
                c.setSystemBarsBehavior(android.view.WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            }
        } else {
            final View d = w.getDecorView();
            d.setSystemUiVisibility(View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
            d.setOnSystemUiVisibilityChangeListener(new View.OnSystemUiVisibilityChangeListener() {
                public void onSystemUiVisibilityChange(int v) { if ((v & View.SYSTEM_UI_FLAG_FULLSCREEN) == 0) d.postDelayed(new Runnable() { public void run() { goFullscreen(); } }, 1500); }
            });
        }
    }
    @Override public void onWindowFocusChanged(boolean hasFocus) { super.onWindowFocusChanged(hasFocus); if (hasFocus) goFullscreen(); }

    float dp(float v) { return v * getResources().getDisplayMetrics().density; }

    View addCtl(FrameLayout root, int kind, final int bit, int grav, int mx, int my, int w, int hh) {
        Ctl c = new Ctl(this, kind, bit);
        int g = Gravity.BOTTOM | (grav == Gravity.END ? Gravity.END : Gravity.START);
        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams((int) dp(w), (int) dp(hh), g);
        if (g == (Gravity.BOTTOM | Gravity.END)) lp.rightMargin = (int) dp(mx); else lp.leftMargin = (int) dp(mx);
        lp.bottomMargin = (int) dp(my);
        root.addView(c, lp); ctlViews.add(c);
        return c;
    }

    View addShift(FrameLayout root, int dir, int mx, int my) {
        ShiftBtn b = new ShiftBtn(this, dir);
        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams((int) dp(92), (int) dp(52), Gravity.BOTTOM | Gravity.END);
        lp.rightMargin = (int) dp(mx); lp.bottomMargin = (int) dp(my);
        b.setVisibility(View.GONE); root.addView(b, lp); ctlViews.add(b);
        return b;
    }

    // manual gearbox button: one tap = one shift (the pulse is consumed by the physics on the next step)
    class ShiftBtn extends View {
        final int dir; boolean down; final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        ShiftBtn(android.content.Context ctx, int dir) { super(ctx); this.dir = dir; setClickable(true); }
        @Override public boolean onTouchEvent(MotionEvent e) {
            final int a = e.getActionMasked();
            if (a == MotionEvent.ACTION_DOWN) { down = true; nShift(dir); if (haptic) performHapticFeedback(android.view.HapticFeedbackConstants.VIRTUAL_KEY); invalidate(); }
            else if (a == MotionEvent.ACTION_UP || a == MotionEvent.ACTION_CANCEL) { down = false; invalidate(); }
            return true;
        }
        @Override protected void onDraw(Canvas c) {
            final float w = getWidth(), h = getHeight(), pad = dp(4);
            p.setShader(null); p.setStyle(Paint.Style.FILL); p.setColor(down ? 0x28FFFFFF : 0x06FFFFFF); c.drawRoundRect(new RectF(pad, pad, w - pad, h - pad), dp(16), dp(16), p);
            p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(dp(1.4f)); p.setColor(down ? 0xCCFFFFFF : 0x66FFFFFF); c.drawRoundRect(new RectF(pad, pad, w - pad, h - pad), dp(16), dp(16), p);
            p.setStyle(Paint.Style.FILL); p.setColor(down ? 0xFFFFFFFF : 0xE6FFFFFF); p.setTextSize(dp(15)); p.setTextAlign(Paint.Align.CENTER); p.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD));
            c.drawText(dir > 0 ? "SHIFT +" : "SHIFT -", w / 2, h / 2 - (p.ascent() + p.descent()) / 2f, p);
        }
    }

    // development telemetry text (nTelemetry): speed, rpm, gear, pedals, steering, slip, g-forces, grip and assist activity
    String telemetryText() {
        final float[] t = tele; final java.util.Locale L = java.util.Locale.US;
        return String.format(L, "%3.0f km/h  %4.0f rpm  gear %s\nthr %3.0f%%  brk %3.0f%%  steer %+5.1f deg\ndrift %+5.1f deg  slip F %+5.1f  R %+5.1f deg\nlat %+5.2f g  lon %+5.2f g  grip mu %.2f\nTCS %3.0f%%  ABS %3.0f%%  ESC %3.0f%%  brakeT %3.0f%%  HB %3.0f%%  rear %3.0f%%",
            t[0], t[1], t[2] < 0.5f ? "R" : Integer.toString(Math.round(t[2])), t[3], t[4], t[5], t[6], t[7], t[8], t[9], t[10], t[11], t[12] * 100, t[13] * 100, t[14] * 100, t[15] * 100, t[16] * 100, t[17] * 100);
    }

    void addTop(FrameLayout root, View v, int slot) {
        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams((int) dp(48), (int) dp(48), Gravity.TOP | Gravity.START);
        root.addView(v, lp); topList.add(v); layoutTop();
    }

    void layoutTop() {   // the round buttons sit right of the minimap (or at the corner when the minimap is hidden)
        final float x0 = mapShown ? 14 + mapDp + 14 : strHudOn ? 14 + 112 + 14 : 20;
        for (int i = 0; i < topList.size(); i++) {
            View v = topList.get(i); FrameLayout.LayoutParams lp = (FrameLayout.LayoutParams) v.getLayoutParams();
            lp.setMargins((int) dp(x0 + i * 60), (int) dp(16), 0, 0); v.setLayoutParams(lp);
        }
    }

    // =====================================================================================
    //  Racing-style touch controls (custom drawn, translucent dark glass + accent colour)
    // =====================================================================================
    class Ctl extends View {
        static final int LEFT = 0, RIGHT = 1, GAS = 2, BRAKE = 3, HAND = 4, NOS = 5;
        final int kind, bit, accent; boolean down;
        final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        Ctl(android.content.Context ctx, int kind, int bit) {
            super(ctx); this.kind = kind; this.bit = bit;
            accent = 0xFFFFFFFF;
            setClickable(true);
        }
        @Override public boolean onTouchEvent(MotionEvent e) {
            int a = e.getActionMasked();
            final boolean pedal = kind == GAS || kind == BRAKE;
            if (a == MotionEvent.ACTION_DOWN) { down = true; mask |= bit; if (haptic) performHapticFeedback(android.view.HapticFeedbackConstants.VIRTUAL_KEY); }
            else if (a == MotionEvent.ACTION_UP || a == MotionEvent.ACTION_CANCEL) { down = false; mask &= ~bit; if (pedal) { if (kind == GAS) pedT = -1; else pedB = -1; nPedals(pedT, pedB); } }
            else if (a != MotionEvent.ACTION_MOVE) return true;
            if (down && pedal) {   // analog pedal: touch near the top of the pedal = full, near the bottom = light (about 30 %)
                final float v = Math.max(0.45f, Math.min(1f, 1f - 0.55f * Math.max(0f, Math.min(1f, e.getY() / Math.max(1f, getHeight())))));
                if (kind == GAS) pedT = v; else pedB = v;
                nPedals(pedT, pedB);
            }
            nInput(mask | kmask); invalidate(); return true;
        }
        void text(Canvas c, String s, float cx, float cy, float size, int col) {
            p.setStyle(Paint.Style.FILL); p.setColor(col); p.setTextSize(size); p.setTextAlign(Paint.Align.CENTER);
            p.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD));
            c.drawText(s, cx, cy - (p.ascent() + p.descent()) / 2f, p);
        }
        // colourless glass buttons: faint white fill, thin white border, white icon (brighter + soft glow while pressed)
        @Override protected void onDraw(Canvas c) {
            final float w = getWidth(), h = getHeight(), cx = w / 2, cy = h / 2, pad = dp(3);
            c.save();   // same look pressed or not (no scale, no glow, no brighter fill)
            final RectF r = new RectF(pad, pad, w - pad, h - pad);
            final Path shape = new Path();
            final float big = dp(24), small = dp(6), sq = dp(20);
            if (kind == LEFT || kind == RIGHT || kind == HAND || kind == NOS) shape.addOval(r, Path.Direction.CW);
            else if (kind == GAS) shape.addRoundRect(r, new float[]{big, big, big, big, small, small, small, small}, Path.Direction.CW);
            else if (kind == BRAKE) shape.addRoundRect(r, new float[]{small, small, small, small, big, big, big, big}, Path.Direction.CW);
            else shape.addRoundRect(r, new float[]{sq, sq, sq, sq, sq, sq, sq, sq}, Path.Direction.CW);
            p.setShader(null); p.setStyle(Paint.Style.FILL); p.setColor(0x1FFFFFFF); c.drawPath(shape, p);
            p.setStyle(Paint.Style.STROKE);
            p.setStrokeWidth(dp(1.5f)); p.setColor(0x8CFFFFFF); c.drawPath(shape, p);
            final int ic = 0xF0FFFFFF;
            if (kind == LEFT || kind == RIGHT) {
                SvgIcon.draw(c, p, kind == LEFT ? SvgIcon.STEER_L : SvgIcon.STEER_R, cx, cy, Math.min(w, h) * 0.50f, ic, 2.6f, true);
            } else if (kind == GAS || kind == BRAKE) {
                final boolean gas = kind == GAS;
                final float iy = gas ? cy - dp(12) : cy + dp(12), ty = gas ? cy + dp(32) : cy - dp(32);
                c.save(); c.rotate(gas ? 90 : -90, cx, iy);   // the steering chevrons turned up (gas) or down (brake)
                SvgIcon.draw(c, p, SvgIcon.STEER_L, cx, iy, w * 0.44f, ic, 2.6f, true);
                c.restore();
                text(c, gas ? "GAS" : "BRAKE", cx, ty, dp(15), ic);
            } else if (kind == NOS) {
                final float lv = Math.max(0f, Math.min(1f, nNosLevel()));
                SvgIcon.draw(c, p, SvgIcon.NITRO, cx, cy - dp(15), dp(30), ic, 1.8f, true);
                text(c, "N2O", cx, cy + dp(13), dp(14), ic);
                final float bw = w * 0.46f, bx = cx - bw / 2, by = r.bottom - dp(11);
                p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(dp(3.5f)); p.setStrokeCap(Paint.Cap.ROUND);
                p.setColor(0x33FFFFFF); c.drawLine(bx, by, bx + bw, by, p);                          // tank gauge (white, no colour)
                if (lv > 0.01f) { p.setColor(lv > 0.2f ? 0xFFFFFFFF : 0x99FFFFFF); c.drawLine(bx, by, bx + bw * lv, by, p); }
                p.setStrokeCap(Paint.Cap.BUTT);
                postInvalidateOnAnimation();   // keep the gauge live
            } else {
                SvgIcon.draw(c, p, SvgIcon.HANDBRAKE, cx, cy, Math.min(w, h) * 0.56f, ic, 2.0f, true);
            }
            c.restore();
        }
    }

    // round glass icon button (night / wheel / reset)
    class IconBtn extends View {
        static final int NIGHT = 0, WHEEL = 1, RESET = 2, SETTINGS = 3, CAMERA = 4;
        final int kind; boolean on;
        final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        IconBtn(android.content.Context ctx, int kind) { super(ctx); this.kind = kind; setClickable(true); }
        @Override public boolean onTouchEvent(MotionEvent e) {
            if (e.getActionMasked() == MotionEvent.ACTION_DOWN) { setAlpha(0.6f); performHapticFeedback(android.view.HapticFeedbackConstants.VIRTUAL_KEY); }
            else if (e.getActionMasked() == MotionEvent.ACTION_UP || e.getActionMasked() == MotionEvent.ACTION_CANCEL) setAlpha(1f);
            return super.onTouchEvent(e);
        }
        @Override protected void onDraw(Canvas c) {
            float w = getWidth(), cx = w / 2, cy = getHeight() / 2, r = w / 2 - dp(2);
            // buttons are colourless (white)
            final int col = 0xFFFFFFFF, rgb = 0x00FFFFFF;   // no colours: plain white glass buttons
            p.setStyle(Paint.Style.FILL); p.setColor(0x08101820); c.drawCircle(cx, cy, r, p);                     // transparent glass base
            p.setColor(rgb | (on ? 0x30000000 : 0x10000000)); c.drawCircle(cx, cy, r, p);                         // colour tint
            p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(dp(1.8f)); p.setColor(rgb | (on ? 0xCC000000 : 0x88000000)); c.drawCircle(cx, cy, r, p);
            String[] icon = kind == NIGHT ? (on ? SvgIcon.SUN : SvgIcon.MOON) : kind == WHEEL ? SvgIcon.WHEEL : kind == SETTINGS ? SvgIcon.SLIDERS : kind == CAMERA ? SvgIcon.CAMERA : SvgIcon.RESET;
            SvgIcon.draw(c, p, icon, cx, cy, r * 1.12f, col, 2.1f, true);
        }
    }

    // =====================================================================================
    //  Drift score HUD: points grow with speed x slip angle, the combo multiplier climbs the longer the chain lasts
    //  and with every direction switch. Let go of the drift for ~1.6 s and the score is banked; a hard hit loses it.
    // =====================================================================================
    class DriftView extends View {
        static final int IDLE = 0, DRIFT = 1, GRACE = 2, BANK = 3, CRASH = 4;
        static final float GRACE_T = 1.6f, STEP_T = 2.5f, MIN_ANGLE = 11f, MIN_KMH = 30f;
        final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        final RectF rf = new RectF();
        final float[] in = new float[4];
        final java.text.NumberFormat nf = java.text.NumberFormat.getIntegerInstance(java.util.Locale.US);
        boolean enabled = true, newBest;
        int state = IDLE, mult = 1, trans, side, best;
        float score, shown, chain, graceT, msgT, popT, showA, angle, lastKmh, flashT;
        long lastNs;

        DriftView(android.content.Context ctx) { super(ctx); best = sp.getInt("drift_best", 0); }

        void setEnabled2(boolean on) { enabled = on; if (!on) reset(); }
        void reset() { state = IDLE; score = shown = 0; chain = 0; mult = 1; trans = 0; lastKmh = 0; lastNs = 0; msgT = 0; showA = 0; invalidate(); }

        void start(int sg) { state = DRIFT; score = shown = 0; chain = 0; mult = 1; trans = 0; side = sg; graceT = GRACE_T; newBest = false; popT = 1; }

        void tick() {
            final long now = System.nanoTime();
            float dt = lastNs == 0 ? 0f : (now - lastNs) / 1e9f; lastNs = now;
            if (dt > 0.1f) dt = 0.1f;
            if (settingsLayer != null || !enabled) return;                      // settings open = game paused
            nDrift(in);
            final float kmh = in[1], ang = in[2], absA = Math.abs(ang);
            angle = absA;
            final boolean drifting = kmh > MIN_KMH && absA > MIN_ANGLE && in[0] > 0.3f;
            final int sg = ang >= 0 ? 1 : -1;
            // a sudden big loss of speed (wall, house, tree, fence) while a chain is alive = crash, the chain is lost
            if ((state == DRIFT || state == GRACE) && dt > 0 && dt < 0.1f && lastKmh - kmh > Math.max(10f, lastKmh * 0.25f)) {
                state = CRASH; msgT = 1.5f; flashT = 0.35f; mult = 1;
            }
            lastKmh = kmh;
            switch (state) {
                case IDLE: case BANK: case CRASH:
                    if (state != IDLE) { msgT -= dt; if (msgT <= 0) state = IDLE; }
                    if (drifting && (state == IDLE || msgT < 1.2f || state == BANK)) start(sg);
                    break;
                case DRIFT: case GRACE:
                    if (drifting) {
                        state = DRIFT; graceT = GRACE_T; chain += dt;
                        if (sg != side) { side = sg; trans++; flashT = 0.3f; }              // direction switch = combo up
                        final int nm = Math.min(10, 1 + (int) (chain / STEP_T) + trans);
                        if (nm > mult) { mult = nm; popT = 1f; }
                        score += kmh * absA * 0.12f * mult * dt;
                    } else {
                        state = GRACE; graceT -= dt;
                        if (graceT <= 0) {
                            if (score < 100f) { state = IDLE; }
                            else {
                                final int v = (int) score; newBest = v > best;
                                if (newBest) { best = v; pi("drift_best", best); }
                                state = BANK; msgT = 2.0f; popT = 1f;
                            }
                        }
                    }
                    break;
            }
            shown += (score - shown) * Math.min(1f, dt * 12f);
            if (popT > 0) popT = Math.max(0, popT - dt * 3.5f);
            if (flashT > 0) flashT = Math.max(0, flashT - dt);
            final float tgt = state == IDLE ? 0f : 1f;
            showA += (tgt - showA) * Math.min(1f, dt * (tgt > showA ? 14f : 6f));
            if (showA < 0.01f && tgt == 0f) showA = 0f;
            if (showA > 0f || state != IDLE) invalidate();
        }

        int tier(int m) { return m <= 1 ? 0xFF38BDF8 : m <= 3 ? 0xFF2EE59D : m <= 5 ? 0xFFFFD600 : m <= 7 ? 0xFFFF9F1C : 0xFFFF3D6E; }
        int al(int col) { return ((int) ((col >>> 24) * showA) << 24) | (col & 0xFFFFFF); }
        String fmt(float v) { return nf.format((long) v); }

        @Override protected void onDraw(Canvas c) {
            if (showA <= 0.01f) return;
            final float w = getWidth(), h = getHeight();
            final int acc = state == BANK ? 0xFF2EE59D : state == CRASH ? 0xFFFF3D3D : tier(mult);
            c.save();
            final float sc = 0.9f + 0.1f * showA; c.scale(sc, sc, w / 2, h / 2);
            if (state == CRASH) c.translate((float) Math.sin(msgT * 60) * dp(5) * Math.min(1f, (msgT - 1.1f) * 3f + 0.2f), 0);
            // glass panel
            p.setShader(null); p.setStyle(Paint.Style.FILL); p.setColor(al(0x99101318)); rf.set(0, 0, w, h); c.drawRoundRect(rf, dp(18), dp(18), p);
            if (flashT > 0) { p.setColor(al((acc & 0xFFFFFF) | ((int) (70 * flashT / 0.35f) << 24))); c.drawRoundRect(rf, dp(18), dp(18), p); }
            p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(dp(1.5f)); p.setColor(al((acc & 0xFFFFFF) | 0x66000000)); rf.set(1, 1, w - 1, h - 1); c.drawRoundRect(rf, dp(18), dp(18), p);
            // label row
            p.setStyle(Paint.Style.FILL); p.setTextAlign(Paint.Align.LEFT);
            p.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD)); p.setTextSize(dp(12)); p.setLetterSpacing(0.18f);
            p.setColor(al(acc)); final String lab = state == BANK ? "BANKED" : state == CRASH ? "CRASHED" : "DRIFT";
            c.drawText(lab, dp(16), dp(24), p);
            p.setLetterSpacing(0f);
            if (state == DRIFT || state == GRACE) {
                p.setColor(al(state == DRIFT ? 0xCCFFFFFF : 0x66FFFFFF)); p.setTextSize(dp(12));
                c.drawText(Math.round(angle) + "\u00B0", dp(16) + p.measureText("DRIFT") + dp(22), dp(24), p);
            }
            // score
            p.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD_ITALIC)); p.setTextSize(dp(38));
            p.setColor(al(state == BANK ? 0xFF2EE59D : state == CRASH ? 0xFFFF6B6B : 0xFFFFFFFF));
            p.setStrikeThruText(state == CRASH);
            final float shownV = state == BANK ? score : shown;
            c.drawText(fmt(shownV), dp(16), dp(61), p);
            p.setStrikeThruText(false);
            // multiplier badge
            final float bw = dp(62), bh = dp(38), bx = w - dp(14) - bw, by = dp(14);
            if (state == DRIFT || state == GRACE) {
                c.save(); final float k = 1f + 0.35f * popT; c.scale(k, k, bx + bw / 2, by + bh / 2);
                p.setStyle(Paint.Style.FILL); p.setColor(al((acc & 0xFFFFFF) | 0x38000000)); rf.set(bx, by, bx + bw, by + bh); c.drawRoundRect(rf, dp(12), dp(12), p);
                p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(dp(1.6f)); p.setColor(al(acc)); c.drawRoundRect(rf, dp(12), dp(12), p);
                p.setStyle(Paint.Style.FILL); p.setTextAlign(Paint.Align.CENTER); p.setTextSize(dp(26)); p.setColor(al(0xFFFFFFFF));
                c.drawText("x" + mult, bx + bw / 2, by + bh / 2 + dp(9), p);
                c.restore();
            } else if (state == BANK && newBest) {
                p.setStyle(Paint.Style.FILL); p.setTextAlign(Paint.Align.RIGHT); p.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD)); p.setTextSize(dp(12)); p.setLetterSpacing(0.1f);
                p.setColor(al(0xFFFFD600)); c.drawText("NEW BEST!", w - dp(16), dp(24), p); p.setLetterSpacing(0f);
            }
            // bar: progress to the next multiplier, drains while the chain is about to be banked / lost
            final float bx0 = dp(16), bx1 = w - dp(16), by0 = dp(72), bh2 = dp(5);
            p.setStyle(Paint.Style.FILL); p.setColor(al(0x33FFFFFF)); rf.set(bx0, by0, bx1, by0 + bh2); c.drawRoundRect(rf, bh2, bh2, p);
            float f; int bc = acc;
            if (state == DRIFT) f = mult >= 10 ? 1f : (chain % STEP_T) / STEP_T;
            else if (state == GRACE) { f = Math.max(0f, graceT / GRACE_T); bc = 0xFFFF9F1C; }
            else f = Math.max(0f, msgT / (state == BANK ? 2.0f : 1.5f));
            if (f > 0.01f) { p.setColor(al(bc)); rf.set(bx0, by0, bx0 + (bx1 - bx0) * f, by0 + bh2); c.drawRoundRect(rf, bh2, bh2, p); }
            // best
            p.setTextAlign(Paint.Align.CENTER); p.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD)); p.setTextSize(dp(10)); p.setLetterSpacing(0.12f);
            p.setColor(al(0x88FFFFFF)); c.drawText("BEST  " + fmt(best), w / 2, dp(88), p); p.setLetterSpacing(0f);
            c.restore();
        }
    }


    // =====================================================================================
    //  Straight Highway HUD (top left): small road map, "Entering collision zone in 480m", "Maintain Drift" timer.
    //  Pure Java: the road line cx(z) is the same formula as StraightMap in straight_map.h, the drift test is the same as DriftView.
    //  Collision zones repeat every ZONE_PERIOD m (1800 divides the 7200 m road tile, so the endless wrap never shifts them).
    // =====================================================================================
    class StraightHud extends View {
        static final float ZONE_PERIOD = 1800f, ZONE_START = 1200f, ZONE_LEN = 250f, NEED_T = 8f, GRACE_T = 0.6f;
        static final float MAP_W = 112f, MAP_H = 112f, AHEAD = 600f, BEHIND = 120f, SIDE = 100f;   // dp size of the map, metres shown
        final double[][] HARM = {{117.78,3,5.676},{104.52,5,5.360},{84.00,7,5.694},{32.28,9,5.053},{59.11,12,2.281},{38.64,16,0.707},{27.37,21,4.489}};
        final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG); final Path road = new Path(), zone = new Path(); final RectF rf = new RectF();
        final float[] pose = new float[3], in = new float[4];
        float dist, holdT, graceT, msgT; boolean inZone, passed, drifting; String msg = ""; int msgCol; long lastNs;

        StraightHud(android.content.Context ctx) { super(ctx); }

        // v104 hairpins: same three-arc "U" as StraightMap::hpX in straight_map.h (tip to the left for +1, right for -1)
        final double[] HPZ = {955, 2540, 4160, 5590}, HPS = {-1, -1, 1, -1}; final double HP_R = 45.0, HP_AL = 1.4311699866353502;
        double hpX(double z) {
            final double a = HP_R * Math.sin(HP_AL), ca = Math.cos(HP_AL); double r = 0;
            for (int i = 0; i < HPZ.length; i++) {
                double t = (z - HPZ[i]) % 7200.0; if (t < 0) t += 7200.0; if (t >= 4 * a) continue; double x;
                if (t < a) { double q = t / HP_R; x = HP_R * (1 - Math.sqrt(1 - q * q)); }
                else if (t < 3 * a) { double q = (t - 2 * a) / HP_R; x = HP_R * (1 + Math.sqrt(1 - q * q) - 2 * ca); }
                else { double q = (4 * a - t) / HP_R; x = HP_R * (1 - Math.sqrt(1 - q * q)); }
                r += HPS[i] * x;
            }
            return r;
        }
        // v122 slalom zones: same formula as StraightMap::slX in straight_map.h
        final double[] SLZ = {2750, 6350}; final double SL_LEN = 750.0, SL_A = 20.0, SL_LAM = 250.0;
        double slX(double z) {
            double r = 0;
            for (double z0 : SLZ) { double u = (z - z0) % 7200.0; if (u < 0) u += 7200.0; if (u < SL_LEN) { final double e = Math.sin(Math.PI * u / SL_LEN); r += SL_A * e * e * Math.sin(2 * Math.PI * u / SL_LAM); } }
            return r;
        }
        double cx(double z) { final double T = 6.283185307179586 / 7200.0; double r = 0; for (double[] h : HARM) r += h[0] * Math.sin(T * h[1] * z + h[2]); return r + hpX(z) + slX(z); }
        float rel(float z) { float m = (z - ZONE_START) % ZONE_PERIOD; return m < 0 ? m + ZONE_PERIOD : m; }   // 0 .. PERIOD: metres since the last zone start

        void tick() {
            final long now = System.nanoTime(); float dt = lastNs == 0 ? 0f : (now - lastNs) / 1e9f; lastNs = now; if (dt > 0.1f) dt = 0.1f;
            if (getVisibility() != View.VISIBLE || settingsLayer != null) return;
            nCarPose(pose); nDrift(in);
            final float r = rel(pose[1]);
            final boolean was = inZone; inZone = r < ZONE_LEN;
            dist = inZone ? 0f : ZONE_PERIOD - r;
            drifting = in[1] > 30f && Math.abs(in[2]) > 11f && in[0] > 0.3f;
            if (inZone && !was) { holdT = 0; graceT = 0; passed = false; msgT = 0; }
            if (inZone) {
                if (!passed) {
                    if (drifting) { holdT += dt; graceT = GRACE_T; } else if (graceT > 0) graceT -= dt; else holdT = 0;
                    if (holdT >= NEED_T) { passed = true; msg = "ZONE CLEARED"; msgCol = 0xFF2EE59D; msgT = 2.5f; }
                }
            } else if (was && !passed) { msg = "ZONE FAILED"; msgCol = 0xFFFF5252; msgT = 2.5f; }
            if (msgT > 0) msgT -= dt;
            invalidate();
        }

        void text(Canvas c, String s, float x, float y, float sizeDp, int col, Paint.Align al) {
            p.setStyle(Paint.Style.FILL); p.setTextAlign(al); p.setTextSize(dp(sizeDp)); p.setColor(col);
            p.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD)); p.setShadowLayer(dp(2), 0, 0, 0xFF000000); c.drawText(s, x, y, p); p.clearShadowLayer();
        }

        @Override protected void onDraw(Canvas c) {
            final float w = dp(MAP_W), h = dp(MAP_H), cr = dp(14);
            // ---- road map: +Z is up, the car sits near the bottom ----
            p.setStyle(Paint.Style.FILL); p.setColor(0x99101318); rf.set(0, 0, w, h); c.drawRoundRect(rf, cr, cr, p);
            c.save(); final Path clip = new Path(); clip.addRoundRect(rf, cr, cr, Path.Direction.CW); c.clipPath(clip);
            final float sy = h / (AHEAD + BEHIND), sx = w / (2 * SIDE), carY = h - BEHIND * sy, carX = w / 2f;
            final double cz = pose[1], cxCar = cx(cz);
            road.reset(); zone.reset(); boolean first = true, zf = true;
            for (float dz = -BEHIND; dz <= AHEAD; dz += 3f) {
                final float px = carX + (float) (cx(cz + dz) - cxCar) * sx, py = carY - dz * sy;
                if (first) { road.moveTo(px, py); first = false; } else road.lineTo(px, py);
                final float rr = rel((float) (cz + dz));
                if (rr < ZONE_LEN) { if (zf) { zone.moveTo(px, py); zf = false; } else zone.lineTo(px, py); } else zf = true;
            }
            p.setStyle(Paint.Style.STROKE); p.setStrokeCap(Paint.Cap.ROUND); p.setStrokeJoin(Paint.Join.ROUND);
            p.setStrokeWidth(dp(6)); p.setColor(0xFF3A3F47); c.drawPath(road, p);
            p.setStrokeWidth(dp(1.2f)); p.setColor(0x88FFFFFF); c.drawPath(road, p);
            p.setStrokeWidth(dp(6)); p.setColor(0xFFFF3D3D); c.drawPath(zone, p);
            p.setStyle(Paint.Style.FILL); p.setColor(0xFFFFFFFF);   // car arrow
            final Path ar = new Path(); ar.moveTo(carX, carY - dp(7)); ar.lineTo(carX + dp(5), carY + dp(5)); ar.lineTo(carX, carY + dp(2)); ar.lineTo(carX - dp(5), carY + dp(5)); ar.close(); c.drawPath(ar, p);
            c.restore();
            p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(dp(1.5f)); p.setColor(0x44FFFFFF); c.drawRoundRect(rf, cr, cr, p);
            // ---- text lines under the map ----
            final float ty = h + dp(18);
            if (msgT > 0) { text(c, msg, 0, ty, 15, msgCol, Paint.Align.LEFT); return; }
            if (!inZone) {
                final int d = Math.max(0, Math.round(dist / 10f) * 10);
                text(c, "Entering collision zone in " + d + "m", 0, ty, 14, d < 150 ? 0xFFFFB74D : 0xFFFFFFFF, Paint.Align.LEFT);
            } else {
                final boolean ok = drifting || graceT > 0;
                text(c, passed ? "ZONE CLEARED" : "Maintain Drift", 0, ty, 15, passed ? 0xFF2EE59D : ok ? 0xFF2EE59D : 0xFFFF5252, Paint.Align.LEFT);
                final float bw = dp(150), by = ty + dp(8), bh = dp(8), f = Math.min(1f, holdT / NEED_T);
                p.setStyle(Paint.Style.FILL); p.setColor(0x55FFFFFF); rf.set(0, by, bw, by + bh); c.drawRoundRect(rf, bh / 2, bh / 2, p);
                p.setColor(ok ? 0xFF2EE59D : 0xFFFF5252); rf.set(0, by, Math.max(bh, bw * f), by + bh); c.drawRoundRect(rf, bh / 2, bh / 2, p);
                text(c, String.format(java.util.Locale.US, "%.1fs / %.0fs", Math.min(holdT, NEED_T), NEED_T), bw + dp(8), by + bh, 13, 0xFFFFFFFF, Paint.Align.LEFT);
            }
        }
    }

    // round speedometer: dark dial, teal progress arc (turns red near the top), tick marks, needle and a digital read-out box
    class SpeedView extends View {
        float kmh, shown;
        final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        final RectF rf = new RectF();
        SpeedView(android.content.Context ctx) { super(ctx); }
        boolean mph;
        float disp(float v) { return mph ? v * 0.621371f : v; }
        void set(float v) { final float old = shown; kmh = v; shown += (v - shown) * 0.35f; if (Math.abs(v - shown) < 0.2f) shown = v; if (Math.abs(shown - old) > 0.05f) invalidate(); }
        @Override protected void onDraw(Canvas c) {
            final float w = getWidth(), h = getHeight(), cx = w / 2f, cy = h / 2f, R = Math.min(w, h) / 2f - dp(2);
            final float max = mph ? 150f : 240f, f = Math.min(1f, Math.max(0f, disp(shown) / max));
            final float A0 = 135f, SW = 270f;
            p.setShader(null); p.setStyle(Paint.Style.FILL); p.setColor(0x99101318); c.drawCircle(cx, cy, R, p);                       // dial face
            p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(dp(1.5f)); p.setColor(0x44FFFFFF); c.drawCircle(cx, cy, R, p);
            final float ar = R - dp(7); rf.set(cx - ar, cy - ar, cx + ar, cy + ar);
            p.setStrokeCap(Paint.Cap.ROUND); p.setStrokeWidth(dp(6));
            p.setColor(0x33FFFFFF); c.drawArc(rf, A0, SW, false, p);                                                              // track
            final float redF = 0.82f;
            p.setColor(0xFF19E3C8); c.drawArc(rf, A0, SW * Math.min(f, redF), false, p);                                          // teal progress
            if (f > redF) { p.setColor(0xFFFF3D3D); c.drawArc(rf, A0 + SW * redF, SW * (f - redF), false, p); }                  // red zone
            p.setStrokeCap(Paint.Cap.BUTT);
            p.setStyle(Paint.Style.STROKE);                                                                                         // ticks + labels
            final int steps = 12;
            for (int i = 0; i <= steps; i++) {
                final double a = Math.toRadians(A0 + SW * i / steps); final boolean major = (i % 2 == 0);
                final float r1 = ar - dp(7), r2 = r1 - dp(major ? 7 : 4);
                p.setStrokeWidth(dp(major ? 1.8f : 1.1f)); p.setColor(i / (float) steps > redF ? 0xFFFF6B6B : 0xCCFFFFFF);
                c.drawLine(cx + (float) Math.cos(a) * r1, cy + (float) Math.sin(a) * r1, cx + (float) Math.cos(a) * r2, cy + (float) Math.sin(a) * r2, p);
            }
            p.setStyle(Paint.Style.FILL); p.setTextAlign(Paint.Align.CENTER); p.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD)); p.setTextSize(dp(8.5f)); p.setColor(0xAAFFFFFF);
            for (int i = 0; i <= steps; i += 2) {
                final double a = Math.toRadians(A0 + SW * i / steps); final float rl = ar - dp(24);
                c.drawText(String.valueOf(Math.round(max * i / steps)), cx + (float) Math.cos(a) * rl, cy + (float) Math.sin(a) * rl + dp(3), p);
            }
            final double na = Math.toRadians(A0 + SW * f);                                                                          // needle
            final float nl = ar - dp(12), tx = cx + (float) Math.cos(na) * nl, ty = cy + (float) Math.sin(na) * nl;
            p.setStyle(Paint.Style.STROKE); p.setStrokeCap(Paint.Cap.ROUND); p.setStrokeWidth(dp(5)); p.setColor(0x33FF2A2A); c.drawLine(cx, cy, tx, ty, p);
            p.setStrokeWidth(dp(2.4f)); p.setColor(0xFFFF3030); c.drawLine(cx, cy, tx, ty, p);
            p.setStyle(Paint.Style.FILL); p.setColor(0xFF1B1F26); c.drawCircle(cx, cy, dp(7), p); p.setColor(0xFFFF3030); c.drawCircle(cx, cy, dp(3.2f), p);
            final float bw = R * 0.80f, bh = dp(20), by = cy + R * 0.50f;                                                           // digital box
            p.setColor(0xCC05070A); c.drawRoundRect(new RectF(cx - bw / 2, by, cx + bw / 2, by + bh), dp(5), dp(5), p);
            p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(dp(1)); p.setColor(0x66FFFFFF); c.drawRoundRect(new RectF(cx - bw / 2, by, cx + bw / 2, by + bh), dp(5), dp(5), p);
            p.setStyle(Paint.Style.FILL); p.setColor(0xFFFFFFFF); p.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD_ITALIC)); p.setTextSize(dp(17));
            c.drawText(String.valueOf((int) disp(kmh)), cx, by + bh - dp(4.5f), p);
            p.setTextSize(dp(7.5f)); p.setColor(0xAAFFFFFF); p.setTextAlign(Paint.Align.CENTER); c.drawText(mph ? "MPH" : "KM/H", cx, by - dp(4), p);
        }
    }



    // =====================================================================================
    //  Modern line icons: real SVG path data (24 x 24 viewBox, 2 px round-cap strokes, Lucide style) parsed at runtime.
    // =====================================================================================


    // =====================================================================================
    //  Settings: Graphics / Sound / HUD / Control tabs. Custom-drawn controls, values kept in SharedPreferences.
    // =====================================================================================
    interface BoolCb { void on(boolean v); }
    interface IntCb { void on(int v); }
    interface FloatCb { void on(float v); }
    interface Fmt { String f(float v); }

    // ---- time of day ----
    static final String[] TOD_EN = {"Morning", "Noon", "Afternoon", "Sunset", "Dusk", "Night"};
    IconBtn todBtn;
    void applyTod() {
        final int i = Math.max(0, Math.min(5, gi("tod_idx", 1)));
        nTimeOfDay(i);
        if (todBtn != null) { todBtn.on = i <= 3; todBtn.invalidate(); }      // sun icon by day, moon icon at dusk / night
    }

    // ---- cameras ----
    static final String[] CAM_NAMES = {"Third Person", "Close Chase", "Bonnet", "Cockpit", "Dashboard"};
    TextView camTv;
    void showCamLabel(int m) { if (camTv == null) return; camTv.setText(CAM_NAMES[m]);
        if (camTv.getCompoundDrawables()[0] == null) {      // svg camera icon (no emoji) in front of the label
            final int isz = (int) dp(18);
            android.graphics.drawable.Drawable ic = new android.graphics.drawable.Drawable() {
                final Paint ip = new Paint(Paint.ANTI_ALIAS_FLAG);
                @Override public void draw(Canvas c) { SvgIcon.draw(c, ip, SvgIcon.CAMERA, isz / 2f, isz / 2f, isz, 0xFFFFFFFF, 2.2f, false); }
                @Override public void setAlpha(int a) {} @Override public void setColorFilter(android.graphics.ColorFilter cf) {}
                @Override public int getOpacity() { return android.graphics.PixelFormat.TRANSLUCENT; }
                @Override public int getIntrinsicWidth() { return isz; } @Override public int getIntrinsicHeight() { return isz; }
            };
            ic.setBounds(0, 0, isz, isz); camTv.setCompoundDrawables(ic, null, null, null); camTv.setCompoundDrawablePadding((int) dp(8));
        }
        camTv.animate().cancel(); camTv.setAlpha(1f); camTv.animate().alpha(0f).setStartDelay(1300).setDuration(500).start(); }
    void applyCam() {
        nCamSet(gf("cam_smooth", 1f), gf("cam_dist", 1f), gf("cam_height", 1f), gf("cam_look", 1f), gb("cam_shake", false) ? 1 : 0);
        nCamMode(Math.max(0, Math.min(4, gi("cam_mode", 0))));
    }

    float gf(String k, float d) { return sp.getFloat(k, d); }
    int gi(String k, int d) { return sp.getInt(k, d); }
    boolean gb(String k, boolean d) { return sp.getBoolean(k, d); }
    void pf(String k, float v) { sp.edit().putFloat(k, v).apply(); }
    void pi(String k, int v) { sp.edit().putInt(k, v).apply(); }
    void pb(String k, boolean v) { sp.edit().putBoolean(k, v).apply(); }

    // ---- Auto FPS: lowers the graphics step by step until the game holds about 30 fps (saved settings are not changed) ----
    int autoStep = 0, autoSlow = 0, autoLastF = 0; long autoLastNs = 0; boolean autoRunning = false;
    final Handler autoH = new Handler();
    final Runnable autoTick = new Runnable() { public void run() {
        final long now = System.nanoTime(); final double fps = (frames - autoLastF) * 1e9 / Math.max(1L, now - autoLastNs);
        autoLastF = frames; autoLastNs = now;
        if (gl != null && gb("gfx_auto", false) && hasWindowFocus() && settingsLayer == null && fps > 3.0) {   // skip menus, pause and loading stalls
            final int target = gi("fps_cap", 0) == 1 ? 30 : new int[]{30, 45, 60}[Math.max(0, Math.min(2, gi("auto_target", 0)))];
            autoSlow = fps < target - 1.5 ? autoSlow + 1 : 0;
            if (autoSlow >= 2 && autoStep < 8) { if (autoRaised) autoFloor = autoStep + 1; autoRaised = false; autoStep++; autoSlow = 0; pi("auto_step", autoStep); autoApply(); }
            autoFast = target < 60 && fps > Math.min(56.0, target * 1.35) ? autoFast + 1 : 0;
            if (autoFast >= 15 && autoStep > autoFloor) { autoStep--; autoFast = 0; autoRaised = true; pi("auto_step", autoStep); applyRes(); applyGfx(); }   // headroom for ~16 s: give quality back
        } else { autoSlow = 0; autoFast = 0; }
        if (gl != null && gb("gfx_dynres", false) && !gb("gfx_auto", false) && hasWindowFocus() && settingsLayer == null && fps > 3.0) dynRes(fps);
        autoH.postDelayed(this, 2000);
    } };
    int dynLo = 0, dynHi = 0;
    int dynH = 0;   // current dynamic render height (0 = the Resolution setting)
    void dynRes(double fps) {
        android.util.DisplayMetrics dm = new android.util.DisplayMetrics();
        getWindowManager().getDefaultDisplay().getRealMetrics(dm);
        final int sw = Math.max(dm.widthPixels, dm.heightPixels), sh = Math.min(dm.widthPixels, dm.heightPixels);
        final int set = new int[]{480, 720, 1080, 0}[Math.max(0, Math.min(3, gi("gfx_res", 0)))];
        final int top = set == 0 ? sh : Math.min(set, sh), low = Math.min(420, top);
        final int cur = dynH == 0 ? top : dynH;
        int next = cur;
        dynLo = fps < (gi("fps_cap", 0) == 1 ? 27.0 : 40.0) ? dynLo + 1 : 0; dynHi = fps > 55.0 ? dynHi + 1 : 0;
        if (dynLo >= 3) next = Math.max(low, cur - 100);            // slow for ~6 s: one bigger step instead of many small hitches
        else if (dynHi >= 10) next = Math.min(top, cur + 100);      // fast for ~20 s   // the gap between 40 and 55 stops it bouncing up and down
        if (next != cur) { dynLo = dynHi = 0; dynH = next; gl.getHolder().setFixedSize(Math.round(sw * (next / (float) sh)), next); }
    }
    int autoFast = 0, autoFloor = 0; boolean autoRaised = false;   // autoFloor: a level that proved too slow is not tried again this session
    void autoStart() {
        if (!autoRunning && gb("gfx_auto", false)) { final int rq = recommendQuality(); autoStep = gi("auto_step", rq == 0 ? 4 : (rq == 1 ? 2 : 0)); applyRes(); applyGfx(); }   // start from what worked last time, else from the phone's RAM / CPU
        if (!autoRunning) { autoRunning = true; autoLastF = frames; autoLastNs = System.nanoTime(); autoH.postDelayed(autoTick, 2000); } }
    void autoApply() {
        if (gl == null || !gb("gfx_auto", false) || autoStep == 0) return;
        final int k = autoStep;
        if (k >= 1) { nShadows(0); nSpeedFx(0); }
        if (k >= 2) { nBloom(0); nGrassDist(0.25f); nSoilTex(0f); }
        if (k >= 3) { nQuality(0); nGrassMode(2); nTreeDist(1000f, 80f); }
        if (k >= 5) { nSuperSmooth(1); nGrassOff(1); nViewDist(0.6f); nTraffic(0); }
        if (k >= 7) { nViewDist(0.4f); nTreeDist(500f, 60f); }
        if (k >= 8) { nTreeDist(200f, 60f); nGrassDist(0.1f); }
        final int th0 = k >= 8 ? 270 : k >= 7 ? 320 : (k >= 6 ? 360 : (k >= 4 ? 420 : 0));
        if (th0 > 0) {
            android.util.DisplayMetrics dm = new android.util.DisplayMetrics();
            getWindowManager().getDefaultDisplay().getRealMetrics(dm);
            final int sw = Math.max(dm.widthPixels, dm.heightPixels), sh = Math.min(dm.widthPixels, dm.heightPixels);
            final int minRes = new int[]{270, 360, 480, 720}[Math.max(0, Math.min(3, gi("auto_minres", 0)))];   // user's "Auto lowest resolution"
            final int setH = new int[]{480, 720, 1080, 0}[Math.max(0, Math.min(3, gi("gfx_res", 0)))];
            final int cap = setH == 0 ? sh : Math.min(setH, sh);   // auto never renders above the Resolution setting
            final int th = Math.min(cap, Math.max(th0, minRes));
            if (th < sh) gl.getHolder().setFixedSize(Math.round(sw * (th / (float) sh)), th);
        }
    }

    // ---- apply (called at start, and by every control when it changes) ----
    void applyAll() { applyRes(); applyGfx(); autoStart(); applyTod(); applySound(); applyHud(); applyControl(); applyDrive(); applyCam(); }

    void applyRes() {
        dynH = 0;
        if (gl == null) return;   // 3D view not created yet (lobby)
        // render the 3D scene at a lower resolution and let the GPU scale it up: big FPS win on high-res phones
        android.util.DisplayMetrics dm = new android.util.DisplayMetrics();
        getWindowManager().getDefaultDisplay().getRealMetrics(dm);
        final int sw = Math.max(dm.widthPixels, dm.heightPixels), sh = Math.min(dm.widthPixels, dm.heightPixels);
        final int th0 = new int[]{480, 720, 1080, 0}[Math.max(0, Math.min(3, gi("gfx_res", 0)))];
        final int th = th0;   // "Fast" really renders at 480p
        if (th == 0 || th >= sh) gl.getHolder().setSizeFromLayout();
        else { float sc = th / (float) sh; gl.getHolder().setFixedSize(Math.round(sw * sc), Math.round(sh * sc)); }
    }
    // the preset's own settings (used by the Graphics quality buttons and by the first-start recommendation)
    void presetPrefs(int v) {
        final int lv = Math.max(0, v - 1);       // 0 super smooth / 1 low -> low settings, 2 normal, 3 high
        pi("gfx_res", v == 3 ? 2 : (v == 2 ? 1 : 0));                       // Super smooth + Low 480p / Normal 720p / High 1080p
        pb("gfx_nature", lv != 0);
        pb("gfx_tyre", true);
        pb("gfx_speedfx", v == 3);                // motion effects: High only
        pb("gfx_shadows", v >= 2);               // shadows: Normal / High
        pb("gfx_bloom", v >= 2);                 // bloom: Normal / High
        pb("gfx_traffic", v != 0);               // traffic: off in Super smooth
    }
    // graphics preset recommended for this phone from its RAM and CPU: 0 Super smooth, 1 Low, 2 Normal, 3 High
    int recommendQuality() {
        android.app.ActivityManager am = (android.app.ActivityManager) getSystemService(Context.ACTIVITY_SERVICE);
        android.app.ActivityManager.MemoryInfo mi = new android.app.ActivityManager.MemoryInfo(); am.getMemoryInfo(mi);
        final double gb = mi.totalMem / 1073741824.0;            // reported RAM is a bit below the advertised size
        final int cores = Runtime.getRuntime().availableProcessors();
        long khz = 0;
        for (int c = 0; c < cores; c++) {
            try (java.io.BufferedReader r = new java.io.BufferedReader(new java.io.FileReader("/sys/devices/system/cpu/cpu" + c + "/cpufreq/cpuinfo_max_freq"))) {
                khz = Math.max(khz, Long.parseLong(r.readLine().trim()));
            } catch (Exception e) { /* not readable on some phones */ }
        }
        int q = (am.isLowRamDevice() || gb < 3.0) ? 0 : (gb < 4.5 ? 1 : (gb < 7.4 ? 2 : 3));
        if (cores < 8 || (khz > 0 && khz < 2100000)) q = Math.min(q, 1);
        else if (khz > 0 && khz < 2600000) q = Math.min(q, 2);
        return q;
    }
    void applyGfx() { if (!sp.contains("gfx_quality2") && !sp.contains("gfx_quality")) { final int rq = recommendQuality(); pi("gfx_quality2", rq); presetPrefs(rq); applyRes(); }   // first start: pick the preset for this phone
        if (!sp.contains("gfx_quality2") && sp.contains("gfx_quality")) pi("gfx_quality2", gi("gfx_quality", 1) + 1);   // older saves: Low/Normal/High moved one place right
        nTexQ(gi("gfx_tex", 0) - 1); final int q2 = gi("gfx_quality2", 1); nSuperSmooth(q2 == 0 ? 1 : 0); nRainRoad(gb("gfx_rainroad", false)); nTraffic((lan == null || !lan.inRoom()) && gb("gfx_traffic", true) ? 1 : 0); nBackfire(gb("gfx_backfire", true) ? 1 : 0); nSpeedFx(gb("gfx_speedfx", false) ? 1 : 0); nBloom(gb("gfx_bloom", true) ? 1 : 0); nTaau(gi("gfx_taau_mode", recommendQuality() >= 2 ? 2 : 0));   /* weak phones start with TAAU off (less memory + GPU) */ nShadows(gb("gfx_shadows", true) ? 1 : 0); nQuality(Math.max(0, q2 - 1)); nViewDist(q2 == 0 ? 0.75f : 1f);   /* draw distance follows the preset (native code already scales Low 0.55x, High 1.4x) */ nTreeDist(q2 == 0 ? 1000f : (q2 == 1 ? 1500f : (q2 == 2 ? 2000f : 3500f)), q2 <= 1 ? 90f : (q2 == 2 ? 100f : 150f)); nAssists(gb("drv_abs", true) ? 1 : 0, gb("drv_tcs", true) ? 1 : 0, gb("drv_esc", true) ? 1 : 0, gf("drv_thrcurve", 1.35f), gf("drv_brkcurve", 1.25f)); nGrassDist(q2 <= 1 ? 0.4f : (q2 == 2 ? 0.55f : 1f)); nSoilTex(q2 == 0 ? 0f : (q2 == 1 ? 0.6f : (q2 == 2 ? 0.9f : 1.2f)));   /* soil texture follows the graphics quality preset */ nGrassOff(q2 == 0 || !gb("gfx_grass", true) ? 1 : 0); nGrassMode(q2 <= 2 ? 2 : 0);   /* grass follows the graphics quality preset */ nGfx(gf("gfx_fov", 57f) * (float) Math.PI / 180f, gb("gfx_tyre", true) ? 1 : 0, gb("gfx_nature", false) ? 1 : 0);   autoApply(); }
    void applySound() { engine.master = gf("snd_master", 0.8f); engine.eng = gf("snd_engine", 1f); engine.skid = gf("snd_skid", 0.8f); engine.brake = gf("snd_brake", 0.8f); }
    void applyHud() {
        speed.setVisibility(gb("hud_speed", true) ? View.VISIBLE : View.GONE);
        speed.mph = gi("hud_unit", 0) == 1; speed.invalidate();
        mapShown = gb("hud_map", true) && sp.getInt("map_idx", 0) == 0;   // no minimap on the Straight Highway
        mapDp = new int[]{100, 128, 160}[Math.max(0, Math.min(2, gi("hud_mapsize", 1)))];
        miniMap.setVisibility(mapShown ? View.VISIBLE : View.GONE);
        strHudOn = gb("hud_map", true) && sp.getInt("map_idx", 0) == 1;   // Straight Highway: the road HUD instead of the minimap
        strHud.setVisibility(strHudOn ? View.VISIBLE : View.GONE);
        miniMap.applySize();
        layoutTop();
        fpsTv.setVisibility(gb("hud_fps2", true) ? View.VISIBLE : View.GONE);
        driftView.setEnabled2(false);
        final float a = gf("hud_alpha", 1f);
        for (View v : ctlViews) v.setAlpha(a);
        wheelView.setAlpha(a);
    }
    // driving options: assists, gearbox, road condition, brake fade, handbrake + counter-steer strength, telemetry overlay
    void applyDrive() {
        final boolean manual = gi("drv_gearbox", 0) == 1;
        nDriveCfg(gb("drv_drift", true) ? 1 : 0, gb("drv_steerassist", true) ? 1 : 0, manual ? 1 : 0, gi("drv_road", 0), gb("drv_fade", false) ? 1 : 0, gf("drv_hbstr", 0.55f), gf("drv_counter", 0.5f));
        final int vis = manual ? View.VISIBLE : View.GONE; if (shiftUp != null) shiftUp.setVisibility(vis); if (shiftDn != null) shiftDn.setVisibility(vis);
        if (teleTv != null) teleTv.setVisibility(gb("dbg_tele", false) ? View.VISIBLE : View.GONE);
    }
    void applyControl() {
        nSens(gf("ctl_steer", 1.8f));
        nCamCfg(gf("ctl_cam", 1f), gb("ctl_cam_auto", true) ? 1 : 0, gb("ctl_cam_inv", false) ? 1 : 0);
        haptic = gb("ctl_haptic", true);
        setWheelMode(gi("ctl_mode", 0) == 1);
    }
    void setWheelMode(boolean on) {   // controls switch: buttons <-> steering wheel
        wheelBtn.on = on; wheelBtn.invalidate(); nWheelMode(on ? 1 : 0);
        wheelView.setVisibility(on ? View.VISIBLE : View.GONE);
        bl.setVisibility(on ? View.GONE : View.VISIBLE); br.setVisibility(on ? View.GONE : View.VISIBLE);
    }

    // ---- small custom widgets ----
    class Toggle extends View {
        boolean on; final int accent; final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        Toggle(Context ctx, boolean on, int accent, final BoolCb cb) {
            super(ctx); this.on = on; this.accent = accent; setClickable(true);
            setOnClickListener(new View.OnClickListener() { public void onClick(View v) { Toggle.this.on = !Toggle.this.on; invalidate(); cb.on(Toggle.this.on); } });
        }
        @Override protected void onMeasure(int w, int h) { setMeasuredDimension((int) dp(48), (int) dp(28)); }
        @Override protected void onDraw(Canvas c) {
            float w = getWidth(), h = getHeight(), r = h / 2;
            p.setStyle(Paint.Style.FILL); p.setColor(on ? 0x55FFFFFF : 0x14FFFFFF); c.drawRoundRect(new RectF(0, 0, w, h), r, r, p);
            p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(dp(1.2f)); p.setColor(on ? 0xCCFFFFFF : 0x66FFFFFF); c.drawRoundRect(new RectF(dp(0.6f), dp(0.6f), w - dp(0.6f), h - dp(0.6f)), r, r, p); p.setStyle(Paint.Style.FILL);
            p.setColor(on ? 0xFFFFFFFF : 0xFFAEB6C2); c.drawCircle(on ? w - r : r, r, r - dp(3.5f), p);
        }
    }

    class Slider extends View {
        final float min, max, step; float val; final int accent; final FloatCb cb; final TextView label; final Fmt fmt;
        final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        Slider(Context ctx, float min, float max, float step, float val, int accent, Fmt fmt, TextView label, FloatCb cb) {
            super(ctx); this.min = min; this.max = max; this.step = step; this.val = val; this.accent = accent; this.fmt = fmt; this.label = label; this.cb = cb;
            label.setText(fmt.f(val));
        }
        @Override protected void onMeasure(int w, int h) { setMeasuredDimension((int) dp(190), (int) dp(38)); }
        @Override protected void onDraw(Canvas c) {
            float w = getWidth(), cy = getHeight() / 2f, pad = dp(11), tw = w - 2 * pad, f = (val - min) / (max - min);
            p.setStyle(Paint.Style.STROKE); p.setStrokeCap(Paint.Cap.ROUND); p.setStrokeWidth(dp(5));
            p.setColor(0x33FFFFFF); c.drawLine(pad, cy, w - pad, cy, p);
            p.setColor(accent | 0xFF000000); c.drawLine(pad, cy, pad + tw * f, cy, p);
            p.setStyle(Paint.Style.FILL); p.setColor(0xFFFFFFFF); c.drawCircle(pad + tw * f, cy, dp(9), p);
            p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(dp(2.5f)); p.setColor(accent | 0xFF000000); c.drawCircle(pad + tw * f, cy, dp(9), p);
        }
        @Override public boolean onTouchEvent(MotionEvent e) {
            if (getParent() != null) getParent().requestDisallowInterceptTouchEvent(true);
            float pad = dp(11), f = Math.max(0f, Math.min(1f, (e.getX() - pad) / (getWidth() - 2 * pad)));
            float v = min + f * (max - min); if (step > 0) v = Math.round(v / step) * step; v = Math.max(min, Math.min(max, v));
            if (v != val) { val = v; label.setText(fmt.f(v)); invalidate(); if (e.getActionMasked() != MotionEvent.ACTION_CANCEL) cb.on(v); }
            return true;
        }
    }

    class SvgView extends View {
        final String[] ic; final int col; final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        SvgView(Context ctx, String[] ic, int col) { super(ctx); this.ic = ic; this.col = col; setClickable(true); }
        @Override protected void onDraw(Canvas c) { SvgIcon.draw(c, p, ic, getWidth() / 2f, getHeight() / 2f, Math.min(getWidth(), getHeight()) * 0.6f, col, 2.2f, false); }
    }

    TextView tv(String text, float sizeSp, int color, boolean bold) {
        TextView t = new TextView(this); t.setText(text); t.setTextSize(sizeSp); t.setTextColor(color);
        t.setTypeface(Typeface.create(bold ? "sans-serif-medium" : "sans-serif", Typeface.NORMAL)); return t;
    }
    GradientDrawable pill(int fill, int stroke, float radiusDp) {
        GradientDrawable g = new GradientDrawable(); g.setColor(fill); g.setCornerRadius(dp(radiusDp)); if (stroke != 0) g.setStroke((int) dp(1.2f), stroke); return g;
    }
    View divider() { View v = new View(this); v.setBackgroundColor(0x16FFFFFF); v.setLayoutParams(new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 1)); return v; }

    void addRow(LinearLayout ll, String title, String desc, View widget) {
        LinearLayout r = new LinearLayout(this); r.setOrientation(LinearLayout.HORIZONTAL); r.setGravity(Gravity.CENTER_VERTICAL);
        r.setPadding(0, (int) dp(9), 0, (int) dp(9));
        LinearLayout left = new LinearLayout(this); left.setOrientation(LinearLayout.VERTICAL);
        left.addView(tv(title, 14.5f, 0xFFFFFFFF, true));
        if (desc != null) left.addView(tv(desc, 11f, 0x88FFFFFF, false));
        r.addView(left, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)); r.addView(widget);
        ll.addView(r); ll.addView(divider());
    }
    void toggle(LinearLayout ll, int acc, String title, String desc, final String key, boolean def, final BoolCb cb) {
        addRow(ll, title, desc, new Toggle(this, gb(key, def), acc, new BoolCb() { public void on(boolean v) { pb(key, v); cb.on(v); } }));
    }
    void slider(LinearLayout ll, int acc, String title, String desc, final String key, float def, float min, float max, float step, Fmt fmt, final FloatCb cb) {
        LinearLayout w = new LinearLayout(this); w.setOrientation(LinearLayout.HORIZONTAL); w.setGravity(Gravity.CENTER_VERTICAL);
        TextView lab = tv("", 13f, acc | 0xFF000000, true); lab.setGravity(Gravity.END); lab.setMinWidth((int) dp(52));
        w.addView(new Slider(this, min, max, step, gf(key, def), acc, fmt, lab, new FloatCb() { public void on(float v) { pf(key, v); cb.on(v); } }));
        w.addView(lab); addRow(ll, title, desc, w);
    }
    void seg(LinearLayout ll, final int acc, String title, String desc, final String key, int def, String[] opts, final IntCb cb) {
        LinearLayout row = new LinearLayout(this); row.setOrientation(LinearLayout.HORIZONTAL); row.setBackground(pill(0x22FFFFFF, 0, 14)); row.setPadding((int) dp(3), (int) dp(3), (int) dp(3), (int) dp(3));
        final TextView[] t = new TextView[opts.length];
        for (int i = 0; i < opts.length; i++) {
            t[i] = tv(opts[i], 12f, 0xCCFFFFFF, true); t[i].setGravity(Gravity.CENTER); final int hp = opts.length > 4 ? 5 : 11; t[i].setPadding((int) dp(hp), (int) dp(6), (int) dp(hp), (int) dp(6)); row.addView(t[i]);
            final int idx = i;
            t[i].setOnClickListener(new View.OnClickListener() { public void onClick(View v) { styleSeg(t, idx, acc); pi(key, idx); cb.on(idx); } });
        }
        styleSeg(t, Math.max(0, Math.min(opts.length - 1, gi(key, def))), acc); addRow(ll, title, desc, row);
    }
    void styleSeg(TextView[] t, int sel, int acc) {
        for (int i = 0; i < t.length; i++) {
            if (i == sel) { t[i].setBackground(pill(0x33FFFFFF, 0xCCFFFFFF, 11)); t[i].setTextColor(0xFFFFFFFF); } else { t[i].setBackground(null); t[i].setTextColor(0xCCFFFFFF); }
        }
    }

    // ---- the tabs (grouped, no duplicates) ----
    static final int ACC_GFX = 0xFFFFFF, ACC_SND = 0xFFFFFF, ACC_HUD = 0xFFFFFF, ACC_CTL = 0xFFFFFF, ACC_CAM = 0xFFFFFF;
    void section(LinearLayout ll, String name) {
        TextView t = tv(name.toUpperCase(), 11f, 0xFF7FA6FF, true); t.setLetterSpacing(0.12f);
        t.setPadding(0, (int) dp(ll.getChildCount() == 0 ? 2 : 16), 0, (int) dp(2)); ll.addView(t);
        View d = new View(this); d.setBackgroundColor(0x337FA6FF); ll.addView(d, new LinearLayout.LayoutParams(-1, 1));
    }
    void buildTab(LinearLayout ll, int tab) {
        if (tab == 0) {
            section(ll, "Quality");
            seg(ll, ACC_GFX, "Graphics quality", "Recommended for this phone: " + new String[]{"Super smooth", "Low", "Normal", "High"}[recommendQuality()] + ". " + "Super smooth = fastest of all (480p, every tree is a flat 2D picture, no grass / flowers, little tyre smoke), Low = fast (480p, no grass blades / god rays / speed effects), Normal = balanced (720p, full bloom + god rays), High = best looking (1080p, smoothest bloom, longer view distance)", "gfx_quality2", 1, new String[]{"Super smooth", "Low", "Normal", "High"}, new IntCb() { public void on(int v) {
                presetPrefs(v);
                applyRes(); applyGfx();
                if (refreshTab != null) refreshTab.run();   // other controls follow the preset
            } });
            toggle(ll, ACC_GFX, "Smart Auto", "Picks a start level for this phone, lowers graphics when slow, raises them when there is headroom, and remembers it", "gfx_auto", false, new BoolCb() { public void on(boolean v) { final int rq = recommendQuality(); autoStep = v ? (rq == 0 ? 4 : (rq == 1 ? 2 : 0)) : 0; autoSlow = 0; autoFast = 0; autoFloor = 0; autoRaised = false; pi("auto_step", autoStep); applyRes(); applyGfx(); autoStart(); } });
            seg(ll, ACC_GFX, "Auto lowest resolution", "The lowest 3D resolution Smart Auto may drop to. Higher = sharper but less FPS gain", "auto_minres", 0, new String[]{"270p", "360p", "480p", "720p"}, new IntCb() { public void on(int v) { applyRes(); applyGfx(); } });
            toggle(ll, ACC_GFX, "Dynamic resolution", "Lowers the 3D resolution in heavy places and raises it again. Not used while Auto (30 FPS) is on", "gfx_dynres", false, new BoolCb() { public void on(boolean v) { applyRes(); autoStart(); } });
            toggle(ll, ACC_GFX, "Grass", "Off = no grass blades, tall grass or flowers (bushes stay). Always off in Super smooth", "gfx_grass", true, new BoolCb() { public void on(boolean v) { applyGfx(); } });
            seg(ll, ACC_GFX, "Auto target FPS", "The speed Smart Auto tries to hold. At 60 it only lowers quality", "auto_target", 0, new String[]{"30", "45", "60"}, new IntCb() { public void on(int v) { autoStep = 0; autoSlow = 0; autoFast = 0; autoFloor = 0; autoRaised = false; pi("auto_step", 0); applyRes(); applyGfx(); } });
            seg(ll, ACC_GFX, "Texture quality", "Road texture size and sharpness. Preset = follows Graphics quality", "gfx_tex", 0, new String[]{"Preset", "Low", "Medium", "High"}, new IntCb() { public void on(int v) { applyGfx(); } });
            seg(ll, ACC_GFX, "FPS limit", "30 = steadier and cooler on phones that cannot hold 60", "fps_cap", 0, new String[]{"60", "30"}, new IntCb() { public void on(int v) { autoStep = 0; autoFloor = 0; autoRaised = false; pi("auto_step", 0); applyRes(); applyGfx(); } });
            seg(ll, ACC_GFX, "Resolution", "Lower = smoother on slow phones", "gfx_res", 0, new String[]{"Fast", "720p", "1080p", "Native"}, new IntCb() { public void on(int v) { applyRes(); } });
            seg(ll, ACC_GFX, "Time of day", "Morning, noon, afternoon, sunset, dusk or night (also the sun / moon button, top left)", "tod_idx", 1, TOD_EN, new IntCb() { public void on(int v) { applyTod(); } });
            section(ll, "View distance");
            section(ll, "Effects");
            seg(ll, ACC_GFX, "DLSS-style upscaling (TAAU)", "Temporal AI-free upscaler. Native AA = full resolution + smooth edges, Quality = 67% pixels, Balanced = 58%, Performance = 50%, Ultra Performance = 33% (most fps). Not used in cockpit views", "gfx_taau_mode", recommendQuality() >= 2 ? 2 : 0, new String[]{"Off", "Native AA", "Quality", "Balanced", "Performance", "Ultra Perf"}, new IntCb() { public void on(int v) { applyGfx(); } });
            toggle(ll, ACC_GFX, "Bloom", "Soft glow around the sun, bright sky and lights. Off = no glow at all (also saves GPU)", "gfx_bloom", true, new BoolCb() { public void on(boolean v) { applyGfx(); } });
            toggle(ll, ACC_GFX, "Shadows", "Sun shadows from trees, hills, bridges and the car (Normal / High quality). Off = no shadows at all", "gfx_shadows", true, new BoolCb() { public void on(boolean v) { applyGfx(); } });
            toggle(ll, ACC_GFX, "Exhaust flames & pops", "Backfire flames and bangs when you lift off or shift at high revs", "gfx_backfire", true, new BoolCb() { public void on(boolean v) { applyGfx(); } });
            toggle(ll, ACC_GFX, "Tyre smoke & skid marks", null, "gfx_tyre", true, new BoolCb() { public void on(boolean v) { applyGfx(); } });
            toggle(ll, ACC_GFX, "Speed effects", "Motion blur, speed lines, wider view at speed, camera shake in drifts", "gfx_speedfx", false, new BoolCb() { public void on(boolean v) { applyGfx(); } });
            toggle(ll, ACC_GFX, "Rally loop (restart app)", "Extra gravel S-bends in Horizon Valley", "road_rally", false, new BoolCb() { public void on(boolean v) { } });
            toggle(ll, ACC_GFX, "Rain + wet road", "Falling rain, stronger reflections and puddle ripples", "gfx_rainroad", false, new BoolCb() { public void on(boolean v) { applyGfx(); } });
            toggle(ll, ACC_GFX, "Dense roadside (restart app)", "Cherry trees, paddy fields, small shops", "road_dense", false, new BoolCb() { public void on(boolean v) { } });
            toggle(ll, ACC_GFX, "River & shore detail (restart app)", "Rocks, reeds and sea foam", "nat_shore", false, new BoolCb() { public void on(boolean v) { } });
            toggle(ll, ACC_GFX, "Snow island (restart app)", "Snowy Greenland: stone viaduct, bare trees, drifts", "isle_snow", true, new BoolCb() { public void on(boolean v) { } });
            toggle(ll, ACC_GFX, "Waterfall & valley cloud", null, "gfx_nature", false, new BoolCb() { public void on(boolean v) { applyGfx(); } });
            toggle(ll, ACC_GFX, "Traffic", "Other cars driving on the roads", "gfx_traffic", true, new BoolCb() { public void on(boolean v) { applyGfx(); } });
        } else if (tab == 1) {
            section(ll, "View");
            seg(ll, ACC_GFX, "Camera", "Also the camera button at the top of the screen: Third Person > Close Chase > Bonnet > Cockpit > Dashboard", "cam_mode", 0, CAM_NAMES, new IntCb() { public void on(int v) { applyCam(); } });
            slider(ll, ACC_GFX, "Field of view", "Wider = more speed feeling", "gfx_fov", 57f, 45f, 80f, 1f, new Fmt() { public String f(float v) { return (int) v + "\u00B0"; } }, new FloatCb() { public void on(float v) { applyGfx(); } });
            toggle(ll, ACC_GFX, "Camera shake / body movement", "Cornering lean, acceleration and braking head movement, drift shake. Off = steady camera", "cam_shake", false, new BoolCb() { public void on(boolean v) { applyCam(); } });
            section(ll, "Chase camera");
            slider(ll, ACC_GFX, "Chase camera distance", "Third Person / Close Chase", "cam_dist", 1f, 0.6f, 1.6f, 0.05f, new Fmt() { public String f(float v) { return Math.round(v * 100) + "%"; } }, new FloatCb() { public void on(float v) { applyCam(); } });
            slider(ll, ACC_GFX, "Chase camera height", "Third Person / Close Chase", "cam_height", 1f, 0.6f, 1.6f, 0.05f, new Fmt() { public String f(float v) { return Math.round(v * 100) + "%"; } }, new FloatCb() { public void on(float v) { applyCam(); } });
            slider(ll, ACC_GFX, "Camera smoothing", "Higher = the chase camera lags more behind the car", "cam_smooth", 1f, 0.3f, 2f, 0.1f, new Fmt() { public String f(float v) { return String.format(java.util.Locale.US, "%.1fx", v); } }, new FloatCb() { public void on(float v) { applyCam(); } });
            section(ll, "Looking around");
            slider(ll, ACC_GFX, "Camera sensitivity", "Drag on the screen to look around", "ctl_cam", 1f, 0.3f, 2f, 0.1f, new Fmt() { public String f(float v) { return String.format(java.util.Locale.US, "%.1fx", v); } }, new FloatCb() { public void on(float v) { applyControl(); } });
            slider(ll, ACC_GFX, "Cockpit look sensitivity", "Extra sensitivity for looking around inside the car", "cam_look", 1f, 0.3f, 2f, 0.1f, new Fmt() { public String f(float v) { return String.format(java.util.Locale.US, "%.1fx", v); } }, new FloatCb() { public void on(float v) { applyCam(); } });
            toggle(ll, ACC_GFX, "Camera returns behind the car", "A moment after you let go", "ctl_cam_auto", true, new BoolCb() { public void on(boolean v) { applyControl(); } });
            toggle(ll, ACC_GFX, "Invert camera up / down", null, "ctl_cam_inv", false, new BoolCb() { public void on(boolean v) { applyControl(); } });
        } else if (tab == 2) {
            section(ll, "Steering");
            seg(ll, ACC_GFX, "Steering", null, "ctl_mode", 0, new String[]{"Buttons", "Wheel"}, new IntCb() { public void on(int v) { applyControl(); } });
            slider(ll, ACC_GFX, "Steering sensitivity", "How fast the wheels turn", "ctl_steer", 1.8f, 0.6f, 3f, 0.1f, new Fmt() { public String f(float v) { return String.format(java.util.Locale.US, "%.1f", v); } }, new FloatCb() { public void on(float v) { applyControl(); } });
            section(ll, "Feedback");
            toggle(ll, ACC_GFX, "Vibration on buttons", null, "ctl_haptic", true, new BoolCb() { public void on(boolean v) { applyControl(); } });
            section(ll, "Gearbox");
            seg(ll, ACC_GFX, "Gearbox", "Manual shows two shift buttons (keys: E up, Q down)", "drv_gearbox", 0, new String[]{"Automatic", "Manual"}, new IntCb() { public void on(int v) { applyDrive(); } });
        } else if (tab == 3) {
            section(ll, "Driver aids");
            toggle(ll, ACC_GFX, "ABS", "Brakes never lock up, braking stays strong", "drv_abs", true, new BoolCb() { public void on(boolean v) { applyGfx(); } });
            toggle(ll, ACC_GFX, "Traction control", "Cuts power when the rear wheels spin too much", "drv_tcs", true, new BoolCb() { public void on(boolean v) { applyGfx(); } });
            toggle(ll, ACC_GFX, "Stability control", "Calms a spin that runs away; normal drift angles are left alone", "drv_esc", true, new BoolCb() { public void on(boolean v) { applyGfx(); } });
            toggle(ll, ACC_GFX, "Drift assist", "Lets you hold a long drift on a touch screen; rescues a slide that runs too wide", "drv_drift", true, new BoolCb() { public void on(boolean v) { applyDrive(); } });
            toggle(ll, ACC_GFX, "Steering assist", "Takes some lock off when the front tyres start to plough", "drv_steerassist", true, new BoolCb() { public void on(boolean v) { applyDrive(); } });
            slider(ll, ACC_GFX, "Counter-steer assist", "How much the car steers into a slide by itself", "drv_counter", 0.5f, 0f, 1f, 0.05f, new Fmt() { public String f(float v) { return Math.round(v * 100) + "%"; } }, new FloatCb() { public void on(float v) { applyDrive(); } });
            section(ll, "Car feel");
            slider(ll, ACC_GFX, "Throttle response", "Lower = sharper pedal, higher = gentler at the start", "drv_thrcurve", 1.35f, 0.8f, 2.2f, 0.05f, new Fmt() { public String f(float v) { return String.format(java.util.Locale.US, "%.2f", v); } }, new FloatCb() { public void on(float v) { applyGfx(); } });
            slider(ll, ACC_GFX, "Brake sensitivity", "Lower = stronger bite at light pressure", "drv_brkcurve", 1.25f, 0.8f, 2.2f, 0.05f, new Fmt() { public String f(float v) { return String.format(java.util.Locale.US, "%.2f", v); } }, new FloatCb() { public void on(float v) { applyGfx(); } });
            slider(ll, ACC_GFX, "Handbrake strength", "How hard the locked rear wheels brake the car", "drv_hbstr", 0.55f, 0.2f, 1f, 0.05f, new Fmt() { public String f(float v) { return Math.round(v * 100) + "%"; } }, new FloatCb() { public void on(float v) { applyDrive(); } });
            section(ll, "Conditions");
            seg(ll, ACC_GFX, "Road condition", "Changes the grip of every surface", "drv_road", 0, new String[]{"Dry", "Wet", "Snow", "Ice"}, new IntCb() { public void on(int v) { applyDrive(); } });
            toggle(ll, ACC_GFX, "Brake fade", "Brakes lose bite after repeated hard stops from high speed", "drv_fade", false, new BoolCb() { public void on(boolean v) { applyDrive(); } });
            section(ll, "Developer");
            toggle(ll, ACC_GFX, "Telemetry overlay (development)", "Speed, rpm, gear, slip, g-force, assists", "dbg_tele", false, new BoolCb() { public void on(boolean v) { applyDrive(); } });
        } else if (tab == 4) {
            Fmt pct = new Fmt() { public String f(float v) { return Math.round(v * 100) + "%"; } };
            section(ll, "Volume");
            slider(ll, ACC_SND, "Master volume", null, "snd_master", 0.8f, 0f, 1f, 0.05f, pct, new FloatCb() { public void on(float v) { applySound(); } });
            slider(ll, ACC_SND, "Engine", "Pitch follows rpm and throttle", "snd_engine", 1f, 0f, 1f, 0.05f, pct, new FloatCb() { public void on(float v) { applySound(); } });
            slider(ll, ACC_SND, "Tyre screech", "When the car drifts or the handbrake locks", "snd_skid", 0.8f, 0f, 1f, 0.05f, pct, new FloatCb() { public void on(float v) { applySound(); } });
            slider(ll, ACC_SND, "Brakes", "Pad / disc noise, squeal when stopping, ABS pulses", "snd_brake", 0.8f, 0f, 1f, 0.05f, pct, new FloatCb() { public void on(float v) { applySound(); } });
        } else {
            section(ll, "Speed");
            toggle(ll, ACC_GFX, "Speedometer", null, "hud_speed", true, new BoolCb() { public void on(boolean v) { applyHud(); } });
            seg(ll, ACC_GFX, "Speed unit", null, "hud_unit", 0, new String[]{"km/h", "mph"}, new IntCb() { public void on(int v) { applyHud(); } });
            section(ll, "Map");
            toggle(ll, ACC_GFX, "Minimap", "Tap the minimap to open it large / close it", "hud_map", true, new BoolCb() { public void on(boolean v) { applyHud(); } });
            seg(ll, ACC_GFX, "Minimap size", null, "hud_mapsize", 1, new String[]{"Small", "Medium", "Large"}, new IntCb() { public void on(int v) { applyHud(); } });
            section(ll, "Screen");
            toggle(ll, ACC_GFX, "FPS counter", "Shown at the bottom of the screen", "hud_fps2", true, new BoolCb() { public void on(boolean v) { applyHud(); } });
            slider(ll, ACC_GFX, "Button opacity", "Driving buttons and steering wheel", "hud_alpha", 1f, 0.3f, 1f, 0.05f, new Fmt() { public String f(float v) { return Math.round(v * 100) + "%"; } }, new FloatCb() { public void on(float v) { applyHud(); } });
        }
    }

    // ---- the panel: tab list on the left, settings on the right (game is paused while it is open) ----
    int curTab = 0; Runnable refreshTab;
    static final String[] SET_TABS = {"Graphics", "Camera", "Controls", "Driving", "Sound", "Interface"};
    void resetSettings() {   // only the settings: profile, coins, paint and stats are kept
        SharedPreferences.Editor ed = sp.edit();
        for (String k : sp.getAll().keySet()) if (k.startsWith("gfx_") || k.startsWith("snd_") || k.startsWith("hud_") || k.startsWith("ctl_") || k.startsWith("cam_") || k.startsWith("drv_") || k.startsWith("dbg_") || k.equals("tod_idx")) ed.remove(k);
        ed.apply(); applyAll();
    }
    void openSettings() {
        if (settingsLayer != null) return;
        mask = 0; pedT = pedB = -1; nPedals(-1, -1); nInput(kmask); nWheelUp(); nCamRelease(); nPause(1);
        final FrameLayout layer = new FrameLayout(this); layer.setBackgroundColor(0xAA000000); layer.setClickable(true);
        android.util.DisplayMetrics dm = getResources().getDisplayMetrics();
        final int pw = Math.min((int) dp(760), dm.widthPixels - (int) dp(24)), ph = Math.min((int) dp(380), dm.heightPixels - (int) dp(16));
        LinearLayout panel = new LinearLayout(this); panel.setOrientation(LinearLayout.HORIZONTAL);
        panel.setBackground(pill(0xF2111720, 0x33FFFFFF, 20));
        // ---- left: title, tabs, reset ----
        LinearLayout side = new LinearLayout(this); side.setOrientation(LinearLayout.VERTICAL); side.setBackground(pill(0x22000000, 0, 20)); side.setPadding((int) dp(10), (int) dp(14), (int) dp(10), (int) dp(10));
        TextView title = tv("SETTINGS", 14f, 0xFFFFFFFF, true); title.setLetterSpacing(0.15f); title.setPadding((int) dp(8), 0, 0, (int) dp(8)); side.addView(title);
        final TextView[] tabViews = new TextView[SET_TABS.length];
        final TextView head = tv("", 18f, 0xFFFFFFFF, true);
        final LinearLayout content = new LinearLayout(this); content.setOrientation(LinearLayout.VERTICAL);
        final ScrollView sv = new ScrollView(this); sv.setVerticalScrollBarEnabled(false); sv.addView(content);
        final Runnable[] show = new Runnable[1];
        for (int i = 0; i < SET_TABS.length; i++) {
            final int idx = i; tabViews[i] = tv(SET_TABS[i], 14f, 0xAAFFFFFF, true); tabViews[i].setGravity(Gravity.CENTER_VERTICAL);
            tabViews[i].setPadding((int) dp(12), 0, (int) dp(12), 0);
            tabViews[i].setOnClickListener(new View.OnClickListener() { public void onClick(View v) { curTab = idx; show[0].run(); sv.scrollTo(0, 0); } });
            LinearLayout.LayoutParams tlp = new LinearLayout.LayoutParams(-1, 0, 1f); tlp.setMargins(0, (int) dp(2), 0, (int) dp(2)); side.addView(tabViews[i], tlp);
        }
        final TextView reset = tv("Reset to default", 12f, 0xFFFF8A80, true); reset.setGravity(Gravity.CENTER); reset.setPadding(0, (int) dp(8), 0, (int) dp(8)); reset.setBackground(pill(0x14FFFFFF, 0x66FF8A80, 12));
        final long[] armed = {0};
        reset.setOnClickListener(new View.OnClickListener() { public void onClick(View v) {
            long now = System.currentTimeMillis();
            if (now - armed[0] < 3000) { armed[0] = 0; reset.setText("Reset to default"); resetSettings(); show[0].run(); android.widget.Toast.makeText(MainActivity.this, "Settings reset", android.widget.Toast.LENGTH_SHORT).show(); }
            else { armed[0] = now; reset.setText("Tap again to confirm"); }
        } });
        LinearLayout.LayoutParams rlp = new LinearLayout.LayoutParams(-1, -2); rlp.topMargin = (int) dp(6); side.addView(reset, rlp);
        if (gl != null) {   // only during a match: leave it and go back to the home lobby (tap twice, so it never happens by accident)
            final TextView home = tv("Exit to home lobby", 12f, 0xFFFFFFFF, true); home.setGravity(Gravity.CENTER); home.setPadding(0, (int) dp(8), 0, (int) dp(8)); home.setBackground(pill(0x33F59E0B, 0xAAF59E0B, 12));
            final long[] homeArmed = {0};
            home.setOnClickListener(new View.OnClickListener() { public void onClick(View v) {
                long now = System.currentTimeMillis();
                if (now - homeArmed[0] < 3000) { sp.edit().commit(); engine.stop(); restartApp(); }   // a clean restart opens the lobby and frees the whole 3D world
                else { homeArmed[0] = now; home.setText("Tap again to exit"); }
            } });
            LinearLayout.LayoutParams hlp = new LinearLayout.LayoutParams(-1, -2); hlp.topMargin = (int) dp(6); side.addView(home, hlp);
        }
        panel.addView(side, new LinearLayout.LayoutParams((int) dp(160), -1));
        // ---- right: header + scrolling rows ----
        LinearLayout right = new LinearLayout(this); right.setOrientation(LinearLayout.VERTICAL); right.setPadding((int) dp(18), (int) dp(10), (int) dp(14), (int) dp(8));
        LinearLayout hr = new LinearLayout(this); hr.setGravity(Gravity.CENTER_VERTICAL); hr.addView(head, new LinearLayout.LayoutParams(0, -2, 1f));
        SvgView close = new SvgView(this, SvgIcon.CLOSE, 0xFFEAF0F6); close.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { closeSettings(); } });
        hr.addView(close, new LinearLayout.LayoutParams((int) dp(38), (int) dp(38)));
        right.addView(hr); right.addView(sv, new LinearLayout.LayoutParams(-1, 0, 1f));
        panel.addView(right, new LinearLayout.LayoutParams(0, -1, 1f));
        show[0] = new Runnable() { public void run() {
            for (int i = 0; i < tabViews.length; i++) {
                if (i == curTab) { tabViews[i].setBackground(pill(0x333A7BFF, 0xFF3A7BFF, 12)); tabViews[i].setTextColor(0xFFFFFFFF); }
                else { tabViews[i].setBackground(null); tabViews[i].setTextColor(0xAAFFFFFF); }
            }
            head.setText(SET_TABS[curTab]); content.removeAllViews(); buildTab(content, curTab);
        } };
        refreshTab = show[0]; show[0].run();
        layer.addView(panel, new FrameLayout.LayoutParams(pw, ph, Gravity.CENTER));
        rootView.addView(layer, new FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT));
        layer.setPadding(cutPad[0], cutPad[1], cutPad[2], cutPad[3]);
        layer.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { closeSettings(); } });   // tap outside = close
        panel.setClickable(true);
        settingsLayer = layer;
    }
    void closeSettings() {
        if (settingsLayer == null) return;
        rootView.removeView(settingsLayer); settingsLayer = null; refreshTab = null; nPause(garageView != null ? 1 : 0);
    }

    // =====================================================================================
    //  Engine sound: the real Audi R8 V10 recording from the HTML game (two seamless 22.05 kHz loops, eng_idle.pcm + eng_main.pcm).
    //  Both loops are re-pitched by the car's rpm and cross-faded (equal power, log rpm) like the HTML; wind + tyre squeal are added on top.
    // =====================================================================================

    // =====================================================================================
    //  Minimap (round, top-left): roads, river, dirt track, lake, village, cable car + the car.
    //  Default = zoomed, heading-up (the car always points up). Tap = whole map, north-up.
    // =====================================================================================
    class MiniMapView extends View {
        final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        final Path roads = new Path(), conn = new Path(), river = new Path(), track = new Path(), hill = new Path(), bound = new Path(), cable = new Path();
        final java.util.ArrayList<float[]> huts = new java.util.ArrayList<>(), churches = new java.util.ArrayList<>(), pylons = new java.util.ArrayList<>(), cabSt = new java.util.ArrayList<>();
        float[] pois = new float[0], mts = new float[0];   // pois: [x, z, type]...   mts: [x, z, rx, rz]...
        float lakeX, lakeZ, lakeR; boolean haveLake, loaded;
        final float[] pose = new float[3]; boolean full;
        final Matrix m = new Matrix(); final float[] mv = new float[9];
        final Path clip = new Path(), arrow = new Path(), cone = new Path(); final RectF sqR = new RectF();
        Path bridge;
        final Path[] laneP = new Path[10];                               // roads grouped by number of lanes (kind 30 + lanes): more lanes = thicker line
        final Paint gp = new Paint(Paint.ANTI_ALIAS_FLAG);              // car glow (unit radial gradient, scaled on the canvas)
        Shader bgSh, vigSh, glassSh, ringSh;                              // cached in onSizeChanged
        static final float ZOOM_R = 230f, FULL_R = 1480f;      // metres shown from the centre to the edge

        final java.util.ArrayList<float[]> marks = new java.util.ArrayList<>(); float lastTx, lastTy;   // v417: player markers (world x, z), max 20
        float zoom = 1f, panX, panZ, curS = 0.1f, curR = 4300f, downX, downY, lastX, lastY; boolean moved; android.view.ScaleGestureDetector sgd;   // pinch zoom + drag on the open map
        float smallZoom = 1f, lfx, lfy, fvx, fvy; boolean pinched; long flT; android.view.VelocityTracker vt;   // v599: pinch on the small map, focal-point zoom, two-finger pan, fling
        static final float WIDE_CX = 1045f;
        // v599: keep the open map inside the world (small margin), so a swipe can never drag it off into empty space
        void clampPan() {
            float R = 4300f / zoom, m = R * 0.35f;
            float xl = -3000f + R - m, xh = 5400f - R + m, zl = -3000f + R - m, zh = 3000f - R + m;
            float cxW = WIDE_CX + panX; cxW = xl > xh ? WIDE_CX : Math.max(xl, Math.min(xh, cxW)); panX = cxW - WIDE_CX;
            panZ = zl > zh ? 0f : Math.max(zl, Math.min(zh, panZ));
        }
        // v599: zoom the open map round a screen point: the world point that was under (fx0,fy0) ends up under (fx1,fy1) (pinch = zoom + two-finger pan)
        void zoomBig(float nz, float fx0, float fy0, float fx1, float fy1) {
            float cx = getWidth() / 2f, cy = getHeight() / 2f, r = Math.min(getWidth(), getHeight()) / 2f - dp(4);
            nz = Math.max(1f, Math.min(14f, nz));
            float oS = r / (4300f / zoom), nS = r / (4300f / nz);
            float wx = (WIDE_CX + panX) - (fx0 - cx) / oS, wz = panZ - (fy0 - cy) / oS;
            zoom = nz; panX = wx + (fx1 - cx) / nS - WIDE_CX; panZ = wz + (fy1 - cy) / nS;
            clampPan(); curS = nS; curR = 4300f / nz;
        }
        void stopFling() { removeCallbacks(flingR); fvx = fvy = 0f; }
        final Runnable flingR = new Runnable() { public void run() {
            long n = System.nanoTime(); float dt = Math.min(0.05f, (n - flT) / 1e9f); flT = n;
            panX += fvx * dt / curS; panZ += fvy * dt / curS; clampPan();
            float k = (float) Math.exp(-3.5f * dt); fvx *= k; fvy *= k; invalidate();
            if (big && Math.hypot(fvx, fvy) > dp(25)) postOnAnimation(this); else { fvx = fvy = 0f; }
        } };
        @Override public boolean onTouchEvent(MotionEvent e) {
            lastTx = e.getX(); lastTy = e.getY();
            if (sgd == null) sgd = new android.view.ScaleGestureDetector(getContext(), new android.view.ScaleGestureDetector.SimpleOnScaleGestureListener() {
                @Override public boolean onScaleBegin(android.view.ScaleGestureDetector d) { lfx = d.getFocusX(); lfy = d.getFocusY(); moved = true; pinched = true; stopFling(); return true; }
                @Override public boolean onScale(android.view.ScaleGestureDetector d) {
                    moved = true;
                    if (big) zoomBig(zoom * d.getScaleFactor(), lfx, lfy, d.getFocusX(), d.getFocusY());
                    else smallZoom = Math.max(0.45f, Math.min(4f, smallZoom * d.getScaleFactor()));
                    lfx = d.getFocusX(); lfy = d.getFocusY(); invalidate(); return true; }
                @Override public void onScaleEnd(android.view.ScaleGestureDetector d) {
                    if (!big) { try { sp.edit().putFloat("map_small_zoom", smallZoom).apply(); } catch (Throwable t) { } } } });
            int act = e.getActionMasked();
            if (act == MotionEvent.ACTION_DOWN) { if (getParent() != null) getParent().requestDisallowInterceptTouchEvent(true); stopFling(); moved = false; pinched = false; downX = lastX = e.getX(); downY = lastY = e.getY(); if (vt != null) vt.recycle(); vt = android.view.VelocityTracker.obtain(); }
            if (vt != null) vt.addMovement(e);
            sgd.onTouchEvent(e);
            if (act == MotionEvent.ACTION_POINTER_DOWN) { moved = true; }
            else if (big && act == MotionEvent.ACTION_MOVE && e.getPointerCount() == 1 && !sgd.isInProgress()) {
                if (moved || Math.hypot(e.getX() - downX, e.getY() - downY) > dp(8)) {
                    moved = true; panX += (e.getX() - lastX) / curS; panZ += (e.getY() - lastY) / curS; clampPan(); invalidate();
                }
                lastX = e.getX(); lastY = e.getY();
            } else if (act == MotionEvent.ACTION_POINTER_UP) {
                int keep = 1 - e.getActionIndex(); if (keep < e.getPointerCount()) { lastX = e.getX(keep); lastY = e.getY(keep); }
            } else if (act == MotionEvent.ACTION_UP && big && moved && !pinched && vt != null) {   // swipe released with speed = the map keeps gliding
                vt.computeCurrentVelocity(1000); fvx = vt.getXVelocity(); fvy = vt.getYVelocity();
                if (Math.hypot(fvx, fvy) > dp(200)) { flT = System.nanoTime(); postOnAnimation(flingR); } else { fvx = fvy = 0f; }
            }
            if (act == MotionEvent.ACTION_UP || act == MotionEvent.ACTION_CANCEL) { if (vt != null) { vt.recycle(); vt = null; } }
            return super.onTouchEvent(e);
        }
        // v599: round buttons on the open map: + / - zoom, and "find my car" (k = 0 bottom, 1, 2 above it)
        float bbY(int k) { return getHeight() / 2f + Math.min(getWidth(), getHeight()) / 2f - dp(4) - dp(24) - dp(40) * k; }
        int btnHit() { for (int k = 0; k < 3; k++) if (Math.hypot(lastTx - xbX(), lastTy - bbY(k)) < dp(22)) return k + 1; return 0; }
        void mapBtn(int b) {
            float cx = getWidth() / 2f, cy = getHeight() / 2f;
            if (b == 3) zoomBig(zoom * 1.7f, cx, cy, cx, cy);
            else if (b == 2) zoomBig(zoom / 1.7f, cx, cy, cx, cy);
            else { zoom = Math.max(zoom, 6f); panX = pose[0] - WIDE_CX; panZ = pose[1]; clampPan(); curR = 4300f / zoom; }
            invalidate();
        }
        void roundBtn(Canvas c, float x, float y, int k) {
            p.setStyle(Paint.Style.FILL); p.setColor(0xCC10130E); c.drawCircle(x, y, dp(15), p);
            p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(dp(1.2f)); p.setColor(0xFFF2F2EC); c.drawCircle(x, y, dp(15), p);
            p.setStrokeWidth(dp(2.4f)); p.setStrokeCap(Paint.Cap.ROUND); float o = dp(5.5f);
            if (k == 0) { c.drawCircle(x, y, dp(5), p); c.drawLine(x - dp(9), y, x - dp(5), y, p); c.drawLine(x + dp(5), y, x + dp(9), y, p); c.drawLine(x, y - dp(9), x, y - dp(5), p); c.drawLine(x, y + dp(5), x, y + dp(9), p); }
            else { c.drawLine(x - o, y, x + o, y, p); if (k == 2) c.drawLine(x, y - o, x, y + o, p); }
        }
        boolean wide;     // v462: 2nd tap on the open map = WIDE view with the sea + Greenland (3rd tap closes)
        boolean big;      // tap: opens the whole map in a large view in the middle of the screen; tap again to close
        // v564: the open map closes ONLY with the X button (top-right corner)
        float xbX() { return getWidth() / 2f + Math.min(getWidth(), getHeight()) / 2f - dp(4) - dp(24); }
        float xbY() { return getHeight() / 2f - Math.min(getWidth(), getHeight()) / 2f + dp(4) + dp(24); }
        boolean xHit() { return Math.hypot(lastTx - xbX(), lastTy - xbY()) < dp(28); }
        void closeMap() { stopFling(); big = false; full = false; wide = false; zoom = 1f; panX = panZ = 0f; applySize(); invalidate(); }
        // v560: tap on a pin of the open map -> menu: go there / remove / cancel
        // v600: modern pin card (dark rounded sheet): number, distance + compass direction, Go here / Delete / Close
        void pinCard(final int idx) {
            if (idx < 0 || idx >= marks.size()) return;
            final float[] k = marks.get(idx);
            float dx = k[0] - pose[0], dz = k[1] - pose[1]; int m = (int) Math.hypot(dx, dz);
            String dist = m >= 1000 ? String.format(java.util.Locale.US, "%.1f km", m / 1000f) : m + " m";
            String[] cp = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};   // world +Z = north; the map is drawn mirrored in x (screen right = world -X), so east = -X
            String dir = cp[((int) Math.round(Math.atan2(-dx, dz) / (Math.PI / 4)) + 8) % 8];
            final android.app.Dialog dlg = new android.app.Dialog(MainActivity.this);
            dlg.requestWindowFeature(android.view.Window.FEATURE_NO_TITLE);
            LinearLayout box = new LinearLayout(MainActivity.this); box.setOrientation(LinearLayout.VERTICAL); box.setPadding((int) dp(22), (int) dp(18), (int) dp(22), (int) dp(16));
            android.graphics.drawable.GradientDrawable bg = new android.graphics.drawable.GradientDrawable(); bg.setColor(0xF2141A22); bg.setCornerRadius(dp(22)); bg.setStroke((int) dp(1), 0x33FFFFFF); box.setBackground(bg);
            TextView t1 = new TextView(MainActivity.this); t1.setText("Pin " + (idx + 1)); t1.setTextColor(0xFFFFFFFF); t1.setTextSize(20); t1.setTypeface(Typeface.DEFAULT_BOLD); box.addView(t1);
            TextView t2 = new TextView(MainActivity.this); t2.setText(dist + "  \u00B7  " + dir + " of you"); t2.setTextColor(0xFFFF6B5E); t2.setTextSize(15); t2.setPadding(0, (int) dp(4), 0, (int) dp(16)); box.addView(t2);
            LinearLayout row = new LinearLayout(MainActivity.this); row.setOrientation(LinearLayout.HORIZONTAL);
            String[] names = {"Go here", "Delete", "Close"}; int[] cols = {0xFFFF3B30, 0xFF2A323D, 0xFF2A323D};
            for (int q = 0; q < 3; q++) {
                final int qq = q; TextView bt = new TextView(MainActivity.this); bt.setText(names[q]); bt.setGravity(Gravity.CENTER); bt.setTextColor(0xFFFFFFFF); bt.setTextSize(14); bt.setTypeface(Typeface.DEFAULT_BOLD);
                android.graphics.drawable.GradientDrawable g = new android.graphics.drawable.GradientDrawable(); g.setColor(cols[q]); g.setCornerRadius(dp(14)); bt.setBackground(g);
                LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, (int) dp(44), 1f); lp.setMargins(q == 0 ? 0 : (int) dp(8), 0, 0, 0); row.addView(bt, lp);
                bt.setOnClickListener(new View.OnClickListener() { public void onClick(View v) {
                    dlg.dismiss();
                    if (qq == 0) { nTeleport(k[0], k[1]); big = false; full = false; wide = false; zoom = 1f; panX = panZ = 0f; applySize(); invalidate(); }
                    else if (qq == 1) { marks.remove(k); saveMarks(); invalidate(); }
                } });
            }
            box.addView(row);
            dlg.setContentView(box);
            android.view.Window w = dlg.getWindow();
            if (w != null) { w.setBackgroundDrawable(new android.graphics.drawable.ColorDrawable(0)); w.setLayout((int) Math.min(dp(340), getResources().getDisplayMetrics().widthPixels - dp(32)), android.view.ViewGroup.LayoutParams.WRAP_CONTENT); w.setDimAmount(0.45f); }
            dlg.show();
        }
        // pin geometry: tip at the map point, round head dp(20) above it
        int pinAt(float tx, float ty) {
            for (int i = marks.size() - 1; i >= 0; i--) {
                float[] k = marks.get(i);
                float px = mv[0] * k[0] + mv[1] * k[1] + mv[2], py = mv[3] * k[0] + mv[4] * k[1] + mv[5];
                if (Math.hypot(tx - px, ty - (py - dp(20))) < dp(20) || Math.hypot(tx - px, ty - py) < dp(14)) return i;
            }
            return -1;
        }
        boolean pinTap() { int i = pinAt(lastTx, lastTy); if (i < 0) return false; pinCard(i); return true; }
        float[] dropMark; long dropT;
        final Path pinP = new Path(); final RectF pinR = new RectF();
        void drawPin(Canvas c, float x, float y, int n, float lift) {
            float hr = dp(10.5f), hy = y - lift - dp(21);
            if (lift > 0) { p.setStyle(Paint.Style.FILL); p.setColor(0x44000000); pinR.set(x - dp(6), y - dp(2), x + dp(6), y + dp(2)); c.drawOval(pinR, p); }
            else { p.setStyle(Paint.Style.FILL); p.setColor(0x55000000); pinR.set(x - dp(7), y - dp(2.5f), x + dp(7), y + dp(2.5f)); c.drawOval(pinR, p); }
            pinP.reset(); pinP.addCircle(x, hy, hr, Path.Direction.CW); pinP.moveTo(x - hr * 0.86f, hy + hr * 0.5f); pinP.lineTo(x, y - lift); pinP.lineTo(x + hr * 0.86f, hy + hr * 0.5f); pinP.close();
            p.setStyle(Paint.Style.FILL_AND_STROKE); p.setStrokeJoin(Paint.Join.ROUND); p.setStrokeWidth(dp(3f)); p.setColor(0xFFFFFFFF); c.drawPath(pinP, p);
            p.setStyle(Paint.Style.FILL); p.setColor(0xFFFF3B30); c.drawPath(pinP, p);
            p.setColor(0x33FFFFFF); c.drawCircle(x - hr * 0.25f, hy - hr * 0.3f, hr * 0.55f, p);
            p.setColor(0xFFFFFFFF); c.drawCircle(x, hy, hr * 0.56f, p);
            p.setColor(0xFFD62B20); p.setTextAlign(Paint.Align.CENTER); p.setTextSize(dp(n > 9 ? 7.5f : 9f)); p.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD));
            c.drawText(String.valueOf(n), x, hy - (p.ascent() + p.descent()) / 2f, p);
        }
        void applySize() {
            FrameLayout.LayoutParams lp = (FrameLayout.LayoutParams) getLayoutParams(); if (lp == null) return;
            if (big) {
                android.util.DisplayMetrics dmx = getResources().getDisplayMetrics();
                lp.width = lp.height = Math.min(dmx.widthPixels, dmx.heightPixels) - (int) dp(16);
                lp.gravity = Gravity.CENTER; lp.setMargins(0, 0, 0, 0);
                setElevation(dp(10)); setAlpha(0.96f);
            } else {
                lp.width = lp.height = (int) dp(mapDp);
                lp.gravity = Gravity.TOP | Gravity.START; lp.setMargins((int) dp(14), (int) dp(12), 0, 0);
                setElevation(dp(4)); setAlpha(0.96f);
            }
            setLayoutParams(lp); bringToFront();
        }
        MiniMapView(android.content.Context ctx) {
            super(ctx); setClickable(true);
            try { smallZoom = Math.max(0.45f, Math.min(4f, sp.getFloat("map_small_zoom", 1f))); } catch (Throwable t) { }
            for (int i = 0; i < laneP.length; i++) laneP[i] = new Path();
            setOnClickListener(new View.OnClickListener() { public void onClick(View v) { if (moved) { moved = false; return; } if (big) { if (xHit()) closeMap(); else { int bt = btnHit(); if (bt > 0) mapBtn(bt); else pinTap(); } return; } zoom = 1f; panX = panZ = 0f; big = true; full = true; wide = true; applySize(); invalidate(); } });
            setOnLongClickListener(new View.OnLongClickListener() { public boolean onLongClick(View v) {   // v417: long-press on the OPEN map = drop a marker there; long-press on a marker = remove it
                if (!big || !loaded || moved) return false;
                final android.graphics.Matrix inv = new android.graphics.Matrix(); if (!m.invert(inv)) return false;
                final float[] w = {lastTx, lastTy}; inv.mapPoints(w);
                { int hit = pinAt(lastTx, lastTy); if (hit >= 0) { pinCard(hit); return true; } }
                if (marks.size() < 20) { float[] nm = new float[]{w[0], w[1]}; marks.add(nm); dropMark = nm; dropT = System.currentTimeMillis(); performHapticFeedback(android.view.HapticFeedbackConstants.LONG_PRESS); saveMarks(); } invalidate(); return true; } });
            p.setStrokeJoin(Paint.Join.ROUND); p.setStrokeCap(Paint.Cap.ROUND);
            gp.setShader(new RadialGradient(0, 0, 1f, new int[]{0xCCFFFFFF, 0x55FFC27A, 0x00FFC27A}, new float[]{0f, 0.45f, 1f}, Shader.TileMode.CLAMP));
        }
        @Override protected void onSizeChanged(int w, int h, int ow, int oh) {
            float cx = w / 2f, cy = h / 2f, r = Math.min(w, h) / 2f - dp(4);
            bgSh = new RadialGradient(cx, cy, r, new int[]{0xFF6E7A45, 0xFF5B6838, 0xFF3F4A28}, new float[]{0f, 0.7f, 1f}, Shader.TileMode.CLAMP);
            vigSh = new RadialGradient(cx, cy, r, new int[]{0x00000000, 0x00000000, 0x66000000}, new float[]{0f, 0.62f, 1f}, Shader.TileMode.CLAMP);
            glassSh = new LinearGradient(0, cy - r, 0, cy, 0x14FFFFFF, 0x00FFFFFF, Shader.TileMode.CLAMP);
            ringSh = new LinearGradient(0, 0, w, h, 0xFFF6F6F0, 0xFFD6D6CE, Shader.TileMode.CLAMP);
        }
        // ---- satellite picture, painted natively from the real world: a wide one (island + Greenland) and a sharper one of the middle ----
        volatile Bitmap satWide, satCore; boolean satStarted;
        final RectF wideR = new RectF(-3000f, -3000f, 5400f, 3000f), coreR = new RectF(-1600f, -1600f, 1600f, 1600f);
        final Paint satP = new Paint(Paint.FILTER_BITMAP_FLAG);
        Bitmap satellite(int w, int h, RectF a, boolean core) {
            int[] px = nMapSatellite(w, h, a.left, a.top, a.right, a.bottom);
            if (px == null) return null;
            Bitmap b = Bitmap.createBitmap(px, w, h, Bitmap.Config.ARGB_8888);
            if (!b.isMutable()) b = b.copy(Bitmap.Config.ARGB_8888, true);
            bakeRoads(b, a, core); return b;
        }
        // roads, dirt tracks and the Greenland bridge are painted INTO the picture (width in picture pixels), so the map is one plain image: zooming scales it like any photo
        void bakeRoads(Bitmap bmp, RectF a, boolean core) {
            Canvas cv = new Canvas(bmp); final float ppm = bmp.getWidth() / a.width();   // picture pixels per metre
            cv.scale(ppm, bmp.getHeight() / a.height()); cv.translate(-a.left, -a.top);
            Paint q = new Paint(Paint.ANTI_ALIAS_FLAG); q.setStyle(Paint.Style.STROKE); q.setStrokeJoin(Paint.Join.ROUND); q.setStrokeCap(Paint.Cap.ROUND);
            final float k = core ? 1f : 1.15f;   // the wide picture has fewer pixels per metre: slightly thicker lines keep the roads visible
            bk(cv, q, track, 3.4f * k, ppm, 0x77140C08); bk(cv, q, track, 1.6f * k, ppm, 0xFFB57A62);
            bk(cv, q, hill, 4.2f * k, ppm, 0x88100C06); bk(cv, q, hill, 2.2f * k, ppm, 0xFFE2B66E);
            bk(cv, q, roads, 4.4f * k, ppm, 0x77080A06); bk(cv, q, conn, 4.0f * k, ppm, 0x77080A06);
            for (int L = 1; L < 10; L++) bk(cv, q, laneP[L], (4.4f + 0.7f * L) * k, ppm, 0x77080A06);
            bk(cv, q, roads, 2.6f * k, ppm, 0xF2ECEBE4); bk(cv, q, conn, 2.4f * k, ppm, 0xE6DEDCD2);
            for (int L = 1; L < 10; L++) bk(cv, q, laneP[L], (2.6f + 0.5f * L) * k, ppm, 0xF2ECEBE4);
            for (int L = 4; L < 10; L++) bk(cv, q, laneP[L], 1.0f * k, ppm, 0xDDC99545);   // median of the wide highways
            Path br = new Path(); br.moveTo(1280f, 0f);
            for (int bx = 1560; bx <= 2860; bx += 20) { double u = (bx - 1560) / 1300.0, sn = Math.sin(Math.PI * u); br.lineTo(bx, (float) (100.0 * Math.sin(2 * Math.PI * u) * sn * sn)); }
            br.lineTo(4880f, 0f);
            bk(cv, q, br, 6f * k, ppm, 0x99100806); bk(cv, q, br, 3.4f * k, ppm, 0xFFD8553F);
        }
        void bk(Canvas cv, Paint q, Path pa, float px, float ppm, int col) { q.setColor(col); q.setStrokeWidth(px / ppm); cv.drawPath(pa, q); }
        void buildSatellite() {
            Thread t = new Thread(new Runnable() { public void run() {
                try { satWide = satellite(1680, 1200, wideR, false); postInvalidate(); satCore = satellite(1600, 1600, coreR, true); postInvalidate(); }
                catch (Throwable e) { android.util.Log.e("HD_MAP", "satellite map failed", e); }
            } }, "map-satellite");
            t.setPriority(Thread.MIN_PRIORITY + 1); t.start();
        }
        void saveMarks() {   // v566: pins are kept when the game is closed
            try { StringBuilder sb = new StringBuilder(); for (float[] k : marks) sb.append(k[0]).append(',').append(k[1]).append(';'); sp.edit().putString("map_pins", sb.toString()).apply(); } catch (Throwable t) { }
        }
        void loadMarks() {
            try { String v = sp.getString("map_pins", ""); for (String it : v.split(";")) { String[] q = it.split(","); if (q.length == 2 && marks.size() < 20) marks.add(new float[]{Float.parseFloat(q[0]), Float.parseFloat(q[1])}); } } catch (Throwable t) { }
        }
        void load() {
            float[] d = nMapData(); if (d == null) return;
            if (marks.isEmpty()) loadMarks();
            int i = 0;
            try { while (i + 1 < d.length) {
                int kind = (int) d[i], n = (int) d[i + 1]; i += 2;
                if (kind == 20) { pois = java.util.Arrays.copyOfRange(d, i, i + n * 3); i += n * 3; continue; }
                if (kind == 21) { mts = java.util.Arrays.copyOfRange(d, i, i + n * 4); i += n * 4; continue; }
                if (kind == 4) { lakeX = d[i]; lakeZ = d[i + 1]; lakeR = d[i + 2]; haveLake = true; i += 3; continue; }
                Path t = (kind >= 30 && kind < 40) ? laneP[kind - 30] : kind == 0 ? roads : kind == 1 ? conn : kind == 2 ? river : kind == 3 ? track : kind == 40 ? hill : kind == 7 ? bound : kind == 12 ? cable : null;
                float[] pts = (t == null) ? new float[n * 2] : null;
                for (int k = 0; k < n; k++) {
                    float x = d[i + k * 2], z = d[i + k * 2 + 1];
                    if (t != null) { if (k == 0) t.moveTo(x, z); else t.lineTo(x, z); } else { pts[k * 2] = x; pts[k * 2 + 1] = z; }
                }
                if (kind == 7) bound.close();
                if (kind == 5) huts.add(pts); else if (kind == 6) churches.add(pts); else if (kind == 13) pylons.add(pts); else if (kind == 14) cabSt.add(pts);
                i += n * 2;
            } } catch (Throwable ex) { android.util.Log.w("HD_MAP", "map data was cut short", ex); }
            loaded = true;
            if (!satStarted) { satStarted = true; buildSatellite(); }   // after the road paths are filled: they are painted into the picture
        }
        void tick() {
            if (!loaded) load();
            if (getVisibility() != View.VISIBLE) return;
            nCarPose(pose); invalidate();
        }
        @Override public boolean performClick() { return super.performClick(); }

        void line(Canvas c, Path path, float wMetres, float minPx, float s, int col) {
            p.setStyle(Paint.Style.STROKE); p.setColor(col); p.setStrokeWidth(Math.max(wMetres, dp(minPx) / s)); c.drawPath(path, p);
        }
        void dots(Canvas c, java.util.ArrayList<float[]> list, float rPx, float s, int col) {
            p.setStyle(Paint.Style.FILL); p.setColor(col);
            for (float[] a : list) for (int k = 0; k + 1 < a.length; k += 2) c.drawCircle(a[k], a[k + 1], rPx / s, p);
        }
        // a text label beside a map point; dir -1 = above, +1 = below; skipped outside the disc, flipped to the left side when it would run off the edge
        void label(Canvas c, String t, float sx, float sy, float cx, float cy, float r, int dir, int col) {
            if (true) return;   // map names removed
            float dx = sx - cx, dy = sy - cy; if (dx * dx + dy * dy > (r - dp(10)) * (r - dp(10))) return;
            float tw = p.measureText(t), ox = dp(8), oy = dir < 0 ? -dp(7) : dp(14);
            boolean left = Math.hypot(dx + ox + tw, dy + oy) > r - dp(3);
            float tx = left ? sx - ox - tw : sx + ox, ty = sy + oy; if (Math.hypot(tx - cx + (left ? 0 : tw), ty - cy) > r) return;
            p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(dp(2.6f)); p.setStrokeJoin(Paint.Join.ROUND); p.setColor(0xDD0E141A); c.drawText(t, tx, ty, p);
            p.setStyle(Paint.Style.FILL); p.setColor(col); c.drawText(t, tx, ty, p);
        }
        // legend (large map only): what each line means
        void legend(Canvas c, float cx, float cy, float r) {
            final String[] names = {"Road", "Cable car", "River", "Hill road", "Village", "Church", "Mountain", "Lake / pond", "Bridge", "Summit: food + fuel"};
            final int[] cols = {0xFFC9CED6, 0xFFFF4D9A, 0xFF3D9BE0, 0xFFB08A5A, 0xFFFFB866, 0xFFFFFFFF, 0xFFC9A15A, 0xFF2F8FD0, 0xFFE6E9EE, 0xFFE85D3A};
            float rowH = dp(14), y0 = cy + r * 0.40f, yb = y0 + rowH * 5 + dp(2);
            float half = (float) Math.sqrt(Math.max(r * r - (yb - cy) * (yb - cy), 0)), tot = Math.max(half * 2 - dp(10), dp(150)), colW = tot / 2f, x0 = cx - tot / 2f;
            p.setStyle(Paint.Style.FILL); p.setColor(0xE00B1118); c.drawRoundRect(new RectF(x0 - dp(5), y0 - dp(4), x0 + tot + dp(5), yb), dp(8), dp(8), p); p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(dp(0.8f)); p.setColor(0x44FFFFFF); c.drawRoundRect(new RectF(x0 - dp(5), y0 - dp(4), x0 + tot + dp(5), yb), dp(8), dp(8), p);
            p.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD)); p.setTextSize(dp(9)); p.setTextAlign(Paint.Align.LEFT); p.setStrokeCap(Paint.Cap.BUTT);
            for (int k = 0; k < 10; k++) {
                float lx = x0 + (k % 2) * colW, ly = y0 + (k / 2) * rowH + dp(6);
                p.setPathEffect(null);
                if (k <= 3) {
                    p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(dp(k == 0 ? 3f : 2.6f)); p.setColor(cols[k]);
                    if (k == 1) p.setPathEffect(new android.graphics.DashPathEffect(new float[]{dp(5), dp(3)}, 0));
                    c.drawLine(lx, ly, lx + dp(16), ly, p); p.setPathEffect(null);
                } else {
                    p.setStyle(Paint.Style.FILL); float mx = lx + dp(8);
                    if (k == 8) { p.setColor(0xFF0E1216); c.drawRect(mx - dp(4), ly - dp(4), mx + dp(4), ly + dp(4), p); p.setColor(cols[k]); c.drawRect(mx - dp(2.4f), ly - dp(2.4f), mx + dp(2.4f), ly + dp(2.4f), p); }
                    else if (k == 6) { p.setColor(0xFF1B1409); c.drawCircle(mx, ly, dp(5.5f), p); p.setColor(cols[k]); arrow.reset(); arrow.moveTo(mx, ly - dp(4)); arrow.lineTo(mx + dp(4.4f), ly + dp(3)); arrow.lineTo(mx - dp(4.4f), ly + dp(3)); arrow.close(); c.drawPath(arrow, p); }
                    else if (k == 9) { p.setColor(0xFFFFFFFF); c.drawCircle(mx, ly, dp(5), p); p.setColor(0xFFE85D3A); c.drawCircle(mx, ly, dp(3.4f), p); }
                    else { p.setColor(0xFFFFFFFF); c.drawCircle(mx, ly, dp(k == 5 ? 4.6f : 5f), p); p.setColor(cols[k]); c.drawCircle(mx, ly, dp(3.4f), p); }
                }
                p.setStyle(Paint.Style.FILL); p.setColor(0xFFFFFFFF); c.drawText(names[k], lx + dp(21), ly + dp(3.3f), p);
            }
            p.setStrokeCap(Paint.Cap.ROUND);
        }
        @Override protected void onDraw(Canvas c) {
            float w = getWidth(), h = getHeight(), cx = w / 2, cy = h / 2, r = Math.min(w, h) / 2 - dp(4);
            // background disc
            final boolean sq = big; final float cr = dp(18); sqR.set(cx - r, cy - r, cx + r, cy + r);          // opened (big) map = SQUARE with rounded corners; the small corner map stays round
            p.setStyle(Paint.Style.FILL); p.setShader(bgSh); if (sq) c.drawRoundRect(sqR, cr, cr, p); else c.drawCircle(cx, cy, r, p); p.setShader(null);   // deep glass background
            p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(dp(0.8f)); p.setColor(0x16FFFFFF);               // faint radar range rings
            if (!sq) { c.drawCircle(cx, cy, r * 0.33f, p); c.drawCircle(cx, cy, r * 0.66f, p); }
            p.setStrokeWidth(dp(0.6f)); c.drawLine(cx - r, cy, cx + r, cy, p); c.drawLine(cx, cy - r, cx, cy + r, p);
            if (!loaded) return;
            final float R = wide ? 4300f / zoom : full ? FULL_R : ZOOM_R / smallZoom, s = r / R; curS = s; curR = R;
            final float hd = pose[2], sH = (float) Math.sin(hd), cH = (float) Math.cos(hd);
            float a, b, cc, d;                 // screen = M * (x, z)
            if (full) { a = -s; b = 0; cc = 0; d = -s; } else { a = -cH * s; b = sH * s; cc = -sH * s; d = -cH * s; }
            float cxW = wide ? 1045f + panX : full ? 0 : pose[0], czW = full ? (wide ? panZ : 0) : pose[1];   // wide view: centre between the island and Greenland (world x -2900 .. 5000)
            mv[0] = a; mv[1] = b; mv[2] = cx - (a * cxW + b * czW);
            mv[3] = cc; mv[4] = d; mv[5] = cy - (cc * cxW + d * czW);
            mv[6] = 0; mv[7] = 0; mv[8] = 1; m.setValues(mv);
            c.save(); clip.reset(); if (sq) clip.addRoundRect(sqR, cr, cr, Path.Direction.CW); else clip.addCircle(cx, cy, r, Path.Direction.CW); c.clipPath(clip);
            p.setStyle(Paint.Style.FILL); p.setColor(0xFF122C3E); c.drawPaint(p);          // open sea beyond the pictures
            final Bitmap sw = satWide, sc = satCore;
            if (sw != null) c.drawBitmap(sw, null, wideR, satP);
            if (sc != null) c.drawBitmap(sc, null, coreR, satP);
            // roads, tracks and the Greenland bridge are part of the picture itself (painted into it once, see bakeRoads): nothing is redrawn as lines, so zooming only scales the image
            c.restore();
            if (wide) {   // v462: name tag on Greenland
                float gx = mv[0] * 4765f + mv[2], gy = Math.min(mv[3] * 4765f + mv[4] * -478f + mv[5], mv[3] * 4765f + mv[4] * 478f + mv[5]) - dp(6);   // label just above the island, kept inside the map
                p.setTextAlign(Paint.Align.CENTER); p.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD)); p.setTextSize(dp(11));
                gx = Math.max(sqR.left + p.measureText("Greenland") / 2 + dp(6), gx);
                p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(dp(2.6f)); p.setColor(0xDD0E141A); c.drawText("Greenland", gx, gy, p);
                p.setStyle(Paint.Style.FILL); p.setColor(0xFFFFFFFF); c.drawText("Greenland", gx, gy, p);
            }
            // frame + north mark
            // ---- premium finish: vignette, glass sheen, metal bezel, compass ticks ----
            if (sq) {   // square frame: glass sheen + metal bezel round the rounded square, no compass ring
                p.setStyle(Paint.Style.FILL); p.setShader(glassSh); c.drawRoundRect(sqR, cr, cr, p); p.setShader(null);
                p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(dp(3.6f)); p.setColor(0xAA000000); sqR.inset(-dp(1.2f), -dp(1.2f)); c.drawRoundRect(sqR, cr, cr, p);
                p.setStrokeWidth(dp(2.2f)); p.setShader(ringSh); c.drawRoundRect(sqR, cr, cr, p); p.setShader(null); sqR.inset(dp(1.7f), dp(1.7f));
                p.setStrokeWidth(dp(1f)); p.setColor(0xAA000000); c.drawRoundRect(sqR, cr, cr, p);
            } else {
                p.setStyle(Paint.Style.FILL); p.setShader(vigSh); c.drawCircle(cx, cy, r, p);
                p.setShader(glassSh); c.drawCircle(cx, cy, r, p); p.setShader(null);
                p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(dp(3.6f)); p.setColor(0xAA000000); c.drawCircle(cx, cy, r + dp(1.2f), p);
                p.setStrokeWidth(dp(2.2f)); p.setShader(ringSh); c.drawCircle(cx, cy, r + dp(1.2f), p); p.setShader(null);
                p.setStrokeWidth(dp(1f)); p.setColor(0xAA000000); c.drawCircle(cx, cy, r - dp(0.5f), p);
                {
                    float nAng = (float) Math.atan2(full ? 0f : sH, full ? 1f : cH);
                    int stepD = big ? 15 : 30; p.setStrokeCap(Paint.Cap.BUTT);
                    for (int dg = 0; dg < 0; dg += stepD) {
                        float ag = nAng + (float) Math.toRadians(dg), sa = (float) Math.sin(ag), ca = (float) Math.cos(ag);
                        boolean maj = dg % 90 == 0; float len = dp(maj ? 6f : 3.5f), ro = r - dp(1.5f);
                        p.setStrokeWidth(dp(maj ? 1.6f : 1f)); p.setColor(maj ? 0xE6FFFFFF : 0x77FFFFFF);
                        c.drawLine(cx + sa * ro, cy - ca * ro, cx + sa * (ro - len), cy - ca * (ro - len), p);
                    }
                    p.setStrokeCap(Paint.Cap.ROUND);
                }
            }
            float nx = full ? 0 : sH, ny = full ? -1 : -cH;               // screen direction of "north" (+Z)
            float nr = r - dp(9);
            p.setStyle(Paint.Style.FILL); p.setColor(0xFF0B1118); c.drawCircle(cx + nx * nr, cy + ny * nr, dp(8f), p); p.setColor(0xFFE8532F); c.drawCircle(cx + nx * nr, cy + ny * nr, dp(6.6f), p);
            p.setColor(0xFFFFFFFF); p.setTextAlign(Paint.Align.CENTER); p.setTextSize(dp(9));
            p.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD));
            c.drawText("N", cx + nx * nr, cy + ny * nr - (p.ascent() + p.descent()) / 2f, p);
            // legend removed (no instruction box on the big map)
            if (sp.getInt("map_idx", 0) == 0) for (int k = 0; k < TRAPS.length + ZONES.length; k++) {   // activity icons
                final boolean trap = k < TRAPS.length; final float[] q = CP[trap ? TRAPS[k] : ZONES[k - TRAPS.length]];
                final float ix = mv[0] * q[0] + mv[1] * q[1] + mv[2], iy = mv[3] * q[0] + mv[4] * q[1] + mv[5];
                if (sq ? (ix < cx - r + dp(8) || ix > cx + r - dp(8) || iy < cy - r + dp(8) || iy > cy + r - dp(8)) : Math.hypot(ix - cx, iy - cy) > r - dp(8)) continue;
                p.setStyle(Paint.Style.FILL); p.setColor(trap ? 0xFFE53935 : 0xFFFF9800); c.drawCircle(ix, iy, dp(6.5f), p);
                p.setColor(0xFFFFFFFF); p.setTextAlign(Paint.Align.CENTER); p.setTextSize(dp(9)); c.drawText(trap ? "S" : "D", ix, iy + dp(3.2f), p);
            }
            for (int pi = 0; pi < marks.size(); pi++) {   // player markers: modern numbered pins (also on the small map, when inside it)
                float[] k = marks.get(pi);
                float mx = mv[0] * k[0] + mv[1] * k[1] + mv[2], my = mv[3] * k[0] + mv[4] * k[1] + mv[5];
                if (sq ? (mx < cx - r + dp(8) || mx > cx + r - dp(8) || my - dp(34) < cy - r || my > cy + r - dp(2)) : Math.hypot(mx - cx, my - cy) > r - dp(4)) continue;
                float lift = 0f;
                if (k == dropMark) { float t = (System.currentTimeMillis() - dropT) / 500f; if (t < 1f) { lift = dp(46) * (1f - t) * (1f - t); p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(dp(1.6f)); p.setColor((int) (150 * (1f - t)) << 24 | 0xFF3B30); c.drawCircle(mx, my, dp(6) + dp(26) * t, p); postInvalidateOnAnimation(); } else dropMark = null; }
                drawPin(c, mx, my, pi + 1, lift);
            }
            if (big) {   // + / - / find-car buttons, then the X (close) button
                for (int k = 0; k < 3; k++) roundBtn(c, xbX(), bbY(k), k);
                float bxX = xbX(), byX = xbY();
                p.setStyle(Paint.Style.FILL); p.setColor(0xCC10130E); c.drawCircle(bxX, byX, dp(15), p);
                p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(dp(1.2f)); p.setColor(0xFFF2F2EC); c.drawCircle(bxX, byX, dp(15), p);
                p.setStrokeWidth(dp(2.4f)); p.setStrokeCap(Paint.Cap.ROUND); float xo = dp(5.5f);
                c.drawLine(bxX - xo, byX - xo, bxX + xo, byX + xo, p); c.drawLine(bxX - xo, byX + xo, bxX + xo, byX - xo, p);
            }
            final LanPlay net = lan;
            if (net != null && net.inRoom()) for (LanPlay.Player fp : net.players()) {   // friends: coloured dot with the first letter (on the rim of the round map when they are out of range)
                if (fp.slot == net.mySlot || !fp.hasPose) continue;
                float fx = mv[0] * fp.x + mv[1] * fp.z + mv[2], fy = mv[3] * fp.x + mv[4] * fp.z + mv[5];
                final float lim = r - dp(big ? 12 : 9), ddx = fx - cx, ddy = fy - cy; boolean edge = false;
                if (sq) { if (Math.abs(ddx) > lim || Math.abs(ddy) > lim) continue; }
                else { float dd = (float) Math.hypot(ddx, ddy); if (dd > lim) { fx = cx + ddx / dd * lim; fy = cy + ddy / dd * lim; edge = true; } }
                final float fr = dp(big ? 8f : 6.5f) * (edge ? 0.8f : 1f); final int fc = 0xFF000000 | (fp.color & 0xFFFFFF);
                final float lum = (0.299f * ((fc >> 16) & 255) + 0.587f * ((fc >> 8) & 255) + 0.114f * (fc & 255)) / 255f;
                p.setStyle(Paint.Style.FILL); p.setColor(0x99000000); c.drawCircle(fx, fy, fr + dp(2.4f), p);
                p.setColor(0xFFFFFFFF); c.drawCircle(fx, fy, fr + dp(1.4f), p); p.setColor(fc); c.drawCircle(fx, fy, fr, p);
                if (fp.name.length() > 0) { p.setColor(lum > 0.6f ? 0xFF111111 : 0xFFFFFFFF); p.setTextAlign(Paint.Align.CENTER); p.setTextSize(fr * 1.3f); p.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD)); c.drawText(LanPlay.initial(fp.name), fx, fy - (p.ascent() + p.descent()) / 2f, p); }
            }
            // the car: arrow (always up when zoomed; rotated by -heading on the whole map)
            float carX = cx, carY = cy;
            if (full) { carX = mv[0] * pose[0] + mv[1] * pose[1] + mv[2]; carY = mv[3] * pose[0] + mv[4] * pose[1] + mv[5]; }
            c.save(); c.translate(carX, carY); if (full) c.rotate((float) -Math.toDegrees(hd));
            float q = dp(big ? 9 : 6.5f);
            float pulse = 0.5f + 0.5f * (float) Math.sin(System.currentTimeMillis() / 420.0);
            float cl = r * (big ? 0.30f : 0.50f), cw = cl * 0.55f;                      // view cone in front of the car
            cone.reset(); cone.moveTo(0, 0); cone.lineTo(-cw, -cl); cone.quadTo(0, -cl * 1.12f, cw, -cl); cone.close();
            p.setStyle(Paint.Style.FILL); p.setColor(0x33FFFFFF); c.drawPath(cone, p);
            float gr = q * (2.7f + 0.9f * pulse); gp.setAlpha((int) (200 - 90 * pulse));  // soft pulsing glow
            c.save(); c.scale(gr, gr); c.drawCircle(0, 0, 1f, gp); c.restore();
            arrow.reset(); arrow.moveTo(0, -q * 1.5f); arrow.lineTo(q * 0.9f, q); arrow.lineTo(0, q * 0.42f); arrow.lineTo(-q * 0.9f, q); arrow.close();
            p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(dp(3.4f)); p.setStrokeJoin(Paint.Join.ROUND); p.setColor(0xCC05080C); c.drawPath(arrow, p);   // dark outline for contrast
            p.setStyle(Paint.Style.FILL); p.setColor(0xFFFFFFFF); c.drawPath(arrow, p);
            p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(dp(1.4f)); p.setColor(0xFFFF7A1A); c.drawPath(arrow, p);
            c.restore();
        }
    }

    // the HTML sky pictures (embedded JPEG / PNG): decode here, hand the RGBA pixels to the C++ sky
    void loadSky() {
        String[] names = {"sky_0.jpg", "sky_1.jpg", "sky_2.jpg", "sky_3.jpg", "sky_4.jpg", "mtn_col.jpg", "mtn_data.png"};
        // v22: the flat photo mountains are switched off in the sky shader (uMtnAmt = 0), so they are never loaded (saves ~6 MB); the cube faces come as one pre-compressed ETC2 atlas if that asset exists
        boolean etc = false; try { getAssets().open("sky_atlas.etc2").close(); etc = true; } catch (Exception e) { etc = false; }
        for (int i = 0; i < (etc ? 0 : 5); i++) {
            try {
                BitmapFactory.Options o = new BitmapFactory.Options(); o.inPreferredConfig = Bitmap.Config.ARGB_8888; o.inScaled = false;
                Bitmap b = BitmapFactory.decodeStream(getAssets().open(names[i]), null, o);
                if (b == null) continue;
                ByteBuffer bb = ByteBuffer.allocateDirect(b.getWidth() * b.getHeight() * 4);
                b.copyPixelsToBuffer(bb); bb.rewind();
                nSkyImg(i, b.getWidth(), b.getHeight(), bb); b.recycle();
            } catch (Exception e) { /* missing picture: that part of the sky stays plain */ }
        }
    }

    // ---------------- loading screen ----------------
    static final String[] TIPS = {
        "Tip: using the handbrake spins the rear wheels loose and the car slides around",
        "Tip: tap the camera button to switch to the cockpit view",
        "Tip: ease off the gas mid-corner to keep a long, smooth drift",
        "Tip: Settings > Graphics lowers the quality if the game feels slow",
        "Tip: the clock button changes the time of day, from sunrise to night"};
    View loadingView, garageView, hudRoot; Handler loadH = new Handler();
    void buildLoading(final FrameLayout outer) {
        final float dn = getResources().getDisplayMetrics().density;
        final int ACC = 0xFFFF5A36;                                                    // one accent colour for the whole screen
        final FrameLayout ov = new FrameLayout(this); ov.setBackgroundColor(0xFF05070A); ov.setClickable(true); loadingView = ov;
        android.widget.ImageView bg = new android.widget.ImageView(this);
        bg.setScaleType(android.widget.ImageView.ScaleType.CENTER_CROP); bg.setImageResource(R.drawable.loading_bg);
        ov.addView(bg, new FrameLayout.LayoutParams(-1, -1));
        bg.animate().scaleX(1.08f).scaleY(1.08f).setDuration(30000).setInterpolator(new android.view.animation.LinearInterpolator()).start();   // very slow push-in, the picture is never static
        View scrim = new View(this);                                                   // soft vignette: dark at the top edge, clear in the middle, deep at the bottom for the text
        scrim.setBackground(new GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM, new int[]{0x99000000, 0x00000000, 0x00000000, 0xF2000000}));
        ov.addView(scrim, new FrameLayout.LayoutParams(-1, -1));
        // brand mark, top left: accent bar + wordmark
        LinearLayout brand = new LinearLayout(this); brand.setOrientation(LinearLayout.HORIZONTAL); brand.setGravity(Gravity.CENTER_VERTICAL);
        View mark = new View(this); mark.setBackgroundColor(ACC); brand.addView(mark, new LinearLayout.LayoutParams((int) (3 * dn), (int) (22 * dn)));
        final TextView title = new TextView(this); title.setText("HORIZON DRIFT"); title.setTextColor(Color.WHITE); title.setTextSize(16); title.setLetterSpacing(0.32f);
        title.setTypeface(Typeface.create("sans-serif-medium", Typeface.NORMAL)); title.setShadowLayer(6, 0, 1, 0x88000000); title.setPadding((int) (10 * dn), 0, 0, 0); brand.addView(title);
        FrameLayout.LayoutParams brp = new FrameLayout.LayoutParams(-2, -2, Gravity.TOP | Gravity.START); brp.setMargins((int) (36 * dn), (int) (26 * dn), 0, 0); ov.addView(brand, brp);
        // bottom block: [status + tip ........ percent] and a slim progress line under it
        LinearLayout col = new LinearLayout(this); col.setOrientation(LinearLayout.VERTICAL);
        FrameLayout.LayoutParams clp = new FrameLayout.LayoutParams(-1, -2, Gravity.BOTTOM); clp.setMargins((int) (36 * dn), 0, (int) (36 * dn), (int) (26 * dn));
        LinearLayout row = new LinearLayout(this); row.setOrientation(LinearLayout.HORIZONTAL); row.setGravity(Gravity.BOTTOM);
        LinearLayout left = new LinearLayout(this); left.setOrientation(LinearLayout.VERTICAL);
        final TextView pct = new TextView(this); pct.setTextColor(Color.WHITE); pct.setTextSize(11); pct.setLetterSpacing(0.22f); pct.setTypeface(Typeface.create("sans-serif-medium", Typeface.NORMAL)); left.addView(pct);
        final TextView tip = new TextView(this); tip.setTextColor(0xCCFFFFFF); tip.setTextSize(13); tip.setMaxLines(2); tip.setShadowLayer(4, 0, 1, 0x99000000);
        LinearLayout.LayoutParams tlp = new LinearLayout.LayoutParams(-2, -2); tlp.topMargin = (int) (6 * dn); left.addView(tip, tlp);
        final TextView note = new TextView(this); note.setTextColor(0x88FFFFFF); note.setTextSize(10); note.setVisibility(View.GONE);      // small dim line for the safe-mode / last-start information (only when needed)
        LinearLayout.LayoutParams nlp = new LinearLayout.LayoutParams(-2, -2); nlp.topMargin = (int) (4 * dn); left.addView(note, nlp);
        row.addView(left, new LinearLayout.LayoutParams(0, -2, 1f));
        final TextView num = new TextView(this); num.setTextColor(Color.WHITE); num.setTextSize(34); num.setTypeface(Typeface.create("sans-serif-light", Typeface.NORMAL)); num.setShadowLayer(6, 0, 1, 0x88000000); num.setText("0%");
        row.addView(num, new LinearLayout.LayoutParams(-2, -2));
        col.addView(row);
        final float[] shown = {0f};
        final View bar = new View(this) {
            final Paint bp = new Paint(Paint.ANTI_ALIAS_FLAG);
            @Override protected void onDraw(Canvas c) {
                float w = getWidth(), h = getHeight(), r = h / 2;
                bp.setColor(0x33FFFFFF); c.drawRoundRect(new RectF(0, 0, w, h), r, r, bp);
                float fw = Math.max(h, w * shown[0] / 100f);
                bp.setShader(new LinearGradient(0, 0, Math.max(1f, fw), 0, 0xFFFF8A3C, ACC, Shader.TileMode.CLAMP));
                c.drawRoundRect(new RectF(0, 0, fw, h), r, r, bp); bp.setShader(null);
            }
        };
        LinearLayout.LayoutParams blp = new LinearLayout.LayoutParams(-1, (int) (3 * dn)); blp.topMargin = (int) (14 * dn); col.addView(bar, blp);
        ov.addView(col, clp);
        col.setAlpha(0f); col.animate().alpha(1f).setDuration(500).start(); brand.setAlpha(0f); brand.animate().alpha(1f).setDuration(500).start();
        outer.addView(ov, new FrameLayout.LayoutParams(-1, -1));
        final long t0 = System.currentTimeMillis();
        final int prevStop = prevLoad;   // where the LAST start stopped (100 = it finished)
        loadH.post(new Runnable() {
            int lastTip = -1, savedPct = -2; String lastStage = "";
            public void run() {
                int target = nLoadProgress(); long el = System.currentTimeMillis() - t0;
                if (target != savedPct) { savedPct = target; try { SharedPreferences.Editor ed = sp.edit().putInt("last_load", target); if (target >= 87 && target < 100) ed.putInt("stuck", target); else if (target >= 100) ed.putInt("stuck", 0); ed.commit(); } catch (Throwable t) { } }
                if (target < 0) {      // the world could not be built (usually: not enough memory)
                    pct.setText("COULD NOT LOAD"); tip.setText("Tap anywhere to go back"); num.setText("!"); ov.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { restartApp(); } }); return;
                }
                shown[0] += (target - shown[0]) * 0.12f + 0.15f; if (shown[0] > target) shown[0] = target;     // the bar always creeps forward, never freezes
                bar.invalidate(); num.setText(((int) shown[0]) + "%");
                final String stage = shown[0] >= 100f ? "READY" : shown[0] < 25f ? "PREPARING THE WORLD" : shown[0] < 60f ? "BUILDING THE ROAD" : shown[0] < 90f ? "PLANTING THE FOREST" : "FINISHING UP";
                if (!stage.equals(lastStage)) { lastStage = stage; pct.setText(stage); }
                String nt = ""; if (prevStop >= 0 && prevStop < 100) nt = "Last start stopped at " + prevStop + "%"; if (skipMask != 0) nt += (nt.length() > 0 ? "  ·  " : "") + "Safe mode: " + ((skipMask & 1) != 0 ? "houses off " : "") + ((skipMask & 2) != 0 ? "waterfall off" : "");
                if (nt.length() > 0) { note.setText(nt); note.setVisibility(View.VISIBLE); }
                int ti = (int) (el / 4000) % TIPS.length;
                if (ti != lastTip) { final int nti = ti; if (lastTip < 0) { tip.setText(TIPS[nti].replace("Tip: ", "")); } else { tip.animate().alpha(0f).setDuration(220).withEndAction(new Runnable() { public void run() { tip.setText(TIPS[nti].replace("Tip: ", "")); tip.animate().alpha(1f).setDuration(220).start(); } }).start(); } lastTip = ti; }
                if (target >= 100 && shown[0] >= 100f && el > 1500) {   // ready: fade out, then remove the overlay
                    onWorldReady(outer); ov.animate().alpha(0f).setDuration(450).withEndAction(new Runnable() { public void run() { outer.removeView(ov); loadingView = null; } }).start(); return;
                }
                loadH.postDelayed(this, 50);
            }
        });
    }
    // ---- home lobby: profile top-left, coins / gems + settings top-right, menu + banner in one left column, map chip + big PLAY bottom-right; one shared edge margin; the car stands in the 3D view behind it ----
    // ---- lobby animations: panels pop in / out, XP bar fills, floating dust + slow light streaks over the showroom ----
    void popIn(View layer) {   // fade the whole layer in, and let its card grow from 90% to 100%
        layer.setAlpha(0f); layer.animate().alpha(1f).setDuration(180).start();
        if (layer instanceof android.view.ViewGroup) {
            android.view.ViewGroup vg = (android.view.ViewGroup) layer;
            for (int i = 0; i < vg.getChildCount(); i++) { View c = vg.getChildAt(i); c.setScaleX(0.9f); c.setScaleY(0.9f);
                c.animate().scaleX(1f).scaleY(1f).setDuration(230).setInterpolator(new android.view.animation.DecelerateInterpolator(1.6f)).start(); }
        }
    }
    void popOut(final FrameLayout g, final View layer) {   // shrink a little + fade, then remove (a second tap while closing does nothing)
        if (layer.getParent() != g || layer.getTag() != null) return;
        layer.setTag(Boolean.TRUE);
        if (layer instanceof android.view.ViewGroup) {
            android.view.ViewGroup vg = (android.view.ViewGroup) layer;
            for (int i = 0; i < vg.getChildCount(); i++) vg.getChildAt(i).animate().scaleX(0.94f).scaleY(0.94f).setDuration(130).start();
        }
        layer.animate().alpha(0f).setDuration(130).withEndAction(new Runnable() { public void run() { g.removeView(layer); } }).start();
    }
    void animateBar(final View bar, final float[] frac, final float to, long delay) {   // XP bar grows from empty to its value
        bar.postDelayed(new Runnable() { public void run() {
            android.animation.ValueAnimator va = android.animation.ValueAnimator.ofFloat(0f, to); va.setDuration(900);
            va.setInterpolator(new android.view.animation.DecelerateInterpolator(1.8f));
            va.addUpdateListener(new android.animation.ValueAnimator.AnimatorUpdateListener() { public void onAnimationUpdate(android.animation.ValueAnimator a) { frac[0] = (Float) a.getAnimatedValue(); bar.invalidate(); } });
            va.start(); } }, delay);
    }
    class LobbyFx extends View {   // soft dust specks drifting up + two wide light streaks that sweep across now and then; not clickable, stops by itself when the lobby is removed
        final float dn; final int N = 34;
        final float[] px = new float[N], py = new float[N], pr = new float[N], ps = new float[N], pph = new float[N], pdx = new float[N];
        final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG); long last = 0; float t = 0f;
        final Shader sh1 = new LinearGradient(-60, 0, 60, 0, new int[]{0x00BFD4FF, 0x30E6EEFF, 0x00BFD4FF}, null, Shader.TileMode.CLAMP);
        LobbyFx(Context c, float dn) {
            super(c); this.dn = dn; java.util.Random r = new java.util.Random(7);
            for (int i = 0; i < N; i++) { px[i] = r.nextFloat(); py[i] = r.nextFloat(); pr[i] = 0.7f + r.nextFloat() * 1.9f; ps[i] = 0.012f + r.nextFloat() * 0.032f; pph[i] = r.nextFloat() * 6.283f; pdx[i] = (r.nextFloat() - 0.5f) * 0.01f; }
            setClickable(false);
        }
        @Override protected void onAttachedToWindow() { super.onAttachedToWindow(); last = 0; }
        void streak(Canvas c, float w, float h, float ph, float bw, float angle, int alpha) {   // ph 0..1 = position of the sweep; outside 0..1 = pause
            if (ph < 0f || ph > 1f) return;
            float x = -0.3f * w + ph * 1.6f * w, fade = (float) Math.sin(ph * Math.PI);
            p.setShader(sh1); p.setAlpha((int) (alpha * fade));
            c.save(); c.translate(x, h / 2f); c.rotate(angle); c.scale(bw / 120f, 1f); c.drawRect(-60, -h, 60, h, p); c.restore();
            p.setShader(null);
        }
        @Override protected void onDraw(Canvas c) {
            long now = System.nanoTime(); float dt = last == 0 ? 0.016f : Math.min(0.05f, (now - last) / 1e9f); last = now; t += dt;
            float w = getWidth(), h = getHeight(); if (w <= 0f) return;
            streak(c, w, h, (t % 16f) / 9f, w * 0.20f, -18f, 255);            // 9 s sweep, then a pause
            streak(c, w, h, ((t + 7f) % 21f) / 12f, w * 0.09f, -24f, 200);    // thinner, slower, other rhythm
            p.setStyle(Paint.Style.FILL);
            for (int i = 0; i < N; i++) {
                py[i] -= ps[i] * dt; px[i] += pdx[i] * dt + (float) Math.sin(t * 0.5f + pph[i]) * 0.0004f;
                if (py[i] < -0.03f) { py[i] = 1.03f; px[i] = (px[i] * 7.31f + 0.37f) % 1f; }
                if (px[i] < 0f) px[i] += 1f; else if (px[i] > 1f) px[i] -= 1f;
                float tw = 0.3f + 0.7f * (0.5f + 0.5f * (float) Math.sin(t * 1.3f + pph[i])), x = px[i] * w, y = py[i] * h, r = pr[i] * dn;
                p.setColor(0xE6F0FF); p.setAlpha((int) (tw * 40)); c.drawCircle(x, y, r * 3.2f, p);   // soft halo
                p.setColor(0xE6F0FF); p.setAlpha((int) (tw * 150)); c.drawCircle(x, y, r, p);          // bright core
            }
            postInvalidateOnAnimation();
        }
    }
    class LobbyIcon extends View {
        final int kind; final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        LobbyIcon(Context c, int kind) { super(c); this.kind = kind; }
        @Override protected void onDraw(Canvas c) {
            float w = getWidth(), h = getHeight(), s = Math.min(w, h); c.save(); c.translate((w - s) / 2, (h - s) / 2); c.scale(s / 100f, s / 100f);
            p.setStyle(Paint.Style.FILL); p.setColor(Color.WHITE); p.setStrokeCap(Paint.Cap.ROUND); p.setStrokeJoin(Paint.Join.ROUND);
            Path q = new Path();
            switch (kind) {
                case 0: {   // gear
                    p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(18); c.drawCircle(50, 50, 26, p);
                    p.setStrokeWidth(15); for (int i = 0; i < 8; i++) { double a = i * Math.PI / 4; c.drawLine(50 + (float) Math.cos(a) * 33, 50 + (float) Math.sin(a) * 33, 50 + (float) Math.cos(a) * 44, 50 + (float) Math.sin(a) * 44, p); }
                    break; }
                case 1: {   // car (front view)
                    q.moveTo(14, 62); q.lineTo(14, 50); q.lineTo(24, 28); q.quadTo(26, 22, 34, 22); q.lineTo(66, 22); q.quadTo(74, 22, 76, 28); q.lineTo(86, 50); q.lineTo(86, 62); q.close(); c.drawPath(q, p);
                    c.drawRoundRect(new RectF(14, 58, 30, 80), 4, 4, p); c.drawRoundRect(new RectF(70, 58, 86, 80), 4, 4, p);
                    p.setColor(0xFF2A2D35); Path w2 = new Path(); w2.moveTo(30, 32); w2.lineTo(70, 32); w2.lineTo(78, 48); w2.lineTo(22, 48); w2.close(); c.drawPath(w2, p);
                    c.drawCircle(27, 57, 4.5f, p); c.drawCircle(73, 57, 4.5f, p); break; }
                case 2: {   // stats bars
                    c.drawRoundRect(new RectF(14, 52, 34, 90), 3, 3, p); c.drawRoundRect(new RectF(40, 12, 60, 90), 3, 3, p); c.drawRoundRect(new RectF(66, 34, 86, 90), 3, 3, p); break; }
                case 3: {   // trophy
                    q.moveTo(28, 12); q.lineTo(72, 12); q.lineTo(72, 40); q.quadTo(72, 62, 50, 64); q.quadTo(28, 62, 28, 40); q.close(); c.drawPath(q, p);
                    p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(7); c.drawArc(new RectF(8, 16, 34, 44), 90, 180, false, p); c.drawArc(new RectF(66, 16, 92, 44), -90, 180, false, p);
                    p.setStyle(Paint.Style.FILL); c.drawRect(44, 62, 56, 78, p); c.drawRoundRect(new RectF(30, 78, 70, 90), 4, 4, p); break; }
                case 4: {   // shopping cart
                    p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(8); q.moveTo(6, 14); q.lineTo(20, 14); q.lineTo(30, 62); q.lineTo(78, 62); c.drawPath(q, p);
                    p.setStyle(Paint.Style.FILL); Path b = new Path(); b.moveTo(23, 26); b.lineTo(92, 26); b.lineTo(82, 54); b.lineTo(29, 54); b.close(); c.drawPath(b, p);
                    c.drawCircle(38, 80, 8, p); c.drawCircle(70, 80, 8, p); break; }
                case 5: {   // person (avatar)
                    p.setColor(0xFFDCDDE2); c.drawCircle(50, 38, 20, p); c.drawArc(new RectF(16, 62, 84, 130), 180, 180, true, p); break; }
                case 6: {   // checkered flag
                    p.setColor(0xFF1B1B1F); c.drawRoundRect(new RectF(14, 8, 22, 94), 3, 3, p);
                    Path f = new Path(); f.moveTo(22, 14); f.cubicTo(44, 4, 56, 28, 90, 14); f.lineTo(90, 62); f.cubicTo(56, 76, 44, 52, 22, 62); f.close();
                    c.save(); c.clipPath(f); p.setColor(Color.WHITE); c.drawRect(0, 0, 100, 100, p); p.setColor(0xFF1B1B1F);
                    for (int r = 0; r < 5; r++) for (int cc = 0; cc < 6; cc++) if (((r + cc) & 1) == 0) c.drawRect(22 + cc * 12, 4 + r * 14, 34 + cc * 12, 18 + r * 14, p);
                    c.restore(); break; }
                case 7: {   // plus
                    p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(13); c.drawLine(50, 18, 50, 82, p); c.drawLine(18, 50, 82, 50, p); break; }
                case 8: {   // coin
                    p.setColor(0xFFB8741A); c.drawCircle(50, 50, 47, p); p.setColor(0xFFFFC21A); c.drawCircle(50, 50, 41, p); p.setColor(0xFFFFE070); c.drawCircle(50, 50, 31, p);
                    p.setColor(0xFFE59A10); p.setTextAlign(Paint.Align.CENTER); p.setTypeface(Typeface.DEFAULT_BOLD); p.setTextSize(52); c.drawText("$", 50, 69, p); break; }
                case 9: {   // gem
                    Path gm = new Path(); gm.moveTo(26, 14); gm.lineTo(74, 14); gm.lineTo(94, 38); gm.lineTo(50, 92); gm.lineTo(6, 38); gm.close();
                    p.setShader(new LinearGradient(0, 14, 0, 92, 0xFF7FE3FF, 0xFF1C7BE0, Shader.TileMode.CLAMP)); c.drawPath(gm, p); p.setShader(null);
                    p.setColor(0x66FFFFFF); Path t = new Path(); t.moveTo(26, 14); t.lineTo(50, 38); t.lineTo(74, 14); t.close(); c.drawPath(t, p);
                    p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(3); p.setColor(0x88FFFFFF); c.drawLine(6, 38, 94, 38, p); c.drawLine(50, 38, 50, 92, p); break; }
            }
            c.restore();
        }
    }
    // simple 2D side view of the car in the chosen paint colour (lobby only)
    class CarPreview extends View {
        int col; final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        CarPreview(Context c, int rgb) { super(c); col = rgb; }
        void setColor(int rgb) { col = rgb; invalidate(); }
        @Override protected void onDraw(Canvas c) {
            float w = getWidth(), h = getHeight(), s = Math.min(w / 320f, h / 130f);
            c.save(); c.translate((w - 320f * s) / 2f, (h - 130f * s) / 2f); c.scale(s, s);
            p.setStyle(Paint.Style.FILL); p.setColor(0x55000000); c.drawOval(new RectF(20, 100, 300, 124), p);          // ground shadow
            Path b = new Path(); b.moveTo(10, 92); b.lineTo(14, 70); b.quadTo(20, 60, 50, 56); b.lineTo(100, 38); b.quadTo(130, 18, 160, 18); b.lineTo(205, 18); b.quadTo(235, 20, 252, 46);
            b.lineTo(296, 56); b.quadTo(310, 62, 310, 80); b.lineTo(308, 92); b.close();
            p.setColor(0xFF000000 | col); c.drawPath(b, p);
            p.setColor(0x33FFFFFF); c.drawRect(14, 76, 306, 79, p);                                                    // body line
            Path gl2 = new Path(); gl2.moveTo(108, 40); gl2.quadTo(134, 24, 160, 24); gl2.lineTo(200, 24); gl2.quadTo(226, 26, 240, 46); gl2.lineTo(108, 46); gl2.close();
            p.setColor(0xFF1A2230); c.drawPath(gl2, p);
            p.setColor(0x33FFFFFF); c.drawRect(166, 24, 170, 46, p);
            p.setColor(0xFF0A0A0C); c.drawCircle(76, 94, 22, p); c.drawCircle(248, 94, 22, p);
            p.setColor(0xFFC8CCD4); c.drawCircle(76, 94, 13, p); c.drawCircle(248, 94, 13, p);
            p.setColor(0xFF2A2D35); c.drawCircle(76, 94, 5, p); c.drawCircle(248, 94, 5, p);
            c.restore();
        }
    }
    GradientDrawable lobbyPanel(float dn, int c1, int c2, float rad) {
        GradientDrawable d = new GradientDrawable(GradientDrawable.Orientation.LEFT_RIGHT, new int[]{c1, c2}); d.setCornerRadius(rad * dn); return d;
    }
    float lobbyScale = 1f;
    android.graphics.drawable.Drawable lobbyChip(float dn) {   // shared lobby button look: translucent dark, thin border, blue ripple
        GradientDrawable bg = lobbyPanel(dn, 0xD9181C25, 0xB3181C25, 8); bg.setStroke(Math.max(1, (int) dn), 0x26FFFFFF);
        return new android.graphics.drawable.RippleDrawable(android.content.res.ColorStateList.valueOf(0x446FD0FF), bg, null);
    }
    android.widget.ImageView lobbyIcon(int res) { android.widget.ImageView v = new android.widget.ImageView(this); v.setImageResource(res); return v; }
    static final String[] MAP_NAMES = {"Horizon Valley", "Straight Highway", "Alpine Pass", "Neon City", "Low Poly Racing"};
    TextView mapChip;   // lobby: shows the selected map above PLAY
    static int mapOk(int m) { return m == 4 ? 4 : Math.max(0, Math.min(1, m)); }   // maps that can be driven: 0, 1 and 4 (Low Poly Racing)
    String mapChipText() { return MAP_NAMES[mapOk(sp.getInt("map_idx", 0))]; }
    TextView lobbyText(String s, float sz, int col, boolean bold) {
        TextView t = new TextView(this); t.setText(s); t.setTextColor(col); t.setTextSize(sz * lobbyScale); t.setTypeface(Typeface.create("sans-serif-condensed", bold ? Typeface.BOLD : Typeface.NORMAL)); t.setShadowLayer(4, 0, 1, 0x99000000); return t;
    }
    void paintDot(View d, boolean on, float dn) {
        GradientDrawable gd = new GradientDrawable(); gd.setShape(GradientDrawable.OVAL); gd.setColor(0xFF000000 | ((Integer) d.getTag()).intValue());
        gd.setStroke((int) ((on ? 3 : 1.5f) * dn), on ? 0xFFFFFFFF : 0x99FFFFFF); d.setBackground(gd); d.setScaleX(on ? 1.15f : 1f); d.setScaleY(on ? 1.15f : 1f);
    }
    // ---- map selection (opened from the "Drive the Dream" banner) ----
    void lobbyMaps(final FrameLayout g, final float dn) {
        final FrameLayout layer = new FrameLayout(this); layer.setBackgroundColor(0xEE0B0E14); layer.setClickable(true); layer.setPadding(cutPad[0], cutPad[1], cutPad[2], cutPad[3]);
        LinearLayout root = new LinearLayout(this); root.setOrientation(LinearLayout.VERTICAL); root.setPadding((int) (22 * dn), (int) (14 * dn), (int) (22 * dn), (int) (14 * dn));
        LinearLayout head = new LinearLayout(this); head.setGravity(Gravity.CENTER_VERTICAL);
        LinearLayout tt = new LinearLayout(this); tt.setOrientation(LinearLayout.VERTICAL);
        tt.addView(lobbyText("SELECT MAP", 22, Color.WHITE, true)); tt.addView(lobbyText("Choose where you want to drive", 12, 0xFF9AA3B2, false));
        head.addView(tt, new LinearLayout.LayoutParams(0, -2, 1f));
        FrameLayout x = new FrameLayout(this); x.setBackground(lobbyPanel(dn, 0xE62B2E36, 0xE61E2027, 12));
        TextView xt = lobbyText("\u2715", 16, Color.WHITE, true); xt.setGravity(Gravity.CENTER); x.addView(xt, new FrameLayout.LayoutParams(-1, -1));
        head.addView(x, new LinearLayout.LayoutParams((int) (44 * dn), (int) (44 * dn)));
        x.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { popOut(g, layer); } });
        root.addView(head);
        final String[] names = MAP_NAMES;
        final String[] info = {"Mountain roads, river, bridges and a village", "Endless winding road with solid guardrails", "Hairpins and tunnels in the snow", "Night streets, lights and traffic", "700 m low poly loop, super light for any phone"};
        final String[] tag = {"MIXED  \u00B7  12 km", "SPEED  \u00B7  endless", "DRIFT  \u00B7  9 km", "STREET  \u00B7  7 km", "ARCADE  \u00B7  700 m loop"};
        final int[][] col = {{0xFF2E7D5B, 0xFF123B2C}, {0xFF2D6FB3, 0xFF12304F}, {0xFF6B7FA0, 0xFF222B3D}, {0xFF8A3FC7, 0xFF241038}, {0xFFE8833A, 0xFF4A1F3D}};
        final int[] sel = {sp.getInt("map_idx", 0)};
        final LinearLayout row = new LinearLayout(this); row.setOrientation(LinearLayout.HORIZONTAL);
        final TextView[] btns = new TextView[5]; final FrameLayout[] cards = new FrameLayout[5];
        final Runnable[] refresh = new Runnable[1];
        for (int i = 0; i < 5; i++) {
            final int idx = i; final boolean open = i <= 1 || i == 4;
            FrameLayout c = new FrameLayout(this); cards[i] = c;
            LinearLayout col2 = new LinearLayout(this); col2.setOrientation(LinearLayout.VERTICAL);
            FrameLayout pic = new FrameLayout(this); pic.setBackground(new GradientDrawable(GradientDrawable.Orientation.TL_BR, col[i]));
            if (i <= 1 || i == 4) { android.widget.ImageView im = new android.widget.ImageView(this); im.setScaleType(android.widget.ImageView.ScaleType.CENTER_CROP); im.setImageResource(i == 0 ? R.drawable.loading_bg : i == 1 ? R.drawable.map_highway : R.drawable.map_lowpoly); pic.addView(im, new FrameLayout.LayoutParams(-1, -1)); }
            TextView tg = lobbyText(tag[i], 13, Color.WHITE, true); tg.setPadding((int) (8 * dn), (int) (3 * dn), (int) (8 * dn), (int) (3 * dn)); tg.setBackground(lobbyPanel(dn, 0xCC000000, 0xCC000000, 8));
            FrameLayout.LayoutParams tgp = new FrameLayout.LayoutParams(-2, -2, Gravity.TOP | Gravity.START); tgp.setMargins((int) (8 * dn), (int) (8 * dn), 0, 0); pic.addView(tg, tgp);
            if (!open) { View dim = new View(this); dim.setBackgroundColor(0x88000000); pic.addView(dim, new FrameLayout.LayoutParams(-1, -1));
                TextView lk = lobbyText("\uD83D\uDD12", 44, Color.WHITE, false); lk.setGravity(Gravity.CENTER); pic.addView(lk, new FrameLayout.LayoutParams(-1, -1)); }
            col2.addView(pic, new LinearLayout.LayoutParams(-1, 0, 1f));
            LinearLayout tx = new LinearLayout(this); tx.setOrientation(LinearLayout.VERTICAL); tx.setPadding((int) (12 * dn), (int) (8 * dn), (int) (12 * dn), (int) (10 * dn));
            tx.addView(lobbyText(names[i], 24, Color.WHITE, true)); TextView d = lobbyText(info[i], 15, 0xFF9AA3B2, false); d.setMinLines(2); tx.addView(d);
            TextView b = lobbyText(open ? "SELECT" : "COMING SOON", 17, Color.WHITE, true); b.setGravity(Gravity.CENTER); btns[i] = b;
            LinearLayout.LayoutParams bp = new LinearLayout.LayoutParams(-1, (int) (42 * dn)); bp.topMargin = (int) (8 * dn); tx.addView(b, bp);
            col2.addView(tx, new LinearLayout.LayoutParams(-1, -2));
            c.addView(col2, new FrameLayout.LayoutParams(-1, -1));
            if (open) c.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { sel[0] = idx; sp.edit().putInt("map_idx", idx).apply(); refresh[0].run(); if (mapChip != null) mapChip.setText(mapChipText()); } });
            final android.util.DisplayMetrics dmm = getResources().getDisplayMetrics(); final float scrW = Math.max(dmm.widthPixels, dmm.heightPixels);
            LinearLayout.LayoutParams cp = new LinearLayout.LayoutParams((int) ((scrW - cutPad[0] - cutPad[2] - 44 * dn - 14 * dn) / 2f), -1); cp.rightMargin = (int) (14 * dn); row.addView(c, cp);   // 2 big maps per screen, swipe for the next 2
        }
        refresh[0] = new Runnable() { public void run() {
            for (int i = 0; i < 5; i++) {
                boolean on = sel[0] == i && (i <= 1 || i == 4);
                cards[i].setBackground(lobbyPanel(dn, on ? 0xFF2A3550 : 0xFF1E222B, on ? 0xFF1F2A44 : 0xFF171A21, 16));
                if (i <= 1 || i == 4) { btns[i].setText(on ? "\u2713  SELECTED" : "SELECT"); btns[i].setBackground(lobbyPanel(dn, on ? 0xFF2FA866 : 0xFF3A7BFF, on ? 0xFF1E7D4A : 0xFF2456C8, 12)); }
                else btns[i].setBackground(lobbyPanel(dn, 0xFF3A3F4B, 0xFF2D313B, 12));
            }
        } };
        refresh[0].run();
        android.widget.HorizontalScrollView hs = new android.widget.HorizontalScrollView(this); hs.setHorizontalScrollBarEnabled(false); hs.addView(row, new FrameLayout.LayoutParams(-2, -1));
        LinearLayout.LayoutParams hp = new LinearLayout.LayoutParams(-1, 0, 1f); hp.topMargin = (int) (12 * dn); root.addView(hs, hp);
        layer.addView(root, new FrameLayout.LayoutParams(-1, -1));
        g.addView(layer, new FrameLayout.LayoutParams(-1, -1)); popIn(layer);
    }
    // ---- Play with Friends: local play over the same Wi-Fi / hotspot (no internet). Everyone in the lobby is listed; "+" sends an invitation ----
    boolean netIsBluetooth() {   // true when the only local link is Bluetooth tethering
        try { boolean bt = false; for (java.net.NetworkInterface ni : java.util.Collections.list(java.net.NetworkInterface.getNetworkInterfaces())) {
            if (!ni.isUp() || ni.isLoopback()) continue; String n = ni.getName();
            if (n.matches("(wlan|swlan|ap|softap|eth).*")) { for (java.net.InetAddress a : java.util.Collections.list(ni.getInetAddresses())) if (a instanceof java.net.Inet4Address && !a.isLoopbackAddress()) return false; }
            else if (n.matches("(bt-pan|bnep).*")) bt = true; }
            return bt; } catch (Throwable t) { return false; }
    }
    String localWifiIp() {
        try { for (java.net.NetworkInterface ni : java.util.Collections.list(java.net.NetworkInterface.getNetworkInterfaces())) {
            if (!ni.isUp() || ni.isLoopback() || !ni.getName().matches("(wlan|swlan|ap|softap|eth|bt-pan|bnep|rndis).*")) continue;   // Wi-Fi / hotspot / Bluetooth tethering / USB tethering, not mobile data
            for (java.net.InetAddress a : java.util.Collections.list(ni.getInetAddresses())) if (a instanceof java.net.Inet4Address && !a.isLoopbackAddress()) return a.getHostAddress();
        } } catch (Throwable t) { }
        return null;
    }
    // ---- profile picture: chosen from the gallery, cropped to a small square JPEG, saved, and sent to the other players (LanPlay) ----
    boolean avLoaded; Bitmap myAvatarBmp; byte[] myAvatarJpg;
    final java.util.HashMap<String, Bitmap> avBmp = new java.util.HashMap<>(); final java.util.HashMap<String, String> avBmpKey = new java.util.HashMap<>();
    android.widget.ImageView chipAv; View chipAvIcon; Runnable profRefresh; View profLayer;
    void ensureAvatarLoaded() {
        if (avLoaded) return; avLoaded = true;
        try { java.io.File f = new java.io.File(getFilesDir(), "avatar.jpg");
            if (f.exists()) { java.io.FileInputStream in = new java.io.FileInputStream(f); java.io.ByteArrayOutputStream bo = new java.io.ByteArrayOutputStream(); byte[] b = new byte[4096]; int n; while ((n = in.read(b)) > 0) bo.write(b, 0, n); in.close();
                myAvatarJpg = bo.toByteArray(); myAvatarBmp = BitmapFactory.decodeByteArray(myAvatarJpg, 0, myAvatarJpg.length); if (myAvatarBmp == null) myAvatarJpg = null; }
        } catch (Throwable t) { }
    }
    android.widget.ImageView circleImg(Bitmap b) {
        android.widget.ImageView v = new android.widget.ImageView(this); v.setScaleType(android.widget.ImageView.ScaleType.CENTER_CROP); if (b != null) v.setImageBitmap(b);
        v.setOutlineProvider(new android.view.ViewOutlineProvider() { public void getOutline(View vw, android.graphics.Outline o) { o.setOval(0, 0, vw.getWidth(), vw.getHeight()); } }); v.setClipToOutline(true); return v;
    }
    /** another player's picture as a bitmap (null while it has not arrived or they have none) */
    Bitmap peerAvatar(String pid) {
        LanPlay p = lan; if (p == null || pid == null || pid.length() == 0) return null;
        if (pid.equals(p.id)) return myAvatarBmp;
        String k = p.avatarKey(pid); if (k == null) { avBmp.remove(pid); avBmpKey.remove(pid); return null; }
        if (!k.equals(avBmpKey.get(pid))) { byte[] b = p.avatarOf(pid); Bitmap bm = b == null ? null : BitmapFactory.decodeByteArray(b, 0, b.length); if (bm == null) return null; avBmp.put(pid, bm); avBmpKey.put(pid, k); }
        return avBmp.get(pid);
    }
    void pickAvatar() {
        try { android.content.Intent i = new android.content.Intent(android.content.Intent.ACTION_GET_CONTENT); i.setType("image/*"); i.addCategory(android.content.Intent.CATEGORY_OPENABLE);
            startActivityForResult(android.content.Intent.createChooser(i, "Choose profile picture"), 7101); } catch (Throwable t) { toast("No gallery app found"); }
    }
    @Override protected void onActivityResult(int rc, int res, android.content.Intent data) {
        super.onActivityResult(rc, res, data);
        if (rc == 7101 && res == RESULT_OK && data != null && data.getData() != null) setAvatarFrom(data.getData());
    }
    void setAvatarFrom(android.net.Uri uri) {
        try {
            BitmapFactory.Options o = new BitmapFactory.Options(); o.inJustDecodeBounds = true;
            java.io.InputStream in = getContentResolver().openInputStream(uri); BitmapFactory.decodeStream(in, null, o); in.close();
            int sample = 1; while (Math.min(o.outWidth, o.outHeight) / (sample * 2) >= 640) sample *= 2;
            o = new BitmapFactory.Options(); o.inSampleSize = sample;
            in = getContentResolver().openInputStream(uri); Bitmap src = BitmapFactory.decodeStream(in, null, o); in.close();
            if (src == null) { toast("Could not open that picture"); return; }
            int rot = 0; try { in = getContentResolver().openInputStream(uri); int ori = new android.media.ExifInterface(in).getAttributeInt(android.media.ExifInterface.TAG_ORIENTATION, 1); in.close(); rot = ori == 6 ? 90 : ori == 3 ? 180 : ori == 8 ? 270 : 0; } catch (Throwable t) { }
            if (rot != 0) { Matrix rm = new Matrix(); rm.setRotate(rot); src = Bitmap.createBitmap(src, 0, 0, src.getWidth(), src.getHeight(), rm, true); }
            showCropper(src);
        } catch (Throwable t) { toast("Could not use that picture"); }
    }
    // the round crop screen (like Facebook): drag and pinch the photo behind a circle, then Done
    class CropView extends View {
        final Bitmap bmp; final Matrix m = new Matrix(); float cx, cy, rad, minS, lx, ly;
        final Paint ip = new Paint(Paint.FILTER_BITMAP_FLAG | Paint.ANTI_ALIAS_FLAG), dim = new Paint(Paint.ANTI_ALIAS_FLAG), ring = new Paint(Paint.ANTI_ALIAS_FLAG); final Path hole = new Path(); final ScaleGestureDetector sg;
        CropView(Context c, Bitmap b) {
            super(c); bmp = b; dim.setColor(0xB30B0E14); ring.setStyle(Paint.Style.STROKE); ring.setColor(0xFFFFFFFF); ring.setStrokeWidth(2.5f * c.getResources().getDisplayMetrics().density);
            sg = new ScaleGestureDetector(c, new ScaleGestureDetector.SimpleOnScaleGestureListener() { public boolean onScale(ScaleGestureDetector d) {
                float cur = scaleNow(), ns = Math.max(minS, Math.min(minS * 6f, cur * d.getScaleFactor())); m.postScale(ns / cur, ns / cur, d.getFocusX(), d.getFocusY()); clamp(); invalidate(); return true; } });
        }
        float scaleNow() { float[] v = new float[9]; m.getValues(v); return v[Matrix.MSCALE_X]; }
        @Override protected void onSizeChanged(int w, int h, int ow, int oh) {
            cx = w * 0.42f; cy = h / 2f; rad = Math.min(h * 0.36f, w * 0.3f); minS = 2 * rad / Math.min(bmp.getWidth(), bmp.getHeight());
            m.reset(); m.postScale(minS, minS); m.postTranslate(cx - bmp.getWidth() * minS / 2, cy - bmp.getHeight() * minS / 2);
            hole.reset(); hole.addRect(0, 0, w, h, Path.Direction.CW); hole.addCircle(cx, cy, rad, Path.Direction.CCW);
        }
        void clamp() {   // the photo must always cover the whole circle
            RectF r = new RectF(0, 0, bmp.getWidth(), bmp.getHeight()); m.mapRect(r); float dx = 0, dy = 0;
            if (r.left > cx - rad) dx = cx - rad - r.left; else if (r.right < cx + rad) dx = cx + rad - r.right;
            if (r.top > cy - rad) dy = cy - rad - r.top; else if (r.bottom < cy + rad) dy = cy + rad - r.bottom;
            m.postTranslate(dx, dy);
        }
        @Override public boolean onTouchEvent(MotionEvent e) {
            sg.onTouchEvent(e); int a = e.getActionMasked();
            if (a == MotionEvent.ACTION_DOWN || a == MotionEvent.ACTION_POINTER_DOWN || a == MotionEvent.ACTION_POINTER_UP) { int pi = (a == MotionEvent.ACTION_POINTER_UP && e.getActionIndex() == 0) ? 1 : 0; if (pi < e.getPointerCount()) { lx = e.getX(pi); ly = e.getY(pi); } }
            else if (a == MotionEvent.ACTION_MOVE && !sg.isInProgress() && e.getPointerCount() == 1) { m.postTranslate(e.getX() - lx, e.getY() - ly); lx = e.getX(); ly = e.getY(); clamp(); invalidate(); }
            return true;
        }
        @Override protected void onDraw(Canvas c) { c.drawBitmap(bmp, m, ip); c.drawPath(hole, dim); c.drawCircle(cx, cy, rad, ring); }
        Bitmap result() {   // what is inside the circle, 96 x 96
            Bitmap big = Bitmap.createBitmap(288, 288, Bitmap.Config.ARGB_8888); Canvas c = new Canvas(big); Matrix om = new Matrix(m); om.postTranslate(-(cx - rad), -(cy - rad)); om.postScale(288f / (2 * rad), 288f / (2 * rad)); c.drawBitmap(bmp, om, ip);
            return Bitmap.createScaledBitmap(big, 96, 96, true);
        }
    }
    void showCropper(final Bitmap full) {
        if (!(garageView instanceof FrameLayout)) { int side = Math.min(full.getWidth(), full.getHeight()); saveAvatar(Bitmap.createScaledBitmap(Bitmap.createBitmap(full, (full.getWidth() - side) / 2, (full.getHeight() - side) / 2, side, side), 96, 96, true)); return; }
        final FrameLayout g = (FrameLayout) garageView; final float dn = getResources().getDisplayMetrics().density * lobbyScale;
        final FrameLayout layer = new FrameLayout(this); layer.setBackgroundColor(0xFF0B0E14); layer.setClickable(true); layer.setPadding(cutPad[0], cutPad[1], cutPad[2], cutPad[3]);
        final CropView cv = new CropView(this, full); layer.addView(cv, new FrameLayout.LayoutParams(-1, -1));
        final FrameLayout page = new FrameLayout(this); layer.addView(page, new FrameLayout.LayoutParams((int) (800 * dn), (int) (360 * dn), Gravity.CENTER));
        TextView t = lobbyText("ADJUST PHOTO", 15, Color.WHITE, true); t.setLetterSpacing(0.08f); t.setShadowLayer(0, 0, 0, 0); roomPut(page, t, dn, 40, 22, 300, 24);
        TextView h = lobbyText("Drag and pinch to fit it inside the circle", 11, 0xFFB8C2D2, false); h.setShadowLayer(0, 0, 0, 0); roomPut(page, h, dn, 40, 48, 320, 16);
        RoomBtn cancel = new RoomBtn(dn, 14, R.drawable.ic_room_close, 18, "CANCEL", 15); cancel.styleChip(); roomPut(page, cancel, dn, 612, 196, 168, 54);
        RoomBtn done = new RoomBtn(dn, 14, R.drawable.ic_room_check, 20, "DONE", 17); done.styleGreen(); roomPut(page, done, dn, 612, 258, 168, 54);
        cancel.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { g.removeView(layer); } });
        done.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { Bitmap out = cv.result(); g.removeView(layer); saveAvatar(out); } });
        g.addView(layer, new FrameLayout.LayoutParams(-1, -1));
    }
    void saveAvatar(Bitmap out) {
        try {
            java.io.ByteArrayOutputStream bo = new java.io.ByteArrayOutputStream(); int q = 85;
            do { bo.reset(); out.compress(Bitmap.CompressFormat.JPEG, q, bo); q -= 8; } while (bo.size() > 5000 && q > 30);   // small enough to send to friends in a few packets
            byte[] jpg = bo.toByteArray(); java.io.FileOutputStream fo = new java.io.FileOutputStream(new java.io.File(getFilesDir(), "avatar.jpg")); fo.write(jpg); fo.close();
            myAvatarJpg = jpg; myAvatarBmp = BitmapFactory.decodeByteArray(jpg, 0, jpg.length); avLoaded = true;
            if (lan != null) lan.setAvatar(jpg);
            refreshAvatars();
        } catch (Throwable t) { toast("Could not save the picture"); }
    }
    void clearAvatar() {
        try { new java.io.File(getFilesDir(), "avatar.jpg").delete(); } catch (Throwable t) { }
        myAvatarJpg = null; myAvatarBmp = null; if (lan != null) lan.setAvatar(null); refreshAvatars();
    }
    void refreshAvatars() {
        if (chipAv != null) { if (myAvatarBmp != null) chipAv.setImageBitmap(myAvatarBmp); chipAv.setVisibility(myAvatarBmp != null ? View.VISIBLE : View.GONE); if (chipAvIcon != null) chipAvIcon.setVisibility(myAvatarBmp != null ? View.GONE : View.VISIBLE); }
        if (profRefresh != null) profRefresh.run();
    }
    // ---- profile page (tap the profile at the top left of the lobby) ----
    void lobbyProfile(final FrameLayout g, final float dn) {
        if (profLayer != null && profLayer.getParent() == g) return;
        final FrameLayout layer = new FrameLayout(this); profLayer = layer; layer.setBackgroundColor(0xE60B0E14); layer.setClickable(true); layer.setPadding(cutPad[0], cutPad[1], cutPad[2], cutPad[3]);
        final int MUTED = 0xFF8D96A6;
        final FrameLayout page = new FrameLayout(this); layer.addView(page, new FrameLayout.LayoutParams((int) (800 * dn), (int) (360 * dn), Gravity.CENTER));
        GradientDrawable lb = lobbyPanel(dn, 0xF2191D26, 0xF2141820, 16); lb.setStroke(Math.max(1, (int) dn), 0x26FFFFFF); FrameLayout left = new FrameLayout(this); left.setBackground(lb); left.setClickable(true); roomPut(page, left, dn, 40, 22, 250, 316);
        GradientDrawable rb = lobbyPanel(dn, 0xF2191D26, 0xF2141820, 16); rb.setStroke(Math.max(1, (int) dn), 0x26FFFFFF); FrameLayout right = new FrameLayout(this); right.setBackground(rb); right.setClickable(true); roomPut(page, right, dn, 306, 22, 420, 316);
        // ---- left: picture, name, level ----
        final String nm = playerName();
        final FrameLayout avFl = new FrameLayout(this); avFl.setBackground(roomOval(dn, 0xFF4A8BFF, 0xFF2456C8, 0xCCFFFFFF, 3f, false));
        final TextView ini = lobbyText(LanPlay.initial(nm), 58, Color.WHITE, true); ini.setGravity(Gravity.CENTER); ini.setShadowLayer(0, 0, 0, 0); avFl.addView(ini, new FrameLayout.LayoutParams(-1, -1));
        final android.widget.ImageView pic = circleImg(null); FrameLayout.LayoutParams plp = new FrameLayout.LayoutParams(-1, -1); plp.setMargins((int) (3 * dn), (int) (3 * dn), (int) (3 * dn), (int) (3 * dn)); avFl.addView(pic, plp);
        roomPut(page, avFl, dn, 97, 44, 136, 136); avFl.setClickable(true);
        View.OnClickListener pick = new View.OnClickListener() { public void onClick(View v) { pickAvatar(); } };
        avFl.setOnClickListener(pick);
        RoomBtn pen = new RoomBtn(dn, 18, R.drawable.ic_room_edit, 17, "", 12); pen.style(0xFF1E232D, 0xFF171B24, 0x55FFFFFF, Color.WHITE, 1f); roomPut(page, pen, dn, 196, 146, 36, 36); pen.setOnClickListener(pick);
        TextView name = lobbyText(nm, 22, Color.WHITE, true); name.setGravity(Gravity.CENTER); name.setShadowLayer(0, 0, 0, 0); name.setSingleLine(true); roomPut(page, name, dn, 50, 190, 230, 30);
        profName = name; profInitial = ini;
        View.OnClickListener rename = new View.OnClickListener() { public void onClick(View v) { askName(false); } };
        name.setClickable(true); name.setOnClickListener(rename);
        RoomBtn namePen = new RoomBtn(dn, 14, R.drawable.ic_room_edit, 14, "", 12); namePen.styleChip(); roomPut(page, namePen, dn, 250, 30, 32, 30); namePen.setOnClickListener(rename);
        final int lvl = sp.getInt("player_lvl", 1), xp = Math.max(0, Math.min(100, sp.getInt("player_xp", 0)));
        TextView lv = lobbyText("LEVEL " + lvl, 11, MUTED, false); lv.setLetterSpacing(0.1f); lv.setGravity(Gravity.CENTER); lv.setShadowLayer(0, 0, 0, 0); roomPut(page, lv, dn, 40, 222, 250, 16);
        final float[] xpAnim = {0f}; final View bar = new View(this) { final Paint bp = new Paint(Paint.ANTI_ALIAS_FLAG);
            @Override protected void onDraw(Canvas c) { float w = getWidth(), h = getHeight(); bp.setColor(0x33FFFFFF); c.drawRoundRect(new RectF(0, 0, w, h), h / 2, h / 2, bp);
                bp.setShader(new LinearGradient(0, 0, w, 0, 0xFF4A8BFF, 0xFF6FD0FF, Shader.TileMode.CLAMP)); c.drawRoundRect(new RectF(0, 0, Math.max(h, w * xpAnim[0]), h), h / 2, h / 2, bp); bp.setShader(null); } };
        roomPut(page, bar, dn, 62, 246, 206, 8); animateBar(bar, xpAnim, Math.min(1f, xp / 100f), 250);
        TextView xl = lobbyText("XP", 10, MUTED, false); xl.setShadowLayer(0, 0, 0, 0); roomPut(page, xl, dn, 62, 258, 60, 14);
        TextView xr = lobbyText(xp + " / 100", 10, MUTED, false); xr.setShadowLayer(0, 0, 0, 0); xr.setGravity(Gravity.END); roomPut(page, xr, dn, 168, 258, 100, 14);
        final RoomBtn change = new RoomBtn(dn, 12, R.drawable.ic_room_edit, 15, "CHANGE PHOTO", 12); change.styleChip(); roomPut(page, change, dn, 62, 290, 206, 34); change.setOnClickListener(pick);
        final RoomBtn remove = new RoomBtn(dn, 12, R.drawable.ic_room_close, 14, "", 12); remove.styleChip(); roomPut(page, remove, dn, 230, 290, 38, 34); remove.setVisibility(View.GONE);
        remove.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { clearAvatar(); } });
        // ---- right: numbers + achievements ----
        TextView ph = lobbyText("PROFILE", 14, Color.WHITE, true); ph.setLetterSpacing(0.08f); ph.setShadowLayer(0, 0, 0, 0); ph.setGravity(Gravity.CENTER_VERTICAL); roomPut(page, ph, dn, 330, 36, 200, 24);
        final int best = sp.getInt("best_drift", 0);
        String[] sl = {"BEST DRIFT", "DISTANCE", "COINS", "GEMS"}, sv = {String.valueOf(best), sp.getInt("dist_km", 0) + " km", String.valueOf(sp.getInt("coins", 0)), String.valueOf(sp.getInt("gems", 0))}; int[] sc = {0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFC83A, 0xFF6FD0FF};
        for (int i = 0; i < 4; i++) {
            FrameLayout cell = new FrameLayout(this); cell.setBackground(lobbyPanel(dn, 0x14FFFFFF, 0x14FFFFFF, 12)); roomPut(page, cell, dn, 330 + i * 95, 66, 87, 58);
            TextView a = lobbyText(sl[i], 9.5f, MUTED, false); a.setLetterSpacing(0.06f); a.setShadowLayer(0, 0, 0, 0); a.setSingleLine(true); roomPut(cell, a, dn, 11, 9, 76, 14);
            TextView b = lobbyText(sv[i], 19, sc[i], true); b.setShadowLayer(0, 0, 0, 0); b.setSingleLine(true); b.setGravity(Gravity.CENTER_VERTICAL); roomPut(cell, b, dn, 11, 24, 76, 28);
        }
        TextView ah = lobbyText("ACHIEVEMENTS", 13, Color.WHITE, true); ah.setLetterSpacing(0.08f); ah.setShadowLayer(0, 0, 0, 0); roomPut(page, ah, dn, 330, 144, 200, 20);
        String[] an = {"Drift 500 points in one run", "Reach 200 km/h", "Complete a lap of the valley"}; boolean[] ad = {best >= 500, false, false}; int done = 0;
        for (int i = 0; i < 3; i++) {
            if (ad[i]) done++;
            FrameLayout row = new FrameLayout(this); row.setBackground(lobbyPanel(dn, 0x14FFFFFF, 0x14FFFFFF, 12)); roomPut(page, row, dn, 330, 170 + i * 44, 372, 38);
            android.widget.ImageView dot = new android.widget.ImageView(this); dot.setPadding((int) (5 * dn), (int) (5 * dn), (int) (5 * dn), (int) (5 * dn)); if (ad[i]) dot.setImageResource(R.drawable.ic_room_check);
            dot.setBackground(ad[i] ? roomOval(dn, 0xFF35B874, 0xFF1E7D4A, 0, 0, false) : roomOval(dn, 0x1AFFFFFF, 0x1AFFFFFF, 0, 0, false)); roomPut(row, dot, dn, 10, 6, 26, 26);
            TextView t = lobbyText(an[i], 12, ad[i] ? Color.WHITE : 0xFFD6D8DE, true); t.setShadowLayer(0, 0, 0, 0); t.setSingleLine(true); t.setGravity(Gravity.CENTER_VERTICAL); roomPut(row, t, dn, 46, 0, 230, 38);
            TextView s = lobbyText(ad[i] ? "DONE" : "LOCKED", 10, ad[i] ? 0xFF4ADE80 : MUTED, true); s.setLetterSpacing(0.08f); s.setShadowLayer(0, 0, 0, 0); s.setGravity(Gravity.CENTER_VERTICAL | Gravity.END); roomPut(row, s, dn, 282, 0, 80, 38);
        }
        TextView ac = lobbyText(done + " / 3", 11, MUTED, false); ac.setShadowLayer(0, 0, 0, 0); ac.setGravity(Gravity.END); roomPut(page, ac, dn, 630, 146, 72, 16);
        // ---- close ----
        RoomBtn x = new RoomBtn(dn, 12, R.drawable.ic_room_close, 18, "", 12); x.styleChip(); roomPut(page, x, dn, 742, 10, 40, 40);
        x.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { profRefresh = null; popOut(g, layer); } });
        profRefresh = new Runnable() { public void run() {
            boolean has = myAvatarBmp != null; if (has) pic.setImageBitmap(myAvatarBmp); pic.setVisibility(has ? View.VISIBLE : View.GONE); ini.setVisibility(has ? View.GONE : View.VISIBLE);
            remove.setVisibility(has ? View.VISIBLE : View.GONE); change.setLayoutParams(sizeLp(dn, 62, 290, has ? 160 : 206, 34)); change.label.setText(has ? "CHANGE PHOTO" : "ADD PHOTO"); } };
        profRefresh.run();
        g.addView(layer, new FrameLayout.LayoutParams(-1, -1)); popIn(layer);
    }
    FrameLayout.LayoutParams sizeLp(float dn, int x, int y, int w, int h) { FrameLayout.LayoutParams p = new FrameLayout.LayoutParams((int) (w * dn), (int) (h * dn)); p.leftMargin = (int) (x * dn); p.topMargin = (int) (y * dn); return p; }
    // layout on a 800 x 360 design screen: room card with 6 player seats (left), close button top right, Invite + Start / Ready (right); Invite slides in the list of players
    void roomPut(FrameLayout page, View v, float dn, int x, int y, int w, int h) { FrameLayout.LayoutParams p = new FrameLayout.LayoutParams((int) (w * dn), (int) (h * dn)); p.leftMargin = (int) (x * dn); p.topMargin = (int) (y * dn); page.addView(v, p); }
    // one button look for the whole room: rounded, thin border, ripple, small press-in, optional white icon + label
    class RoomBtn extends FrameLayout {
        final android.widget.ImageView icon; final TextView label; final float dn, rad; int styleKey = 0;
        RoomBtn(float dn, float rad, int iconRes, float iconDp, String text, float size) {
            super(MainActivity.this); this.dn = dn; this.rad = rad;
            LinearLayout row = new LinearLayout(MainActivity.this); row.setOrientation(LinearLayout.HORIZONTAL); row.setGravity(Gravity.CENTER);
            icon = new android.widget.ImageView(MainActivity.this); if (iconRes != 0) { icon.setImageResource(iconRes); row.addView(icon, new LinearLayout.LayoutParams((int) (iconDp * dn), (int) (iconDp * dn))); }
            label = lobbyText(text, size, Color.WHITE, true); label.setShadowLayer(0, 0, 0, 0); label.setLetterSpacing(0.08f); label.setSingleLine(true); label.setIncludeFontPadding(false);
            if (text.length() > 0) { LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-2, -2); if (iconRes != 0) lp.leftMargin = (int) (8 * dn); row.addView(label, lp); }
            addView(row, new FrameLayout.LayoutParams(-2, -2, Gravity.CENTER)); setClickable(true);
            setOnTouchListener(new View.OnTouchListener() { public boolean onTouch(View v, MotionEvent e) {
                int a = e.getActionMasked();
                if (a == MotionEvent.ACTION_DOWN) v.animate().scaleX(0.96f).scaleY(0.96f).setDuration(70).start();
                else if (a == MotionEvent.ACTION_UP || a == MotionEvent.ACTION_CANCEL) v.animate().scaleX(1f).scaleY(1f).setDuration(110).start();
                return false; } });
        }
        // fill = vertical gradient top -> bottom, stroke = border colour (0 = none)
        void style(int top, int bottom, int stroke, int textCol, float alpha) {
            int key = top * 31 + bottom * 17 + stroke * 7 + textCol + (int) (alpha * 100); if (key == styleKey) return; styleKey = key;   // only restyle on a real change, so a running ripple is never cut off
            GradientDrawable g = new GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM, new int[]{top, bottom}); g.setCornerRadius(rad * dn); if (stroke != 0) g.setStroke(Math.max(1, (int) dn), stroke);
            GradientDrawable mask = new GradientDrawable(); mask.setColor(0xFF000000); mask.setCornerRadius(rad * dn);
            setBackground(new android.graphics.drawable.RippleDrawable(android.content.res.ColorStateList.valueOf(0x33FFFFFF), g, mask));
            label.setTextColor(textCol); icon.setAlpha(alpha); label.setAlpha(alpha == 1f ? 1f : 0.9f);
        }
        void stylePrimary() { style(0xFF4A8BFF, 0xFF2456C8, 0x336FA0FF, Color.WHITE, 1f); }
        void styleGreen() { style(0xFF35B874, 0xFF1E7D4A, 0x3376E8A8, Color.WHITE, 1f); }
        void styleChip() { style(0xE61E232D, 0xE6171B24, 0x26FFFFFF, Color.WHITE, 1f); }
        void styleMuted() { style(0xE61E232D, 0xE6171B24, 0x1AFFFFFF, 0xFF8D96A6, 0.55f); }
    }
    // room panels slide in from the right and fade; the tag holds where a panel is heading (it stays VISIBLE while it slides out)
    boolean panelOpen(View v) { return v.getVisibility() == View.VISIBLE && !Boolean.FALSE.equals(v.getTag()); }
    void panelShow(final View v, boolean open, float dn) {
        if (panelOpen(v) == open) return; v.setTag(Boolean.valueOf(open)); v.animate().cancel();
        if (open) { if (v.getVisibility() != View.VISIBLE) { v.setAlpha(0f); v.setTranslationX(60f * dn); v.setVisibility(View.VISIBLE); }
            v.animate().alpha(1f).translationX(0f).setStartDelay(60).setDuration(300).setInterpolator(new android.view.animation.DecelerateInterpolator(2f)).withEndAction(null).start(); }
        else v.animate().alpha(0f).translationX(60f * dn).setStartDelay(0).setDuration(220).setInterpolator(new android.view.animation.AccelerateInterpolator(1.4f)).withEndAction(new Runnable() { public void run() { if (Boolean.FALSE.equals(v.getTag())) v.setVisibility(View.GONE); } }).start();
    }
    void roomSide(View box, View side, float dn, boolean open) { if (panelOpen(side) == open) return; panelShow(side, open, dn); if (open) { try { ((android.view.inputmethod.InputMethodManager) getSystemService(Context.INPUT_METHOD_SERVICE)).hideSoftInputFromWindow(side.getWindowToken(), 0); } catch (Throwable t) { } } }   // player list opens beside the card
    GradientDrawable roomOval(float dn, int top, int bottom, int stroke, float strokeDp, boolean dashed) {
        GradientDrawable d = new GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM, new int[]{top, bottom}); d.setShape(GradientDrawable.OVAL);
        if (stroke != 0) { if (dashed) d.setStroke((int) (strokeDp * dn), stroke, 5 * dn, 4 * dn); else d.setStroke((int) (strokeDp * dn), stroke); }
        return d;
    }
    void lobbyRoom(final FrameLayout g, final float dn) {
        if (roomLayer != null && roomLayer.getParent() == g) return;
        goOnline(); getWindow().setSoftInputMode(android.view.WindowManager.LayoutParams.SOFT_INPUT_ADJUST_PAN);   // the keyboard pans the screen instead of squeezing the card
        final FrameLayout layer = new FrameLayout(this); roomLayer = layer; layer.setBackgroundColor(0xE60B0E14); layer.setClickable(true); layer.setPadding(cutPad[0], cutPad[1], cutPad[2], cutPad[3]);
        final int MUTED = 0xFF8D96A6, GREEN = 0xFF4ADE80;
        final FrameLayout page = new FrameLayout(this); layer.addView(page, new FrameLayout.LayoutParams((int) (800 * dn), (int) (360 * dn), Gravity.CENTER));
        // ---- room card ----
        final FrameLayout box = new FrameLayout(this); GradientDrawable bb = lobbyPanel(dn, 0xF2191D26, 0xF2141820, 18); bb.setStroke(Math.max(1, (int) dn), 0x26FFFFFF); box.setBackground(bb); box.setClickable(true);
        roomPut(page, box, dn, 55, 22, 430, 318);   // card on the left; the player list opens beside it
        TextView title = lobbyText("PLAY WITH FRIENDS", 15, Color.WHITE, true); title.setLetterSpacing(0.08f); title.setShadowLayer(0, 0, 0, 0); title.setSingleLine(true); title.setGravity(Gravity.CENTER_VERTICAL); roomPut(box, title, dn, 22, 14, 260, 24);
        final TextView count = lobbyText("", 12, 0xFFD6D8DE, true); count.setGravity(Gravity.CENTER); count.setShadowLayer(0, 0, 0, 0); count.setBackground(lobbyPanel(dn, 0x22FFFFFF, 0x22FFFFFF, 12)); roomPut(box, count, dn, 346, 14, 62, 24);
        final TextView chip = lobbyText("", 11, MUTED, false); chip.setShadowLayer(0, 0, 0, 0); chip.setSingleLine(true); chip.setGravity(Gravity.CENTER_VERTICAL); chip.setCompoundDrawablePadding((int) (6 * dn)); roomPut(box, chip, dn, 22, 40, 240, 16);
        final TextView mapTv = lobbyText("", 11, MUTED, false); mapTv.setShadowLayer(0, 0, 0, 0); mapTv.setSingleLine(true); mapTv.setGravity(Gravity.CENTER_VERTICAL | Gravity.END); roomPut(box, mapTv, dn, 240, 40, 168, 16);
        View div = new View(this); div.setBackgroundColor(0x1AFFFFFF); roomPut(box, div, dn, 22, 64, 386, 1);
        final FrameLayout[] seat = new FrameLayout[LanPlay.MAX]; final TextView[] seatInit = new TextView[LanPlay.MAX], seatName = new TextView[LanPlay.MAX];
        final android.widget.ImageView[] seatAdd = new android.widget.ImageView[LanPlay.MAX], seatOk = new android.widget.ImageView[LanPlay.MAX]; final int[] seatKey = new int[LanPlay.MAX]; final android.widget.ImageView[] seatImg = new android.widget.ImageView[LanPlay.MAX]; final Bitmap[] seatBm = new Bitmap[LanPlay.MAX];
        for (int i = 0; i < LanPlay.MAX; i++) {
            int cx = 42 + (i % 3) * 143, cy = 74 + (i / 3) * 86;
            FrameLayout s = new FrameLayout(this); seat[i] = s;
            TextView in = lobbyText("", 22, Color.WHITE, true); in.setGravity(Gravity.CENTER); in.setShadowLayer(0, 0, 0, 0); seatInit[i] = in; s.addView(in, new FrameLayout.LayoutParams(-1, -1));
            android.widget.ImageView im = circleImg(null); im.setVisibility(View.GONE); seatImg[i] = im; FrameLayout.LayoutParams ilp = new FrameLayout.LayoutParams(-1, -1); ilp.setMargins((int) (3 * dn), (int) (3 * dn), (int) (3 * dn), (int) (3 * dn)); s.addView(im, ilp);
            android.widget.ImageView ad = new android.widget.ImageView(this); ad.setImageResource(R.drawable.ic_room_invite); ad.setAlpha(0.5f); seatAdd[i] = ad; s.addView(ad, new FrameLayout.LayoutParams((int) (24 * dn), (int) (24 * dn), Gravity.CENTER));
            android.widget.ImageView ok = new android.widget.ImageView(this); ok.setImageResource(R.drawable.ic_room_check); ok.setPadding((int) (3 * dn), (int) (3 * dn), (int) (3 * dn), (int) (3 * dn)); ok.setBackground(roomOval(dn, 0xFF35B874, 0xFF1E7D4A, 0xFF171B23, 2f, false)); ok.setVisibility(View.GONE); seatOk[i] = ok;
            s.addView(ok, new FrameLayout.LayoutParams((int) (22 * dn), (int) (22 * dn), Gravity.BOTTOM | Gravity.END));
            roomPut(box, s, dn, cx, cy, 60, 60);
            TextView nm = lobbyText("", 12, MUTED, false); nm.setGravity(Gravity.CENTER); nm.setSingleLine(true); nm.setShadowLayer(0, 0, 0, 0); nm.setEllipsize(android.text.TextUtils.TruncateAt.END); seatName[i] = nm; roomPut(box, nm, dn, cx - 35, cy + 66, 130, 18);
        }
        final TextView note = lobbyText("", 11, MUTED, false); note.setGravity(Gravity.CENTER); note.setShadowLayer(0, 0, 0, 0); roomPut(box, note, dn, 0, 246, 430, 16);
        // ---- close ----
        RoomBtn x = new RoomBtn(dn, 12, R.drawable.ic_room_close, 18, "", 12); x.styleChip(); roomPut(page, x, dn, 742, 27, 38, 38);   // right edge lines up with the chat panel, centred on the title row
        x.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { if (lan != null) lan.leave(); popOut(g, layer); } });
        // ---- invite + start / ready ----
        final RoomBtn plus = new RoomBtn(dn, 12, R.drawable.ic_room_invite, 20, "INVITE", 15); plus.stylePrimary(); roomPut(box, plus, dn, 22, 270, 187, 38);   // Invite bottom left, Start bottom right, inside the card
        final RoomBtn go = new RoomBtn(dn, 12, R.drawable.ic_room_play, 18, "START", 15); roomPut(box, go, dn, 221, 270, 187, 38);
        // ---- room chat (right of the card; the player list slides over it) ----
        final FrameLayout chatBox = new FrameLayout(this); GradientDrawable cbg = lobbyPanel(dn, 0xFA1E232D, 0xFA171B24, 18); cbg.setStroke(Math.max(1, (int) dn), 0x33FFFFFF); chatBox.setBackground(cbg); chatBox.setClickable(true); roomPut(page, chatBox, dn, 500, 66, 280, 274); chatBox.setVisibility(View.GONE);   // closed until the chat button is tapped
        TextView cth = lobbyText("ROOM CHAT", 13, Color.WHITE, true); cth.setLetterSpacing(0.08f); cth.setShadowLayer(0, 0, 0, 0); cth.setGravity(Gravity.CENTER_VERTICAL); roomPut(chatBox, cth, dn, 18, 12, 150, 32);
        View cdiv = new View(this); cdiv.setBackgroundColor(0x1AFFFFFF); roomPut(chatBox, cdiv, dn, 14, 54, 252, 1);
        final RoomBtn chatX = new RoomBtn(dn, 10, R.drawable.ic_room_close, 14, "", 12); chatX.styleChip(); roomPut(chatBox, chatX, dn, 234, 12, 32, 32);
        final ScrollView chatSc = new ScrollView(this); chatSc.setVerticalScrollBarEnabled(false); chatSc.setOverScrollMode(View.OVER_SCROLL_NEVER); final LinearLayout chatList = new LinearLayout(this); chatList.setOrientation(LinearLayout.VERTICAL); chatList.setPadding((int) (4 * dn), (int) (4 * dn), (int) (4 * dn), 0); chatSc.addView(chatList); roomPut(chatBox, chatSc, dn, 10, 62, 260, 164);
        final android.widget.EditText chatIn = new android.widget.EditText(this); chatIn.setHint("Message"); chatIn.setHintTextColor(MUTED); chatIn.setTextColor(Color.WHITE); chatIn.setTextSize(12f * lobbyScale); chatIn.setTypeface(Typeface.create("sans-serif-condensed", Typeface.NORMAL)); chatIn.setSingleLine(true);
        chatIn.setFilters(new android.text.InputFilter[]{new android.text.InputFilter.LengthFilter(120)}); chatIn.setImeOptions(android.view.inputmethod.EditorInfo.IME_ACTION_SEND | android.view.inputmethod.EditorInfo.IME_FLAG_NO_EXTRACT_UI);
        chatIn.setBackground(lobbyPanel(dn, 0x14FFFFFF, 0x14FFFFFF, 12)); chatIn.setPadding((int) (12 * dn), 0, (int) (12 * dn), 0); roomPut(chatBox, chatIn, dn, 10, 232, 204, 34);
        final RoomBtn chatSend = new RoomBtn(dn, 12, R.drawable.ic_room_send, 18, "", 12); chatSend.stylePrimary(); roomPut(chatBox, chatSend, dn, 220, 232, 50, 34);
        final Runnable sendChat = new Runnable() { public void run() { String t = chatIn.getText().toString().trim(); if (t.length() == 0 || lan == null) return; if (!lan.inRoom()) { toast("Invite a friend first"); return; } lan.say(t); chatIn.setText(""); } };
        chatSend.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { sendChat.run(); } });
        chatIn.setOnEditorActionListener(new TextView.OnEditorActionListener() { public boolean onEditorAction(TextView v, int a, KeyEvent e) { if (a == android.view.inputmethod.EditorInfo.IME_ACTION_SEND) { sendChat.run(); return true; } return false; } });
        final String[] chatKey = {""};
        // ---- player list (opens from Invite) ----
        final FrameLayout side = new FrameLayout(this); GradientDrawable sb = lobbyPanel(dn, 0xFA1E232D, 0xFA171B24, 18); sb.setStroke(Math.max(1, (int) dn), 0x33FFFFFF); side.setBackground(sb); side.setClickable(true); side.setVisibility(View.GONE);
        roomPut(page, side, dn, 500, 66, 280, 274);
        TextView ph = lobbyText("NEARBY PLAYERS", 13, Color.WHITE, true); ph.setLetterSpacing(0.08f); ph.setShadowLayer(0, 0, 0, 0); ph.setGravity(Gravity.CENTER_VERTICAL); roomPut(side, ph, dn, 18, 12, 150, 32);
        RoomBtn sx = new RoomBtn(dn, 10, R.drawable.ic_room_close, 14, "", 12); sx.styleChip(); roomPut(side, sx, dn, 234, 12, 32, 32);
        View sdiv = new View(this); sdiv.setBackgroundColor(0x1AFFFFFF); roomPut(side, sdiv, dn, 14, 54, 252, 1);
        ScrollView sc = new ScrollView(this); sc.setVerticalScrollBarEnabled(false); sc.setOverScrollMode(View.OVER_SCROLL_NEVER); final LinearLayout list = new LinearLayout(this); list.setOrientation(LinearLayout.VERTICAL); sc.addView(list); roomPut(side, sc, dn, 10, 62, 260, 204);
        // ---- chat button (top right, left of close): opens / closes the chat; red dot = unread message ----
        final RoomBtn chatBtn = new RoomBtn(dn, 12, R.drawable.ic_room_chat, 18, "", 12); chatBtn.styleChip(); roomPut(page, chatBtn, dn, 696, 27, 38, 38);
        final RoomBtn micBtn = new RoomBtn(dn, 12, 0, 0, "\uD83C\uDFA4", 15); micBtn.styleMuted(); roomPut(page, micBtn, dn, 652, 27, 38, 38);       // voice chat: microphone
        final RoomBtn spkBtn = new RoomBtn(dn, 12, 0, 0, "\uD83D\uDD0A", 15); spkBtn.styleChip(); roomPut(page, spkBtn, dn, 608, 27, 38, 38);       // voice chat: hear / mute the friends
        micBtn.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { toggleMic(); } });
        spkBtn.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { toggleSpk(); } });
        final View chatDot = new View(this); GradientDrawable cdd = new GradientDrawable(); cdd.setShape(GradientDrawable.OVAL); cdd.setColor(0xFFEF4444); cdd.setStroke(Math.max(1, (int) (1.5f * dn)), 0xFF171B23); chatDot.setBackground(cdd); chatDot.setVisibility(View.GONE); roomPut(page, chatDot, dn, 724, 24, 12, 12);
        final int[] seen = {0};
        chatX.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { chatBtn.performClick(); } });
        // the card sits in the middle while chat and player list are closed, and slides left when one of them opens
        final float[] cur = {130f * dn}; box.setTranslationX(cur[0]);
        final Runnable fit = new Runnable() { public void run() { float t = (panelOpen(chatBox) || panelOpen(side)) ? 0f : 130f * dn; if (cur[0] != t) { cur[0] = t; box.animate().translationX(t).setDuration(320).setInterpolator(new android.view.animation.DecelerateInterpolator(2f)).start(); } } };
        chatBtn.setOnClickListener(new View.OnClickListener() { public void onClick(View v) {
            if (!panelOpen(chatBox)) {
                roomSide(box, side, dn, false); panelShow(chatBox, true, dn); chatBtn.stylePrimary(); chatDot.setVisibility(View.GONE); if (lan != null) seen[0] = lan.chatLog().size();
                chatSc.post(new Runnable() { public void run() { chatSc.fullScroll(View.FOCUS_DOWN); } });
            } else {
                panelShow(chatBox, false, dn); chatBtn.styleChip();
                try { ((android.view.inputmethod.InputMethodManager) getSystemService(Context.INPUT_METHOD_SERVICE)).hideSoftInputFromWindow(chatIn.getWindowToken(), 0); } catch (Throwable t) { }
            }
            fit.run(); } });
        sx.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { roomSide(box, side, dn, false); fit.run(); } });
        layer.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { roomSide(box, side, dn, false); fit.run(); } });
        final View.OnClickListener openList = new View.OnClickListener() { public void onClick(View v) { if (lan != null && (!lan.inRoom() || lan.hosting)) { roomSide(box, side, dn, true); fit.run(); } } };
        plus.setOnClickListener(openList);
        go.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { if (lan == null) return; if (!lan.inRoom()) toast("Tap Invite to add a friend"); else if (!lan.hosting) lan.setReady(!lan.isReady()); else if (lan.canStart()) lan.start(); else toast(lan.players().size() < 2 ? "Wait for a friend to join first" : "Everyone must be ready to start"); } });
        g.addView(layer, new FrameLayout.LayoutParams(-1, -1)); popIn(layer);
        loadH.post(new Runnable() { String shown = null; public void run() {
            if (layer.getParent() != g || garageView != g) return;
            String ip = localWifiIp(); chip.setText(ip != null ? (netIsBluetooth() ? "Bluetooth connected" : "Network connected") + "  \u00B7  " + ip : "Connect to Wi-Fi, hotspot or Bluetooth tethering");
            { GradientDrawable dot = new GradientDrawable(); dot.setShape(GradientDrawable.OVAL); dot.setColor(ip != null ? GREEN : 0xFFF59E0B); dot.setSize((int) (7 * dn), (int) (7 * dn)); chip.setCompoundDrawablesWithIntrinsicBounds(dot, null, null, null); }
            chip.setTextColor(ip != null ? 0xFFB8C2D2 : 0xFFF5B54A);
            final LanPlay p = lan;
            if (p != null) {
                java.util.List<LanPlay.Player> all = p.players(); boolean in = p.inRoom(), guest = in && !p.hosting;
                count.setText(Math.max(1, all.size()) + " / " + LanPlay.MAX); voiceBtns(micBtn, spkBtn); mapTv.setText(MAP_NAMES[mapOk(in ? p.map : sp.getInt("map_idx", 0))]);
                for (int i = 0; i < LanPlay.MAX; i++) {
                    LanPlay.Player q = null; for (LanPlay.Player o : all) if (o.slot == i) q = o;
                    boolean meOnly = !in && i == 0, filled = q != null || meOnly, me = meOnly || (q != null && q.slot == p.mySlot);
                    boolean rd = q != null && q.slot > 0 && (q.slot == p.mySlot ? p.isReady() : q.ready);
                    String nm = me ? "You" : (q != null ? q.name : "");
                    if (filled && (meOnly || i == 0)) nm += "  ·  Host";
                    seatInit[i].setText(meOnly ? LanPlay.initial(p.myName) : (q != null ? LanPlay.initial(q.name) : ""));
                    int key = (filled ? 1 : 0) | (rd ? 2 : 0) | (me ? 4 : 0);
                    if (key != seatKey[i]) { seatKey[i] = key;
                        if (!filled) seat[i].setBackground(roomOval(dn, 0x0DFFFFFF, 0x0DFFFFFF, 0x55FFFFFF, 1.6f, true));
                        else seat[i].setBackground(roomOval(dn, me ? 0xFF4A8BFF : 0xFF3F4A63, me ? 0xFF2456C8 : 0xFF2E3650, rd ? GREEN : (me ? 0xCCFFFFFF : 0x55FFFFFF), rd ? 3f : 2f, false));
                    }
                    Bitmap sb2 = !filled ? null : (me ? myAvatarBmp : peerAvatar(q != null ? q.id : null));   // profile pictures: mine from the gallery, the others as they arrive over the network
                    if (sb2 != seatBm[i]) { seatBm[i] = sb2; if (sb2 != null) seatImg[i].setImageBitmap(sb2); seatImg[i].setVisibility(sb2 != null ? View.VISIBLE : View.GONE); seatInit[i].setVisibility(sb2 != null ? View.GONE : View.VISIBLE); }
                    seatAdd[i].setVisibility(filled ? View.GONE : View.VISIBLE); seatOk[i].setVisibility(rd ? View.VISIBLE : View.GONE);
                    seat[i].setOnClickListener(filled ? null : openList); seat[i].setClickable(!filled);
                    seatName[i].setText(filled ? ((voice != null && (me ? voice.selfSpeaking() : voice.speaking(i)) ? "\uD83C\uDFA4 " : "") + nm) : "Open"); seatName[i].setTextColor(!filled ? 0xFF5B6475 : (rd ? GREEN : (me ? Color.WHITE : 0xFFD6D8DE)));
                }
                boolean can = p.canStart(), meReady = p.isReady(); int guests = 0, ok = 0; for (LanPlay.Player o : all) if (o.slot > 0) { guests++; if (o.slot == p.mySlot ? meReady : o.ready) ok++; }
                if (guest) { go.label.setText(meReady ? "READY" : "READY UP"); go.icon.setImageResource(R.drawable.ic_room_check); if (meReady) go.styleGreen(); else go.stylePrimary(); }
                else { go.label.setText("START"); go.icon.setImageResource(R.drawable.ic_room_play); if (can) go.styleGreen(); else go.styleMuted(); }   // green when everyone is ready; muted while it cannot be pressed yet
                note.setTextColor((!guest && can) || (guest && meReady) ? GREEN : MUTED); note.setText(guest ? (meReady ? "Waiting for the host to start" : "Tap Ready when you are set") : (can ? "Everyone is ready — press Start" : (guests > 0 ? "Ready: " + ok + " / " + guests : "Tap Invite to add a friend")));
                { java.util.List<LanPlay.Chat> cl = p.chatLog(); String ck = cl.size() + ":" + p.inRoom() + ":" + p.mySlot; chatIn.setEnabled(p.inRoom()); chatIn.setAlpha(p.inRoom() ? 1f : 0.5f);
                  if (!ck.equals(chatKey[0])) { chatKey[0] = ck; chatList.removeAllViews();
                    if (cl.isEmpty()) { TextView e = lobbyText(p.inRoom() ? "No messages yet.\nSay hi to your friends!" : "Invite a friend to start chatting.", 11, MUTED, false); e.setGravity(Gravity.CENTER); e.setShadowLayer(0, 0, 0, 0); e.setPadding(0, (int) (50 * dn), 0, 0); chatList.addView(e, new LinearLayout.LayoutParams(-1, -2)); }
                    for (LanPlay.Chat c : cl) { boolean mine = c.slot == p.mySlot; LinearLayout col = new LinearLayout(MainActivity.this); col.setOrientation(LinearLayout.VERTICAL);
                        if (!mine) { TextView n = lobbyText(c.name, 9.5f, MUTED, true); n.setShadowLayer(0, 0, 0, 0); n.setPadding((int) (4 * dn), 0, 0, (int) (2 * dn)); col.addView(n); }
                        TextView b = lobbyText(c.text, 12, Color.WHITE, false); b.setShadowLayer(0, 0, 0, 0); b.setMaxWidth((int) (190 * dn)); b.setPadding((int) (10 * dn), (int) (6 * dn), (int) (10 * dn), (int) (6 * dn)); b.setBackground(mine ? lobbyPanel(dn, 0xFF4A8BFF, 0xFF2456C8, 12) : lobbyPanel(dn, 0x24FFFFFF, 0x24FFFFFF, 12)); col.addView(b);
                        LinearLayout.LayoutParams clp = new LinearLayout.LayoutParams(-2, -2); clp.gravity = mine ? Gravity.END : Gravity.START; clp.bottomMargin = (int) (6 * dn); chatList.addView(col, clp); }
                    chatSc.post(new Runnable() { public void run() { chatSc.fullScroll(View.FOCUS_DOWN); } }); } }
                plus.setVisibility(guest ? View.GONE : View.VISIBLE); if (guest) roomSide(box, side, dn, false);
                { int chatN = p.chatLog().size(); if (chatN < seen[0]) seen[0] = chatN; if (panelOpen(chatBox) && !panelOpen(side)) seen[0] = chatN; chatDot.setVisibility(chatN > seen[0] ? View.VISIBLE : View.GONE); fit.run(); }   // red dot while a message is waiting
                { FrameLayout.LayoutParams goLp = (FrameLayout.LayoutParams) go.getLayoutParams(); int wantW = (int) ((guest ? 386 : 187) * dn), wantL = (int) ((guest ? 22 : 221) * dn); if (goLp.width != wantW || goLp.leftMargin != wantL) { goLp.width = wantW; goLp.leftMargin = wantL; go.setLayoutParams(goLp); } }   // guest: Ready spans the whole row
                java.util.List<LanPlay.Near> near = p.nearby(); StringBuilder key = new StringBuilder();
                for (LanPlay.Near q : near) key.append('|').append(q.id).append(q.name).append(q.busy).append(q.invited).append(p.avatarKey(q.id));
                if (!key.toString().equals(shown)) { shown = key.toString(); list.removeAllViews();
                    if (near.isEmpty()) { TextView e = lobbyText("Searching for players…\nAsk your friends to open the lobby.", 11, MUTED, false); e.setShadowLayer(0, 0, 0, 0); e.setGravity(Gravity.CENTER); e.setPadding((int) (10 * dn), (int) (30 * dn), (int) (10 * dn), 0); list.addView(e, new LinearLayout.LayoutParams(-1, -2)); }
                    for (final LanPlay.Near q : near) {
                        LinearLayout row = new LinearLayout(MainActivity.this); row.setGravity(Gravity.CENTER_VERTICAL); row.setBackground(lobbyPanel(dn, 0x12FFFFFF, 0x12FFFFFF, 12)); row.setPadding((int) (8 * dn), (int) (7 * dn), (int) (8 * dn), (int) (7 * dn));
                        TextView dot = lobbyText(LanPlay.initial(q.name), 14, Color.WHITE, true); dot.setGravity(Gravity.CENTER); dot.setShadowLayer(0, 0, 0, 0); dot.setBackground(roomOval(dn, 0xFF3F4A63, 0xFF2E3650, 0x44FFFFFF, 1.5f, false)); row.addView(dot, new LinearLayout.LayoutParams((int) (36 * dn), (int) (36 * dn)));
                        Bitmap pb = peerAvatar(q.id); if (pb != null) { android.widget.ImageView pi = circleImg(pb); row.removeView(dot); row.addView(pi, 0, new LinearLayout.LayoutParams((int) (36 * dn), (int) (36 * dn))); }
                        TextView name = lobbyText(q.name, 12, Color.WHITE, true); name.setShadowLayer(0, 0, 0, 0); name.setSingleLine(true); name.setPadding((int) (9 * dn), 0, (int) (4 * dn), 0); row.addView(name, new LinearLayout.LayoutParams(0, -2, 1f));
                        boolean free = !q.busy && !q.invited;
                        if (free) { RoomBtn add = new RoomBtn(dn, 17, R.drawable.ic_room_invite, 18, "", 12); add.stylePrimary(); row.addView(add, new LinearLayout.LayoutParams((int) (34 * dn), (int) (34 * dn)));
                            add.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { inviteFriend(q); } }); }
                        else { TextView st = lobbyText(q.busy ? "In a room" : "Invited", 10, q.busy ? MUTED : GREEN, true); st.setShadowLayer(0, 0, 0, 0); st.setGravity(Gravity.CENTER); st.setPadding((int) (9 * dn), (int) (5 * dn), (int) (9 * dn), (int) (5 * dn)); st.setBackground(lobbyPanel(dn, 0x1AFFFFFF, 0x1AFFFFFF, 10)); row.addView(st, new LinearLayout.LayoutParams(-2, -2)); }
                        LinearLayout.LayoutParams rp = new LinearLayout.LayoutParams(-1, -2); rp.bottomMargin = (int) (8 * dn); list.addView(row, rp);
                    }
                }
            }
            loadH.postDelayed(this, 400);
        } });
    }
    // ---- local Wi-Fi / hotspot session ----
    LanPlay lan; android.net.wifi.WifiManager.WifiLock wifiLock; android.net.wifi.WifiManager.MulticastLock netLock; TextView netTv; TextView raceTv, raceRes; boolean raceWas, raceDismissed; final float[] raceOut = new float[32]; String[] netNames = new String[LanPlay.MAX];
    final float[] netPose = new float[6];
    void toast(String s) { android.widget.Toast.makeText(this, s, android.widget.Toast.LENGTH_SHORT).show(); }
    // ---- voice chat (squad voice like PUBG / Free Fire): mic button + speaker button, in the room and while driving ----
    VoiceChat voice;
    void voiceInit() { if (lan != null && voice == null) { voice = new VoiceChat(lan); lan.voiceSink = voice; } }
    void toggleMic() {
        if (lan == null) return; if (!lan.inRoom()) { toast("Invite a friend first"); return; }
        voiceInit();
        if (voice.micOn) { voice.setMic(false); return; }
        if (android.os.Build.VERSION.SDK_INT >= 23 && checkSelfPermission(android.Manifest.permission.RECORD_AUDIO) != android.content.pm.PackageManager.PERMISSION_GRANTED) { requestPermissions(new String[]{android.Manifest.permission.RECORD_AUDIO}, 7701); return; }
        if (!voice.setMic(true)) toast(voice.error != null ? voice.error : "Microphone not available");
    }
    void toggleSpk() { if (lan == null) return; voiceInit(); voice.spkOn = !voice.spkOn; toast(voice.spkOn ? "Friends' voice on" : "Friends' voice muted"); }
    @Override public void onRequestPermissionsResult(int rc, String[] perms, int[] res) {
        super.onRequestPermissionsResult(rc, perms, res);
        if (rc == 7701) { if (res.length > 0 && res[0] == android.content.pm.PackageManager.PERMISSION_GRANTED) toggleMic(); else toast("Allow the microphone to talk with your friends"); }
    }
    /** refresh the look of the room buttons only when the state changed */
    void voiceBtns(RoomBtn mic, RoomBtn spk) {
        final boolean mo = voice != null && voice.micOn, so = voice == null || voice.spkOn;
        final int mk = mo ? 1 : 0, sk = so ? 1 : 0;
        if (!Integer.valueOf(mk).equals(mic.getTag())) { mic.setTag(mk); if (mo) mic.styleGreen(); else mic.styleMuted(); }
        if (!Integer.valueOf(sk).equals(spk.getTag())) { spk.setTag(sk); spk.label.setText(so ? "\uD83D\uDD0A" : "\uD83D\uDD07"); if (so) spk.styleChip(); else spk.styleMuted(); }
    }
    TextView hudVoiceBtn(String emoji) {
        TextView t = new TextView(this); t.setText(emoji); t.setTextSize(20); t.setGravity(Gravity.CENTER); t.setIncludeFontPadding(false); t.setClickable(true);
        GradientDrawable g = new GradientDrawable(); g.setShape(GradientDrawable.OVAL); g.setColor(0x99000000); t.setBackground(g); return t;
    }
    void hudVoice(TextView mic, TextView spk) {
        final boolean mo = voice != null && voice.micOn, so = voice == null || voice.spkOn, talk = voice != null && voice.selfSpeaking();
        final int mk = mo ? (talk ? 2 : 1) : 0, sk = so ? 1 : 0;
        if (!Integer.valueOf(mk).equals(mic.getTag())) { mic.setTag(mk); ((GradientDrawable) mic.getBackground()).setColor(mk == 2 ? 0xDD22C55E : mk == 1 ? 0xCC15803D : 0x99000000); mic.setAlpha(mo ? 1f : 0.65f); }
        if (!Integer.valueOf(sk).equals(spk.getTag())) { spk.setTag(sk); spk.setText(so ? "\uD83D\uDD0A" : "\uD83D\uDD07"); ((GradientDrawable) spk.getBackground()).setColor(so ? 0x99000000 : 0xCCB91C1C); spk.setAlpha(so ? 1f : 0.85f); }
    }
    String playerName() { String n = sp.getString("player_name", ""); return n.length() == 0 || n.equals("Player") ? android.os.Build.MODEL : n; }
    View roomLayer; android.app.Dialog inviteBox; boolean watching;
    // ---- player name: asked on the first start, changed from the profile page, at most LanPlay.NAME_MAX characters ----
    TextView chipName, profName, profInitial; android.app.Dialog nameBox;
    void askName(final boolean first) {
        if (isFinishing() || (nameBox != null && nameBox.isShowing())) return;
        final float dn = getResources().getDisplayMetrics().density * Math.min(1.2f, lobbyScale);
        final int MUTED = 0xFF8E97A8, RED = 0xFFFF6B6B;
        final android.app.Dialog d = new android.app.Dialog(this, android.R.style.Theme_Translucent_NoTitleBar); nameBox = d;
        FrameLayout shade = new FrameLayout(this); shade.setBackgroundColor(0xB306080D);
        LinearLayout card = new LinearLayout(this); card.setOrientation(LinearLayout.VERTICAL); card.setPadding((int) (22 * dn), (int) (14 * dn), (int) (22 * dn), (int) (14 * dn));
        GradientDrawable bg = lobbyPanel(dn, 0xFF222835, 0xFF131720, 20); bg.setStroke(Math.max(1, (int) dn), 0x33FFFFFF); card.setBackground(bg);
        TextView kicker = lobbyText("DRIVER PROFILE", 10, 0xFF5A9BFF, true); kicker.setLetterSpacing(0.18f); card.addView(kicker);
        card.addView(lobbyText(first ? "Choose your name" : "Change your name", 20, Color.WHITE, true));
        card.addView(lobbyText("Other players will see this name + emoji", 11.5f, MUTED, false));
        final android.widget.EditText in = new android.widget.EditText(this); in.setSingleLine(true); in.setHint("Enter your name (emoji allowed)");
        in.setTextColor(Color.WHITE); in.setHintTextColor(0xFF667085); in.setTextSize(16); in.setPadding((int) (14 * dn), 0, (int) (14 * dn), 0);
        final GradientDrawable box = lobbyPanel(dn, 0xFF0E1118, 0xFF0E1118, 12); in.setBackground(box);
        in.setImeOptions(android.view.inputmethod.EditorInfo.IME_FLAG_NO_EXTRACT_UI | android.view.inputmethod.EditorInfo.IME_ACTION_DONE);
        LinearLayout.LayoutParams ip = new LinearLayout.LayoutParams(-1, (int) (44 * dn)); ip.topMargin = (int) (10 * dn); card.addView(in, ip);
        {   // emoji quick picks: tap to add one to the name (any emoji from the keyboard works too)
            android.widget.HorizontalScrollView hs = new android.widget.HorizontalScrollView(this); hs.setHorizontalScrollBarEnabled(false);
            LinearLayout er = new LinearLayout(this); er.setOrientation(LinearLayout.HORIZONTAL);
            final String[] emo = {"\uD83D\uDE0E", "\uD83D\uDD25", "\uD83C\uDFC1", "\uD83D\uDCA8", "\u26A1", "\uD83E\uDD81", "\uD83D\uDC2F", "\uD83D\uDC3A", "\uD83D\uDC51", "\uD83D\uDC80", "\uD83D\uDE80", "\uD83D\uDE08", "\uD83E\uDD29", "\uD83E\uDD76", "\uD83D\uDC09", "\uD83C\uDFAF"};
            for (final String e : emo) {
                TextView b = lobbyText(e, 20, Color.WHITE, false); b.setGravity(Gravity.CENTER); b.setShadowLayer(0, 0, 0, 0);
                LinearLayout.LayoutParams bp2 = new LinearLayout.LayoutParams((int) (40 * dn), (int) (38 * dn)); er.addView(b, bp2);
                b.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { int at = Math.max(0, in.getSelectionStart()); in.getText().insert(at, e); } });
            }
            hs.addView(er); LinearLayout.LayoutParams hp = new LinearLayout.LayoutParams(-1, -2); hp.topMargin = (int) (6 * dn); card.addView(hs, hp);
        }
        LinearLayout info = new LinearLayout(this);
        final TextView err = lobbyText("", 11, RED, false), count = lobbyText("", 11, MUTED, true); count.setGravity(Gravity.END);
        info.addView(err, new LinearLayout.LayoutParams(0, -2, 1f)); info.addView(count);
        LinearLayout.LayoutParams fp = new LinearLayout.LayoutParams(-1, -2); fp.topMargin = (int) (4 * dn); card.addView(info, fp);
        LinearLayout btns = new LinearLayout(this); btns.setGravity(Gravity.END);
        if (!first) {
            TextView cancel = lobbyText("CANCEL", 12.5f, 0xFFD6D8DE, true); cancel.setGravity(Gravity.CENTER); cancel.setBackground(lobbyPanel(dn, 0x1FFFFFFF, 0x1FFFFFFF, 12));
            LinearLayout.LayoutParams cp = new LinearLayout.LayoutParams(0, (int) (40 * dn), 1f); cp.rightMargin = (int) (10 * dn); btns.addView(cancel, cp);
            cancel.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { d.dismiss(); } });
        }
        final TextView save = lobbyText("SAVE", 12.5f, Color.WHITE, true); save.setGravity(Gravity.CENTER); save.setBackground(lobbyPanel(dn, 0xFF4A8BFF, 0xFF2B5FD6, 12));
        btns.addView(save, new LinearLayout.LayoutParams(0, (int) (40 * dn), 1f));
        LinearLayout.LayoutParams bp = new LinearLayout.LayoutParams(-1, -2); bp.topMargin = (int) (8 * dn); card.addView(btns, bp);
        final Runnable check = new Runnable() { public void run() {
            int len = LanPlay.nameLen(cleanName(in.getText().toString())); boolean over = len > LanPlay.NAME_MAX, ok = len > 0 && !over;
            count.setText(len + " / " + LanPlay.NAME_MAX); count.setTextColor(over ? RED : MUTED);
            err.setText(over ? "Maximum " + LanPlay.NAME_MAX + " characters allowed" : "");
            box.setStroke(Math.max(1, (int) (1.5f * dn)), over ? RED : 0xFF3A7BFF);
            save.setEnabled(ok); save.setAlpha(ok ? 1f : 0.4f);
        } };
        in.addTextChangedListener(new android.text.TextWatcher() {
            public void beforeTextChanged(CharSequence c, int a, int b, int n) { }
            public void onTextChanged(CharSequence c, int a, int b, int n) { }
            public void afterTextChanged(android.text.Editable e) { check.run(); } });
        if (!first) { in.setText(sp.getString("player_name", "")); in.setSelection(in.getText().length()); }
        check.run();
        save.setOnClickListener(new View.OnClickListener() { public void onClick(View v) {
            String n = cleanName(in.getText().toString());
            if (n.length() == 0 || LanPlay.nameLen(n) > LanPlay.NAME_MAX) return;
            sp.edit().putString("player_name", n).apply();
            if (lan != null) lan.setName(n);
            if (chipName != null) chipName.setText(n);
            if (profName != null) profName.setText(n);
            if (profInitial != null) profInitial.setText(LanPlay.initial(n));
            d.dismiss();
        } });
        int w = (int) Math.min(getResources().getDisplayMetrics().widthPixels * 0.92f, 420 * dn);
        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(w, -2, Gravity.TOP | Gravity.CENTER_HORIZONTAL); lp.topMargin = (int) (12 * dn); shade.addView(card, lp);   // near the top, clear of the keyboard
        d.setContentView(shade); d.setCancelable(!first);
        d.getWindow().setLayout(-1, -1);
        d.getWindow().addFlags(android.view.WindowManager.LayoutParams.FLAG_FULLSCREEN);
        d.show(); popIn(shade);
    }
    static String cleanName(String s) { return s.replaceAll("[|,\\n\\r]", " ").trim(); }
    void goOnline() {
        if (lan != null) return;
        try {
            if (netLock == null) { netLock = ((android.net.wifi.WifiManager) getApplicationContext().getSystemService(Context.WIFI_SERVICE)).createMulticastLock("hd_lan"); netLock.setReferenceCounted(false); }
            netLock.acquire();   // some phones drop broadcast packets without it
            try { if (wifiLock == null) { wifiLock = ((android.net.wifi.WifiManager) getApplicationContext().getSystemService(Context.WIFI_SERVICE)).createWifiLock(android.os.Build.VERSION.SDK_INT >= 29 ? 4 : 3, "hd_lan_fast"); wifiLock.setReferenceCounted(false); } wifiLock.acquire(); } catch (Throwable t) { }   // Wi-Fi low-latency mode (no power-save sleeping between packets)
            ensureAvatarLoaded(); lan = LanPlay.open(playerName(), sp.getInt("car_color", 0xE8E9EC)); lan.setAvatar(myAvatarJpg); voiceInit();
            lan.poseSource = new LanPlay.PoseSource() { public void get(float[] o) { nNetPose(o); } };   // the network thread reads my car right when it sends
            bindLanNet();
        } catch (Throwable t) { android.util.Log.w("HD_LAN", "network start failed", t); final String why = String.valueOf(t.getMessage()); runOnUiThread(new Runnable() { public void run() { toast("Could not start local play: " + why); } }); }
    }
    // v-new: Android sends a socket's packets over the DEFAULT network (often mobile data when the Wi-Fi / hotspot has no internet), so the local Wi-Fi packets never reached the friend.
    // Fix: bind the game's socket to the Wi-Fi (or Ethernet) network itself, now and whenever a Wi-Fi network appears. The phone that IS the hotspot has no such network: it keeps working as before.
    android.net.ConnectivityManager.NetworkCallback netCb;
    void bindSock(final android.net.Network n) {   // off the UI thread (it used to freeze the lobby while the receive thread held the socket), through the file descriptor
        final LanPlay l = lan; if (l == null) return;
        new Thread(new Runnable() { public void run() {
            try {
                if (android.os.Build.VERSION.SDK_INT >= 26) { android.os.ParcelFileDescriptor pfd = android.os.ParcelFileDescriptor.fromDatagramSocket(l.socket()); try { n.bindSocket(pfd.getFileDescriptor()); } finally { pfd.close(); } }
                else n.bindSocket(l.socket());
            } catch (Throwable t) { android.util.Log.w("HD_LAN", "bind socket", t); }
        } }, "lan-bind").start();
    }
    void lanHints() {   // read the Wi-Fi / hotspot addresses from Android itself and give them to the LAN code
        try {
            final android.net.ConnectivityManager cm = (android.net.ConnectivityManager) getSystemService(Context.CONNECTIVITY_SERVICE);
            java.util.ArrayList<String> l = new java.util.ArrayList<>();
            for (android.net.Network n : cm.getAllNetworks()) {
                android.net.NetworkCapabilities c = cm.getNetworkCapabilities(n);
                if (c == null || c.hasTransport(android.net.NetworkCapabilities.TRANSPORT_CELLULAR) || c.hasTransport(android.net.NetworkCapabilities.TRANSPORT_VPN)) continue;
                android.net.LinkProperties lp = cm.getLinkProperties(n); if (lp == null) continue;
                for (android.net.LinkAddress la : lp.getLinkAddresses()) if (la.getAddress() instanceof java.net.Inet4Address) l.add(la.getAddress().getHostAddress() + "/" + la.getPrefixLength());
            }
            try { android.net.DhcpInfo di = ((android.net.wifi.WifiManager) getApplicationContext().getSystemService(Context.WIFI_SERVICE)).getDhcpInfo();
                if (di != null && di.ipAddress != 0) { int ip = di.ipAddress; l.add((ip & 255) + "." + ((ip >> 8) & 255) + "." + ((ip >> 16) & 255) + "." + ((ip >> 24) & 255) + "/24"); } } catch (Throwable t) { }
            if (lan != null) lan.hints = l;
        } catch (Throwable t) { android.util.Log.w("HD_LAN", "lanHints", t); }
    }
    void bindLanNet() {
        lanHints();
        try {
            final android.net.ConnectivityManager cm = (android.net.ConnectivityManager) getSystemService(Context.CONNECTIVITY_SERVICE);
            for (android.net.Network n : cm.getAllNetworks()) {
                android.net.NetworkCapabilities c = cm.getNetworkCapabilities(n);
                if (c != null && (c.hasTransport(android.net.NetworkCapabilities.TRANSPORT_WIFI) || c.hasTransport(android.net.NetworkCapabilities.TRANSPORT_ETHERNET))) { if (lan != null) bindSock(n); break; }
            }
            if (netCb == null) {
                netCb = new android.net.ConnectivityManager.NetworkCallback() {
                    @Override public void onLinkPropertiesChanged(android.net.Network n, android.net.LinkProperties lp) { lanHints(); }
                    @Override public void onAvailable(android.net.Network n) { lanHints(); try { if (lan != null) bindSock(n); } catch (Throwable t) { android.util.Log.w("HD_LAN", "bind socket", t); } }
                };
                cm.registerNetworkCallback(new android.net.NetworkRequest.Builder().addTransportType(android.net.NetworkCapabilities.TRANSPORT_WIFI).addTransportType(android.net.NetworkCapabilities.TRANSPORT_ETHERNET).build(), netCb);
            }
        } catch (Throwable t) { android.util.Log.w("HD_LAN", "bindLanNet", t); }
    }
    void goOffline() { if (voice != null) { voice.release(); voice = null; } try { if (netCb != null) { ((android.net.ConnectivityManager) getSystemService(Context.CONNECTIVITY_SERVICE)).unregisterNetworkCallback(netCb); netCb = null; } } catch (Throwable t) { } if (lan != null) { lan.close(); lan = null; } if (netLock != null && netLock.isHeld()) netLock.release(); if (wifiLock != null && wifiLock.isHeld()) wifiLock.release(); }
    // modern game-invite card: slides in from the top, avatar with pulsing ring, big Join button
    android.app.Dialog showInviteCard(final FrameLayout g, final LanPlay p, final LanPlay.Invite in) {
        final float dn = getResources().getDisplayMetrics().density * lobbyScale;
        final int MUTED = 0xFF8D96A6, GREEN = 0xFF4ADE80;
        final android.app.Dialog dlg = new android.app.Dialog(this, android.R.style.Theme_Translucent_NoTitleBar);
        dlg.setCancelable(false); dlg.setCanceledOnTouchOutside(false);
        final FrameLayout root = new FrameLayout(this);
        final FrameLayout card = new FrameLayout(this);
        GradientDrawable cb = lobbyPanel(dn, 0xF51D222D, 0xF5141820, 20); cb.setStroke(Math.max(1, (int) dn), 0x33FFFFFF); card.setBackground(cb); card.setClickable(true); card.setElevation(16 * dn);
        // accent bar on top
        View accent = new View(this); GradientDrawable ab = new GradientDrawable(GradientDrawable.Orientation.LEFT_RIGHT, new int[]{0xFF4A8BFF, 0xFF35B874}); ab.setCornerRadii(new float[]{20 * dn, 20 * dn, 20 * dn, 20 * dn, 0, 0, 0, 0}); accent.setBackground(ab);
        FrameLayout.LayoutParams alp = new FrameLayout.LayoutParams(-1, (int) (4 * dn)); card.addView(accent, alp);
        // avatar + pulsing ring
        final View ring = new View(this); ring.setBackground(roomOval(dn, 0, 0, 0xFF4A8BFF, 2f, false));
        FrameLayout.LayoutParams rlp = new FrameLayout.LayoutParams((int) (60 * dn), (int) (60 * dn)); rlp.leftMargin = (int) (18 * dn); rlp.topMargin = (int) (24 * dn); card.addView(ring, rlp);
        Bitmap pb = peerAvatar(in.id); View av;
        if (pb != null) av = circleImg(pb);
        else { TextView ini = lobbyText(LanPlay.initial(in.name), 22, Color.WHITE, true); ini.setGravity(Gravity.CENTER); ini.setShadowLayer(0, 0, 0, 0); ini.setBackground(roomOval(dn, 0xFF4A5775, 0xFF2E3650, 0x44FFFFFF, 1.5f, false)); av = ini; }
        FrameLayout.LayoutParams vlp = new FrameLayout.LayoutParams((int) (52 * dn), (int) (52 * dn)); vlp.leftMargin = (int) (22 * dn); vlp.topMargin = (int) (28 * dn); card.addView(av, vlp);
        final android.animation.ObjectAnimator ps = android.animation.ObjectAnimator.ofFloat(ring, View.SCALE_X, 1f, 1.18f); ps.setRepeatCount(android.animation.ValueAnimator.INFINITE); ps.setRepeatMode(android.animation.ValueAnimator.REVERSE); ps.setDuration(900);
        final android.animation.ObjectAnimator ps2 = android.animation.ObjectAnimator.ofFloat(ring, View.SCALE_Y, 1f, 1.18f); ps2.setRepeatCount(android.animation.ValueAnimator.INFINITE); ps2.setRepeatMode(android.animation.ValueAnimator.REVERSE); ps2.setDuration(900);
        final android.animation.ObjectAnimator pa = android.animation.ObjectAnimator.ofFloat(ring, View.ALPHA, 1f, 0.15f); pa.setRepeatCount(android.animation.ValueAnimator.INFINITE); pa.setRepeatMode(android.animation.ValueAnimator.REVERSE); pa.setDuration(900);
        ps.start(); ps2.start(); pa.start();
        dlg.setOnDismissListener(new android.content.DialogInterface.OnDismissListener() { public void onDismiss(android.content.DialogInterface d) { ps.cancel(); ps2.cancel(); pa.cancel(); } });
        // texts
        LinearLayout col = new LinearLayout(this); col.setOrientation(LinearLayout.VERTICAL);
        TextView tag = lobbyText("GAME INVITE", 10, 0xFF6FA0FF, true); tag.setShadowLayer(0, 0, 0, 0); tag.setLetterSpacing(0.18f); col.addView(tag);
        TextView nm = lobbyText(in.name, 17, Color.WHITE, true); nm.setShadowLayer(0, 0, 0, 0); nm.setSingleLine(true); nm.setEllipsize(android.text.TextUtils.TruncateAt.END); col.addView(nm);
        TextView sub = lobbyText("invited you to race together", 11, MUTED, false); sub.setShadowLayer(0, 0, 0, 0); col.addView(sub);
        FrameLayout.LayoutParams clp = new FrameLayout.LayoutParams(-1, -2); clp.leftMargin = (int) (90 * dn); clp.rightMargin = (int) (16 * dn); clp.topMargin = (int) (22 * dn); card.addView(col, clp);
        // buttons
        RoomBtn decline = new RoomBtn(dn, 12, R.drawable.ic_room_close, 14, "DECLINE", 12); decline.styleChip();
        RoomBtn join = new RoomBtn(dn, 12, R.drawable.ic_room_check, 16, "JOIN", 13); join.styleGreen();
        FrameLayout.LayoutParams dlp = new FrameLayout.LayoutParams((int) (118 * dn), (int) (38 * dn)); dlp.leftMargin = (int) (18 * dn); dlp.topMargin = (int) (96 * dn); card.addView(decline, dlp);
        FrameLayout.LayoutParams jlp = new FrameLayout.LayoutParams((int) (150 * dn), (int) (38 * dn)); jlp.leftMargin = (int) (146 * dn); jlp.topMargin = (int) (96 * dn); card.addView(join, jlp);
        decline.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { inviteBox = null; dlg.dismiss(); p.decline(in); } });
        join.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { inviteBox = null; dlg.dismiss(); if (garageView == g && !gameStarted) { p.accept(in); lobbyRoom(g, getResources().getDisplayMetrics().density * lobbyScale); } } });
        FrameLayout.LayoutParams cardLp = new FrameLayout.LayoutParams((int) (314 * dn), (int) (148 * dn), Gravity.TOP | Gravity.CENTER_HORIZONTAL); cardLp.topMargin = (int) (18 * dn);
        root.addView(card, cardLp);
        dlg.setContentView(root, new android.view.ViewGroup.LayoutParams(-1, -1));
        android.view.Window w = dlg.getWindow();
        if (w != null) {
            w.setBackgroundDrawable(new android.graphics.drawable.ColorDrawable(0x66000000)); w.setLayout(-1, -1);
            w.setFlags(android.view.WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE, android.view.WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE);
            w.getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
        }
        card.setTranslationY(-170 * dn); card.setAlpha(0f);
        dlg.show();
        if (w != null) w.clearFlags(android.view.WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE);
        card.animate().translationY(0).alpha(1f).setDuration(280).setInterpolator(new android.view.animation.DecelerateInterpolator(1.6f)).start();
        return dlg;
    }
    void inviteFriend(LanPlay.Near q) {
        if (lan == null) return;
        if (lan.players().size() >= LanPlay.MAX) { toast("Room full (6/6)"); return; }
        lan.invite(q.id, sp.getInt("map_idx", 0)); toast("Invitation sent to " + q.name);
    }
    // runs while the lobby is open: I am visible to others, invitations pop up here, and the game starts when the host presses Start
    static final boolean PRELOAD_IN_ROOM = true;   // false = build the world only after PLAY (old behaviour)
    boolean preloading;
    void watchLobby() {
        goOnline();
        if (sp.getString("player_name", "").length() == 0) askName(true);   // first start: a name is required
        if (watching) return; watching = true;
        loadH.post(new Runnable() { public void run() {
            final FrameLayout g = (FrameLayout) garageView;
            if (g == null || gameStarted) { watching = false; return; }
            final LanPlay p = lan;
            if (p != null) {
                p.color = sp.getInt("car_color", 0xE8E9EC);
                if (p.error != null) { toast(p.error); p.error = null; }
                final LanPlay.Invite in = p.pendingInvite();
                if (in != null && inviteBox == null && !isFinishing()) {
                    inviteBox = showInviteCard(g, p, in);
                } else if (in == null && inviteBox != null) { inviteBox.dismiss(); inviteBox = null; }
                if (PRELOAD_IN_ROOM && p.inRoom() && !preloading && gl != null && nLoadProgress() >= 26 && nLoadProgress() < 100) { preloading = true; final int pm = p.hosting ? sp.getInt("map_idx", 0) : p.map; final android.content.res.AssetManager amg = getAssets();
                    gl.queueEvent(new Runnable() { public void run() { nRally(sp.getBoolean("road_rally", false)); nDense(sp.getBoolean("road_dense", false)); nShore(sp.getBoolean("nat_shore", false)); nSnowIsle(sp.getBoolean("isle_snow", true)); nSkip(skipMask); nPreMap(pm); nInit(amg); } }); }   // build the world NOW, while the friends chat in the room: PLAY then starts at once
                if (p.started && p.inRoom()) { watching = false; sp.edit().putInt("map_idx", p.map).apply(); if (roomLayer != null) g.removeView(roomLayer); startGame(rootView); return; }
            }
            loadH.postDelayed(this, 400);
        } });
    }
    // while driving: send my car, receive the friends' cars, show who is where (tap the list = jump to the next friend)
    TextView pingTv;
    void startNetHud(FrameLayout outer) {
        netTv = new TextView(this); netTv.setTextColor(Color.WHITE); netTv.setTextSize(12); netTv.setShadowLayer(4, 0, 1, 0xFF000000); netTv.setBackgroundColor(0x66000000); netTv.setPadding((int) dp(10), (int) dp(5), (int) dp(10), (int) dp(5));
        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(-2, -2, Gravity.TOP | Gravity.CENTER_HORIZONTAL); lp.topMargin = (int) dp(56); outer.addView(netTv, lp);
        raceTv = new TextView(this); raceTv.setTextColor(Color.WHITE); raceTv.setTextSize(20); raceTv.setTypeface(null, android.graphics.Typeface.BOLD); raceTv.setShadowLayer(6, 0, 1, 0xFF000000); raceTv.setBackgroundColor(0x88000000); raceTv.setPadding((int) dp(12), (int) dp(6), (int) dp(12), (int) dp(6)); raceTv.setVisibility(View.GONE);
        FrameLayout.LayoutParams rlp = new FrameLayout.LayoutParams(-2, -2, Gravity.TOP | Gravity.START); rlp.topMargin = (int) dp(56); rlp.leftMargin = (int) dp(12); outer.addView(raceTv, rlp);
        raceRes = new TextView(this); raceRes.setTextColor(Color.WHITE); raceRes.setTextSize(18); raceRes.setShadowLayer(4, 0, 1, 0xFF000000); raceRes.setBackgroundColor(0xDD10131A); raceRes.setPadding((int) dp(22), (int) dp(16), (int) dp(22), (int) dp(16)); raceRes.setVisibility(View.GONE);
        raceRes.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { raceDismissed = true; v.setVisibility(View.GONE); } });
        outer.addView(raceRes, new FrameLayout.LayoutParams(-2, -2, Gravity.CENTER));
        pingTv = new TextView(this); pingTv.setTextSize(14); pingTv.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD)); pingTv.setShadowLayer(4, 0, 0, 0xFF000000); pingTv.setTextColor(0xFFFFFFFF); pingTv.setText("Ping ...");
        pingTv.setPadding((int) dp(8), (int) dp(3), (int) dp(8), (int) dp(3)); pingTv.setBackgroundColor(0x66000000);
        FrameLayout.LayoutParams plp2 = new FrameLayout.LayoutParams(-2, -2, Gravity.TOP | Gravity.END); plp2.topMargin = (int) dp(8); plp2.rightMargin = (int) dp(150); outer.addView(pingTv, plp2);   // always visible while playing with friends: green < 30 ms, yellow < 60, red above
        // ---- voice buttons on the left edge: microphone (green = open, bright = you are talking) and speaker (red = friends muted) ----
        final TextView micHud = hudVoiceBtn("\uD83C\uDFA4"), spkHud = hudVoiceBtn("\uD83D\uDD0A");
        FrameLayout.LayoutParams mlp = new FrameLayout.LayoutParams((int) dp(44), (int) dp(44), Gravity.START | Gravity.CENTER_VERTICAL); mlp.leftMargin = (int) dp(10); mlp.bottomMargin = (int) dp(56); outer.addView(micHud, mlp);
        FrameLayout.LayoutParams slp = new FrameLayout.LayoutParams((int) dp(44), (int) dp(44), Gravity.START | Gravity.CENTER_VERTICAL); slp.leftMargin = (int) dp(10); slp.topMargin = (int) dp(6); outer.addView(spkHud, slp);
        micHud.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { toggleMic(); } });
        spkHud.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { toggleSpk(); } });
        // ---- name tags: one small label above every friend's car, moved every screen frame ----
        final FrameLayout outerF = outer; final String[] slotName = new String[LanPlay.MAX]; netNames = slotName;
        final TextView[] tags = new TextView[LanPlay.MAX - 1]; final float[] scr = new float[(LanPlay.MAX - 1) * 4];
        for (int i = 0; i < tags.length; i++) {
            TextView t = new TextView(this); t.setTextColor(Color.WHITE); t.setTextSize(12); t.setTypeface(Typeface.create("sans-serif-medium", Typeface.NORMAL)); t.setSingleLine(true); t.setIncludeFontPadding(false);
            t.setPadding((int) dp(9), (int) dp(4), (int) dp(9), (int) dp(4)); GradientDrawable tb = new GradientDrawable(); tb.setColor(0x99000000); tb.setCornerRadius(dp(10)); t.setBackground(tb);
            t.setVisibility(View.GONE); t.setClickable(false); outer.addView(t, new FrameLayout.LayoutParams(-2, -2)); tags[i] = t;
        }
        final Runnable tagLoop = new Runnable() { public void run() {
            if (lan == null || !outerF.isAttachedToWindow()) { for (TextView t : tags) t.setVisibility(View.GONE); return; }
            nPeerScreen(scr); hudVoice(micHud, spkHud); int W = outerF.getWidth(), H = outerF.getHeight();
            for (int i = 0; i < tags.length; i++) {
                TextView t = tags[i]; int id = (int) scr[i * 4]; float dist = scr[i * 4 + 3];
                if (dist <= 0f || dist > 350f || id < 0 || id >= slotName.length || slotName[id] == null) { if (t.getVisibility() != View.GONE) t.setVisibility(View.GONE); continue; }
                { final String want = (voice != null && voice.speaking(id) ? "\uD83C\uDFA4 " : "") + slotName[id]; if (!want.equals(t.getText().toString())) t.setText(want); }
                t.setX(scr[i * 4 + 1] * W - t.getWidth() / 2f); t.setY((1f - scr[i * 4 + 2]) * H - t.getHeight());
                t.setAlpha(dist < 200f ? 1f : 1f - (dist - 200f) / 150f);   // fades out between 200 m and 350 m
                if (t.getVisibility() != View.VISIBLE) t.setVisibility(View.VISIBLE);
            }
            outerF.postOnAnimation(this); } };
        outer.postOnAnimation(tagLoop);
        netTv.setOnClickListener(new View.OnClickListener() { int next; public void onClick(View v) {
            if (lan == null) return; java.util.List<LanPlay.Player> o = new java.util.ArrayList<>(); for (LanPlay.Player p : lan.players()) if (p.slot != lan.mySlot && p.hasPose) o.add(p);
            if (o.isEmpty()) return; LanPlay.Player p = o.get(next++ % o.size()); float back = 8f + 6f * Math.max(0, lan.mySlot);   // each player lands at an own distance behind the friend
            nTeleport(p.x - (float) Math.sin(p.heading) * back, p.z - (float) Math.cos(p.heading) * back);
        } });
        if (lan != null) lan.peerSink = new LanPlay.PeerSink() { public void set(float[] c, int n) { nPeers(java.util.Arrays.copyOf(c, n * 8)); } };   // friends' cars straight from the network thread
        loadH.post(new Runnable() { int n; public void run() {
            if (lan == null) { nRaceReset(0); raceWas = false; raceTv.setVisibility(View.GONE); raceRes.setVisibility(View.GONE); return; }
            { final boolean st = lan.started && lan.mySlot >= 0; if (st != raceWas) { raceWas = st; raceDismissed = false; nRaceReset(st ? 1 : 0); }   // the host pressed start: a new race (2 loops) begins
              if (st && n % 4 == 0) { nRace(raceOut); raceHud(); } else if (!st && raceTv.getVisibility() == View.VISIBLE) { raceTv.setVisibility(View.GONE); raceRes.setVisibility(View.GONE); } }
            if (lan.error != null) { toast(lan.error); lan.error = null; netTv.setVisibility(View.GONE); if (pingTv != null) pingTv.setVisibility(View.GONE); nPeers(new float[0]); goOffline(); applyAll(); return; }
            nNetPose(netPose); lan.setPose(netPose[0], netPose[1], netPose[2], netPose[3], netPose[4], netPose[5]);
            java.util.List<LanPlay.Player> all = lan.players(); for (LanPlay.Player pp : all) if (pp.slot >= 0 && pp.slot < netNames.length) netNames[pp.slot] = pp.name; float[] cars = new float[(LanPlay.MAX - 1) * 8]; int k = 0; StringBuilder s = new StringBuilder(); final boolean txt = n % 10 == 0;
            for (LanPlay.Player p : all) { if (p.slot == lan.mySlot || !p.hasPose || k >= LanPlay.MAX - 1) continue;
                int o = k++ * 8; cars[o] = p.slot; cars[o + 1] = p.color; cars[o + 2] = p.x; cars[o + 3] = p.y; cars[o + 4] = p.z; cars[o + 5] = p.heading; cars[o + 6] = p.pitch; cars[o + 7] = p.speed;
                if (txt) { if (s.length() > 0) s.append(k == 4 ? "\n" : "    "); s.append(p.name).append("  ").append(Math.round(Math.hypot(p.x - netPose[0], p.z - netPose[2]))).append(" m"); } }
            if (lan.peerSink == null) nPeers(java.util.Arrays.copyOf(cars, k * 8));   // normally the network thread feeds the cars (LanPlay.peerSink)
            if (txt) { final int pg = lan.pingMs(); if (pingTv != null) { pingTv.setText(pg < 0 ? "Ping ..." : "Ping " + pg + " ms"); pingTv.setTextColor(pg < 0 ? 0xFFFFFFFF : pg < 30 ? 0xFFA3E635 : pg < 60 ? 0xFFFACC15 : 0xFFF87171); } final String pt = pg < 0 ? "" : "Ping " + pg + " ms    "; netTv.setText(k == 0 ? pt + "Waiting for friends..." : pt + s.toString() + "   (tap: go to friend)"); }
            n++; loadH.postDelayed(this, 50);
        } });
    }

    // friends race: "LAP 1/2  2nd / 3" while driving, a result board (1st, 2nd, 3rd ...) when I cross the line after 2 loops
    static String ord(int k) { return k == 1 ? "1st" : k == 2 ? "2nd" : k == 3 ? "3rd" : k + "th"; }
    static String raceTime(float t) { int m = (int) (t / 60f); float s = t - m * 60f; return m + ":" + (s < 10 ? "0" : "") + String.format(java.util.Locale.US, "%.1f", s); }
    void raceHud() {
        if (raceOut[0] < 0.5f || raceOut[3] < 1f) { raceTv.setVisibility(View.GONE); raceRes.setVisibility(View.GONE); return; }
        final int n = (int) raceOut[3], pos = (int) raceOut[2], lap = (int) raceOut[1]; final boolean fin = raceOut[4] > 0.5f;
        raceTv.setText(fin ? "FINISHED  " + ord(pos) : "LAP " + lap + "/2    " + ord(pos) + " / " + n); raceTv.setTextColor(fin ? (pos == 1 ? 0xFFFACC15 : 0xFFFFFFFF) : 0xFFFFFFFF); raceTv.setVisibility(View.VISIBLE);
        if (!fin || raceDismissed) { raceRes.setVisibility(View.GONE); return; }
        StringBuilder s = new StringBuilder(raceOut[6] > 0.5f ? "RACE RESULT\n\n" : "RACE RESULT  (others still racing)\n\n");
        for (int k = 0; k < n && k < 6; k++) { int b = 8 + 4 * k; int id = (int) raceOut[b]; boolean f = raceOut[b + 1] > 0.5f; int slot = id < 0 ? lan.mySlot : id; String nm = slot >= 0 && slot < netNames.length && netNames[slot] != null ? netNames[slot] : "Player"; if (id < 0) nm = nm + " (you)";
            s.append(ord(k + 1)).append("   ").append(nm).append("   ").append(f ? raceTime(raceOut[b + 2]) : "lap " + (int) raceOut[b + 3] + "/2").append('\n'); }
        s.append("\n(tap to close)"); raceRes.setText(s.toString()); raceRes.setVisibility(View.VISIBLE);
    }

    // car picker card (lobby > Car): the choice is saved and the showroom car is swapped on the GL thread
    void lobbyCar(final FrameLayout g, final float dn) {
        // v132: modern car picker - big photo of the chosen car, a list with a picture per car, tap = select and apply
        final android.util.DisplayMetrics dm = getResources().getDisplayMetrics();
        final boolean wide = dm.widthPixels > dm.heightPixels;
        final FrameLayout layer = new FrameLayout(this); layer.setBackgroundColor(0xCC06080D); layer.setClickable(true);
        final String[] names = {"Audi R8", "Jaguar XKR GT2", "Nissan GT-R Nismo"};
        final String[] subs = {"AUDI  \u00B7  V10  \u00B7  COUPE", "JAGUAR  \u00B7  GT2  \u00B7  RACE CAR", "NISSAN  \u00B7  NISMO 2022  \u00B7  COUPE"};
        final String[] cams = {"All camera views", "Chase camera views", "Chase camera views"};
        final int[] pics = {R.drawable.car_r8, R.drawable.car_jag, R.drawable.car_gtr};
        final int ACC = 0xFF3A7BFF;
        LinearLayout card = new LinearLayout(this); card.setOrientation(LinearLayout.VERTICAL); card.setClickable(true);
        card.setPadding((int) (22 * dn), (int) (16 * dn), (int) (22 * dn), (int) (16 * dn));
        GradientDrawable cbg = new GradientDrawable(GradientDrawable.Orientation.TOP_BOTTOM, new int[]{0xFF1D222D, 0xFF12151C}); cbg.setCornerRadius(20 * dn); cbg.setStroke(Math.max(1, (int) dn), 0x33FFFFFF); card.setBackground(cbg);
        // header: title + close
        LinearLayout head = new LinearLayout(this); head.setOrientation(LinearLayout.HORIZONTAL); head.setGravity(Gravity.CENTER_VERTICAL);
        LinearLayout tt = new LinearLayout(this); tt.setOrientation(LinearLayout.VERTICAL);
        tt.addView(lobbyText("SELECT YOUR CAR", 19, Color.WHITE, true));
        tt.addView(lobbyText("Tap a car to drive it", 11.5f, 0xFF8E97A8, false));
        head.addView(tt, new LinearLayout.LayoutParams(0, -2, 1f));
        TextView x = lobbyText("\u2715", 16, Color.WHITE, true); x.setGravity(Gravity.CENTER); x.setBackground(lobbyChip(dn));
        head.addView(x, new LinearLayout.LayoutParams((int) (36 * dn), (int) (36 * dn)));
        card.addView(head, new LinearLayout.LayoutParams(-1, -2));
        // body: big preview + list
        LinearLayout body = new LinearLayout(this); body.setOrientation(wide ? LinearLayout.HORIZONTAL : LinearLayout.VERTICAL);
        LinearLayout.LayoutParams bp = new LinearLayout.LayoutParams(-1, -2); bp.topMargin = (int) (12 * dn); card.addView(body, bp);
        FrameLayout stage = new FrameLayout(this);
        GradientDrawable sbg = new GradientDrawable(); sbg.setShape(GradientDrawable.RECTANGLE); sbg.setCornerRadius(16 * dn);
        sbg.setGradientType(GradientDrawable.RADIAL_GRADIENT); sbg.setGradientRadius(300 * dn); sbg.setColors(new int[]{0xFF2E3A52, 0xFF171B25});
        sbg.setStroke(Math.max(1, (int) dn), 0x22FFFFFF); stage.setBackground(sbg);
        final android.widget.ImageView big = new android.widget.ImageView(this); big.setScaleType(android.widget.ImageView.ScaleType.FIT_CENTER);
        big.setPadding((int) (8 * dn), (int) (8 * dn), (int) (8 * dn), (int) (46 * dn));
        stage.addView(big, new FrameLayout.LayoutParams(-1, -1));
        LinearLayout cap = new LinearLayout(this); cap.setOrientation(LinearLayout.VERTICAL); cap.setPadding((int) (14 * dn), 0, (int) (14 * dn), (int) (10 * dn));
        final TextView bigName = lobbyText("", 20, Color.WHITE, true), bigSub = lobbyText("", 10.5f, 0xFF9FB4D8, false), bigCam = lobbyText("", 10.5f, 0xFF8E97A8, false);
        cap.addView(bigName); cap.addView(bigSub); stage.addView(cap, new FrameLayout.LayoutParams(-1, -2, Gravity.BOTTOM | Gravity.START));
        bigCam.setGravity(Gravity.END); bigCam.setPadding(0, 0, (int) (12 * dn), (int) (12 * dn)); stage.addView(bigCam, new FrameLayout.LayoutParams(-2, -2, Gravity.BOTTOM | Gravity.END));
        final int stageH = (int) Math.min(210 * dn, (wide ? dm.heightPixels * 0.50f : dm.heightPixels * 0.28f));
        LinearLayout.LayoutParams sp1 = wide ? new LinearLayout.LayoutParams(0, stageH, 1.15f) : new LinearLayout.LayoutParams(-1, stageH);
        body.addView(stage, sp1);
        final LinearLayout list = new LinearLayout(this); list.setOrientation(LinearLayout.VERTICAL);
        LinearLayout.LayoutParams lp1 = wide ? new LinearLayout.LayoutParams(0, -2, 1f) : new LinearLayout.LayoutParams(-1, -2);
        if (wide) lp1.leftMargin = (int) (14 * dn); else lp1.topMargin = (int) (12 * dn);
        body.addView(list, lp1);
        final View[] rows = new View[3]; final TextView[] rowName = new TextView[3], rowTick = new TextView[3];
        final Runnable mark = new Runnable() { public void run() {
            final int cur = sp.getInt("car_model", 0);
            big.setAlpha(0f); big.setImageResource(pics[cur]); big.animate().alpha(1f).setDuration(240).start();
            bigName.setText(names[cur]); bigSub.setText(subs[cur]); bigCam.setText("\u25CF  " + cams[cur]);
            for (int i = 0; i < 3; i++) {
                GradientDrawable rb = new GradientDrawable(GradientDrawable.Orientation.LEFT_RIGHT, cur == i ? new int[]{0xFF223A6E, 0xFF1A2A4F} : new int[]{0xFF222733, 0xFF1B1F29});
                rb.setCornerRadius(12 * dn); rb.setStroke((int) ((cur == i ? 2f : 1f) * dn), cur == i ? ACC : 0x22FFFFFF); rows[i].setBackground(rb);
                rowTick[i].setVisibility(cur == i ? View.VISIBLE : View.INVISIBLE);
            }
        } };
        for (int i = 0; i < 3; i++) {
            final int idx = i;
            LinearLayout row = new LinearLayout(this); row.setOrientation(LinearLayout.HORIZONTAL); row.setGravity(Gravity.CENTER_VERTICAL);
            row.setPadding((int) (8 * dn), (int) (6 * dn), (int) (12 * dn), (int) (6 * dn)); row.setClickable(true); rows[i] = row;
            android.widget.ImageView th = new android.widget.ImageView(this); th.setImageResource(pics[i]); th.setScaleType(android.widget.ImageView.ScaleType.FIT_CENTER);
            row.addView(th, new LinearLayout.LayoutParams((int) (92 * dn), (int) (48 * dn)));
            LinearLayout tx = new LinearLayout(this); tx.setOrientation(LinearLayout.VERTICAL); tx.setPadding((int) (10 * dn), 0, 0, 0);
            rowName[i] = lobbyText(names[i], 14.5f, Color.WHITE, true); tx.addView(rowName[i]);
            tx.addView(lobbyText(cams[i], 10.5f, 0xFF8E97A8, false));
            row.addView(tx, new LinearLayout.LayoutParams(0, -2, 1f));
            TextView tick = lobbyText("\u2713", 18, ACC, true); rowTick[i] = tick; row.addView(tick);
            LinearLayout.LayoutParams rl = new LinearLayout.LayoutParams(-1, -2); if (i > 0) rl.topMargin = (int) (8 * dn); list.addView(row, rl);
            row.setOnClickListener(new View.OnClickListener() { public void onClick(View v) {
                if (sp.getInt("car_model", 0) == idx) return;
                sp.edit().putInt("car_model", idx).apply(); nCarModel(idx);
                if (idx == 1) { sp.edit().putInt("car_color", 0xC8101A).apply(); nCarColor(0xC8101A); }   // Jaguar: showroom red by default (change it in Colour)
                if (idx == 2) { sp.edit().putInt("car_color", 0xD9D5CF).apply(); nCarColor(0xD9D5CF); }   // GT-R: the pearl white of the HTML model
                if (idx != 0 && nCamGetMode() > 1) { nCamMode(1); pi("cam_mode", 1); }   // cockpit / bonnet / dashboard views exist for the R8 only
                mark.run(); } });
        }
        mark.run();
        TextView ok = lobbyText("DONE", 15, Color.WHITE, true); ok.setGravity(Gravity.CENTER);
        GradientDrawable okb = new GradientDrawable(GradientDrawable.Orientation.LEFT_RIGHT, new int[]{0xFF4A8BFF, 0xFF2B5FD6}); okb.setCornerRadius(14 * dn); ok.setBackground(okb);
        LinearLayout.LayoutParams olp = new LinearLayout.LayoutParams(-1, (int) (42 * dn)); olp.topMargin = (int) (14 * dn); card.addView(ok, olp);
        final int cardW = (int) Math.min(dm.widthPixels * 0.94f, (wide ? 760 : 460) * dn);
        ScrollView sv = new ScrollView(this); sv.setFillViewport(false); sv.setVerticalScrollBarEnabled(false); sv.addView(card, new FrameLayout.LayoutParams(-1, -2));
        layer.addView(sv, new FrameLayout.LayoutParams(cardW, -2, Gravity.CENTER));
        View.OnClickListener close = new View.OnClickListener() { public void onClick(View v) { popOut(g, layer); } };
        x.setOnClickListener(close); ok.setOnClickListener(close); layer.setOnClickListener(close);
        g.addView(layer, new FrameLayout.LayoutParams(-1, -1)); popIn(layer);
    }
    void lobbyInfo(final FrameLayout g, String title, String[] lines) {   // small info card for Garage / Stats / Achievements / Shop
        final float dn = getResources().getDisplayMetrics().density * lobbyScale;
        final FrameLayout layer = new FrameLayout(this); layer.setBackgroundColor(0xAA000000); layer.setClickable(true);
        LinearLayout card = new LinearLayout(this); card.setOrientation(LinearLayout.VERTICAL); card.setPadding((int) (24 * dn), (int) (18 * dn), (int) (24 * dn), (int) (18 * dn));
        card.setBackground(lobbyPanel(dn, 0xF0262A33, 0xF01B1E26, 18));
        card.addView(lobbyText(title.toUpperCase(), 20, Color.WHITE, true));
        for (String l : lines) { TextView t = lobbyText(l, 14, 0xFFD6D8DE, false); LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-2, -2); lp.topMargin = (int) (8 * dn); card.addView(t, lp); }
        TextView ok = lobbyText("CLOSE", 14, Color.WHITE, true); ok.setGravity(Gravity.CENTER); ok.setBackground(lobbyPanel(dn, 0xFF3A7BFF, 0xFF2456C8, 14));
        LinearLayout.LayoutParams olp = new LinearLayout.LayoutParams((int) (130 * dn), (int) (40 * dn)); olp.topMargin = (int) (16 * dn); olp.gravity = Gravity.CENTER_HORIZONTAL; card.addView(ok, olp);
        layer.addView(card, new FrameLayout.LayoutParams((int) (360 * dn), -2, Gravity.CENTER));
        ok.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { popOut(g, layer); } });
        layer.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { popOut(g, layer); } });
        g.addView(layer, new FrameLayout.LayoutParams(-1, -1)); popIn(layer);
    }
    // paint picker card (opened from Garage): the chosen colour is used on the car when the game starts
    // paint studio: a bottom sheet under the car; a tap previews on the car at once, APPLY keeps it, cancel / outside tap restores
    void lobbyPaint(final FrameLayout g, final float dn) {
        final FrameLayout layer = new FrameLayout(this); layer.setBackgroundColor(0x11000000); layer.setClickable(true);
        final int[] cols = {0x101012, 0xE8E9EC, 0xD9D5CF, 0xA7ABB2, 0xC1121F, 0xC8101A, 0xF26A0F, 0xF2C200, 0x1E7B45, 0x1F4FD8, 0x6A2BC4};
        final String[] names = {"Obsidian Black", "Arctic White", "Pearl White", "Liquid Silver", "Racing Red", "Showroom Red", "Sunset Orange", "Solar Yellow", "Emerald Green", "Cobalt Blue", "Royal Purple"};
        final int old = sp.getInt("car_color", 0xE8E9EC); final int[] sel = {old};
        LinearLayout card = new LinearLayout(this); card.setOrientation(LinearLayout.VERTICAL); card.setClickable(true);
        card.setPadding((int) (18 * dn), (int) (12 * dn), (int) (18 * dn), (int) (12 * dn));
        GradientDrawable bg = lobbyPanel(dn, 0xEE1D222D, 0xF212151C, 20); bg.setStroke(Math.max(1, (int) dn), 0x33FFFFFF); card.setBackground(bg);
        LinearLayout head = new LinearLayout(this); head.setGravity(Gravity.CENTER_VERTICAL);
        LinearLayout tt = new LinearLayout(this); tt.setOrientation(LinearLayout.VERTICAL);
        TextView kicker = lobbyText("PAINT STUDIO", 10, 0xFF8E97A8, true); kicker.setLetterSpacing(0.18f); tt.addView(kicker);
        final TextView name = lobbyText("", 18, Color.WHITE, true); tt.addView(name);
        head.addView(tt, new LinearLayout.LayoutParams(0, -2, 1f));
        TextView cancel = lobbyText("CANCEL", 12, 0xFFD6D8DE, true); cancel.setGravity(Gravity.CENTER); cancel.setBackground(lobbyPanel(dn, 0x1FFFFFFF, 0x1FFFFFFF, 12));
        head.addView(cancel, new LinearLayout.LayoutParams((int) (84 * dn), (int) (36 * dn)));
        TextView ok = lobbyText("APPLY", 12, Color.WHITE, true); ok.setGravity(Gravity.CENTER); ok.setBackground(lobbyPanel(dn, 0xFF4A8BFF, 0xFF2B5FD6, 12));
        LinearLayout.LayoutParams op = new LinearLayout.LayoutParams((int) (96 * dn), (int) (36 * dn)); op.leftMargin = (int) (8 * dn); head.addView(ok, op);
        card.addView(head, new LinearLayout.LayoutParams(-1, -2));
        LinearLayout row = new LinearLayout(this);
        final View[] sw = new View[cols.length];
        final Runnable mark = new Runnable() { public void run() {
            name.setText("Custom");
            for (int i = 0; i < cols.length; i++) { boolean on = cols[i] == sel[0]; if (on) name.setText(names[i]);
                sw[i].setSelected(on); sw[i].invalidate(); sw[i].animate().scaleX(on ? 1.08f : 1f).scaleY(on ? 1.08f : 1f).setDuration(140).start(); }
        } };
        for (int i = 0; i < cols.length; i++) {
            final int cc = cols[i];
            View d = new View(this) { final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
                @Override protected void onDraw(Canvas c) {
                    float cx = getWidth() / 2f, cy = getHeight() / 2f, r = Math.min(cx, cy) - 7 * dn;
                    p.setStyle(Paint.Style.FILL); p.setShader(new LinearGradient(cx - r, cy - r, cx + r, cy + r, new int[]{mix(cc, 0xFFFFFF, 0.45f), 0xFF000000 | cc, mix(cc, 0x000000, 0.45f)}, null, Shader.TileMode.CLAMP));
                    c.drawCircle(cx, cy, r, p); p.setShader(null);
                    p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(dn); p.setColor(0x55FFFFFF); c.drawCircle(cx, cy, r, p);
                    if (isSelected()) { p.setStrokeWidth(2.5f * dn); p.setColor(0xFF5A9BFF); c.drawCircle(cx, cy, r + 4.5f * dn, p);
                        boolean light = Color.red(cc) * 3 + Color.green(cc) * 6 + Color.blue(cc) > 1500;
                        p.setStrokeWidth(2.5f * dn); p.setStrokeCap(Paint.Cap.ROUND); p.setColor(light ? 0xFF111111 : Color.WHITE);
                        c.drawLine(cx - r * 0.36f, cy, cx - r * 0.08f, cy + r * 0.28f, p); c.drawLine(cx - r * 0.08f, cy + r * 0.28f, cx + r * 0.40f, cy - r * 0.26f, p); }
                }
                int mix(int a, int b, float t) { return Color.rgb((int) (Color.red(a) * (1 - t) + Color.red(b) * t), (int) (Color.green(a) * (1 - t) + Color.green(b) * t), (int) (Color.blue(a) * (1 - t) + Color.blue(b) * t)); }
            };
            sw[i] = d; d.setContentDescription(names[i]); row.addView(d, new LinearLayout.LayoutParams((int) (54 * dn), (int) (54 * dn)));
            d.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { sel[0] = cc; nCarColor(cc); mark.run(); } });
        }
        android.widget.HorizontalScrollView hs = new android.widget.HorizontalScrollView(this); hs.setHorizontalScrollBarEnabled(false); hs.addView(row);
        LinearLayout.LayoutParams hp = new LinearLayout.LayoutParams(-2, -2); hp.topMargin = (int) (8 * dn); hp.gravity = Gravity.CENTER_HORIZONTAL; card.addView(hs, hp);
        mark.run();
        int cardW = (int) Math.min(getResources().getDisplayMetrics().widthPixels * 0.94f, 630 * dn);
        FrameLayout.LayoutParams low = new FrameLayout.LayoutParams(cardW, -2, Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL); low.bottomMargin = (int) (8 * dn); layer.addView(card, low);
        View.OnClickListener revert = new View.OnClickListener() { public void onClick(View v) { nCarColor(old); popOut(g, layer); } };
        cancel.setOnClickListener(revert); layer.setOnClickListener(revert);
        ok.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { sp.edit().putInt("car_color", sel[0]).apply(); popOut(g, layer); } });
        g.addView(layer, new FrameLayout.LayoutParams(-1, -1)); popIn(layer);
    }

    // rear wing picker: the change shows on the car at once
    void lobbyWing(final FrameLayout g, final float dn) {
        final FrameLayout layer = new FrameLayout(this); layer.setBackgroundColor(0x22000000); layer.setClickable(true);
        LinearLayout card = new LinearLayout(this); card.setOrientation(LinearLayout.VERTICAL); card.setPadding((int) (18 * dn), (int) (14 * dn), (int) (18 * dn), (int) (14 * dn));
        card.setBackground(lobbyPanel(dn, 0xF0181C25, 0xF0181C25, 12));
        card.addView(lobbyText("REAR WING", 16, Color.WHITE, true));
        final String[] names = {"Standard", "Carbon", "Body colour", "No wing"};
        LinearLayout row = new LinearLayout(this); final TextView[] opts = new TextView[4];
        final Runnable mark = new Runnable() { public void run() {
            int cur = sp.getInt("car_wing", 0);
            for (int i = 0; i < 4; i++) { GradientDrawable d = lobbyPanel(dn, cur == i ? 0xFF2456C8 : 0xFF2A303C, cur == i ? 0xFF2456C8 : 0xFF2A303C, 8); opts[i].setBackground(d); }
        } };
        for (int i = 0; i < 4; i++) {
            final int idx = i; TextView t = lobbyText(names[i], 12, Color.WHITE, true); t.setGravity(Gravity.CENTER); opts[i] = t;
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams((int) (92 * dn), (int) (36 * dn)); if (i > 0) lp.leftMargin = (int) (8 * dn); row.addView(t, lp);
            t.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { sp.edit().putInt("car_wing", idx).apply(); nWing(idx); mark.run(); } });
        }
        mark.run();
        LinearLayout.LayoutParams rl = new LinearLayout.LayoutParams(-2, -2); rl.topMargin = (int) (10 * dn); card.addView(row, rl);
        FrameLayout.LayoutParams low = new FrameLayout.LayoutParams(-2, -2, Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL); low.bottomMargin = (int) (8 * dn); layer.addView(card, low);
        card.setClickable(true);
        layer.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { popOut(g, layer); } });
        g.addView(layer, new FrameLayout.LayoutParams(-1, -1)); popIn(layer);
    }

    // yellow PLAY button (triangle + text)
    class PlayBtn extends View {
        final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG); boolean down; final float dn;
        PlayBtn(Context c, float dn) { super(c); this.dn = dn; setClickable(true); }
        @Override public boolean onTouchEvent(MotionEvent e) {
            int a = e.getActionMasked();
            if (a == MotionEvent.ACTION_DOWN) { down = true; invalidate(); } else if (a == MotionEvent.ACTION_UP || a == MotionEvent.ACTION_CANCEL) { down = false; invalidate(); }
            return super.onTouchEvent(e);
        }
        // racing style: slanted gold-to-orange body, a light sweep every 2.4 s, checkered end and three running chevrons
        @Override protected void onDraw(Canvas c) {
            float w = getWidth(), h = getHeight(), sk = h * 0.24f, in = 1.5f * dn;
            float t = (android.os.SystemClock.uptimeMillis() % 2400L) / 2400f;
            c.save(); if (down) c.scale(0.96f, 0.96f, w / 2, h / 2);
            Path body = new Path(); body.moveTo(in + sk, in); body.lineTo(w - in, in); body.lineTo(w - in - sk, h - in); body.lineTo(in, h - in); body.close();
            p.setPathEffect(new android.graphics.CornerPathEffect(6 * dn)); p.setStyle(Paint.Style.FILL);
            p.setShader(new LinearGradient(0, 0, w, h, new int[]{0xFFFFE259, 0xFFFFA51F, 0xFFFF5A1F}, null, Shader.TileMode.CLAMP)); c.drawPath(body, p); p.setShader(null);
            c.save(); c.clipPath(body); p.setPathEffect(null);
            p.setColor(0x33FFFFFF); c.drawRect(0, 0, w, h * 0.46f, p);                       // gloss
            float q = h / 7f; p.setColor(0x2E000000);                                         // checkered flag at the right end
            for (int row = 0; row < 7; row++) for (int col = 0; col < 4; col++) if ((row + col) % 2 == 0) c.drawRect(w - (col + 1) * q, row * q, w - col * q, (row + 1) * q, p);
            float sx = -w * 0.4f + t * w * 2f;                                                // light sweep
            p.setShader(new LinearGradient(sx, 0, sx + w * 0.28f, h * 0.4f, new int[]{0x00FFFFFF, 0x99FFFFFF, 0x00FFFFFF}, null, Shader.TileMode.CLAMP)); c.drawRect(0, 0, w, h, p); p.setShader(null);
            c.restore();
            p.setPathEffect(new android.graphics.CornerPathEffect(6 * dn)); p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(1.5f * dn); p.setColor(0xCCFFF6D5); c.drawPath(body, p); p.setPathEffect(null);
            p.setStyle(Paint.Style.FILL); p.setColor(0xFF161A22); p.setTextAlign(Paint.Align.LEFT); p.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD_ITALIC)); p.setTextSize(h * 0.50f); p.setLetterSpacing(0.12f);
            float tw = p.measureText("PLAY"), cw = h * 0.46f, gap = h * 0.18f, x = (w - tw - gap - cw) / 2f;
            c.drawText("PLAY", x, h / 2 - (p.ascent() + p.descent()) / 2f, p);
            p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(h * 0.075f);
            for (int i = 0; i < 3; i++) {
                float ph = (t * 3f - i / 3f + 1f) % 1f; p.setAlpha((int) (70 + 185 * Math.max(0f, 1f - ph * 2f)));
                float cx = x + tw + gap + i * h * 0.16f; Path v = new Path(); v.moveTo(cx, h * 0.34f); v.lineTo(cx + h * 0.13f, h * 0.5f); v.lineTo(cx, h * 0.66f); c.drawPath(v, p);
            }
            p.setAlpha(255);
            c.restore();
            postInvalidateDelayed(32);
        }
    }

    void showGarage(final FrameLayout outer) {
        final android.util.DisplayMetrics dmx = getResources().getDisplayMetrics();
        final float pxW = Math.max(dmx.widthPixels, dmx.heightPixels), pxH = Math.min(dmx.widthPixels, dmx.heightPixels);
        // lobby scale: designed for 800 x 360 dp; every size (buttons, icons, text, gaps) follows the real screen
        lobbyScale = Math.max(0.7f, Math.min(1.6f, Math.min(pxW / dmx.density / 800f, pxH / dmx.density / 360f)));
        final float dn = dmx.density * lobbyScale;                                 // 1 "design dp" in pixels
        if (hudRoot != null) hudRoot.setVisibility(View.GONE);      // no driving controls in the lobby
        final FrameLayout g = new FrameLayout(this); g.setClickable(true); g.setBackgroundColor(0); garageView = g;   // plain 2D lobby: the game world is not loaded here
        final FrameLayout ui = new FrameLayout(this); ui.setPadding(cutPad[0], cutPad[1], cutPad[2], cutPad[3]); lobbyUi = ui;
        android.widget.ImageView lbg = new android.widget.ImageView(this); lbg.setScaleType(android.widget.ImageView.ScaleType.CENTER_CROP); lbg.setImageResource(R.drawable.lobby_bg);   // showroom picture: car on the turntable
        g.addView(lbg, new FrameLayout.LayoutParams(-1, -1));   // same picture covers the screen until the 3D view is ready, then fades out
        // 3D car behind the lobby: swipe to turn it. Starts loading now; the picture fades out when ready
        loadH.postDelayed(new Runnable() { public void run() {   // the 3D view starts AFTER the lobby picture + buttons are on screen: a slow / stuck 3D start can no longer leave a black screen
            if (gl == null && garageView == g) { try { makeGl(); outer.addView(gl, 0, new FrameLayout.LayoutParams(-1, -1)); applyAll(); } catch (Throwable t) { android.util.Log.e("HD_GL", "3D view failed", t); } }
        } }, 700);
        try { android.graphics.BitmapFactory.Options bo = new android.graphics.BitmapFactory.Options(); bo.inSampleSize = 2;
            android.graphics.Bitmap bm = android.graphics.BitmapFactory.decodeResource(getResources(), R.drawable.lobby_bg, bo);
            if (bm != null) { ByteBuffer bb = ByteBuffer.allocateDirect(bm.getWidth() * bm.getHeight() * 4); bm.copyPixelsToBuffer(bb); bb.rewind(); nLobbyBg(bm.getWidth(), bm.getHeight(), bb); bm.recycle(); } } catch (Throwable t) { }
        nLobby(1); nCarColor(sp.getInt("car_color", 0xE8E9EC)); nWing(sp.getInt("car_wing", 0));
        final android.widget.ImageView lbgF = lbg;
        loadH.post(new Runnable() { public void run() {
            if (gameStarted || garageView != g) return;
            int p = nLoadProgress();
            if (p >= 26) { lobbyReady = true; g.setBackgroundColor(0); lbgF.animate().alpha(0f).setDuration(500).start(); return; }
            if (p >= 0) loadH.postDelayed(this, 250);
        } });
        g.setOnTouchListener(new View.OnTouchListener() {
            float lx, ly;
            public boolean onTouch(View v, MotionEvent e) {
                if (!lobbyReady) return true;
                switch (e.getActionMasked()) {
                    case MotionEvent.ACTION_DOWN: lx = e.getX(); ly = e.getY(); return true;
                    case MotionEvent.ACTION_MOVE: nCamDrag(e.getX() - lx, e.getY() - ly); lx = e.getX(); ly = e.getY(); return true;
                    case MotionEvent.ACTION_UP: case MotionEvent.ACTION_CANCEL: nCamRelease(); return true;
                }
                return true;
            }
        });
        g.addView(new LobbyFx(this, dmx.density * lobbyScale), new FrameLayout.LayoutParams(-1, -1));   // dust + light streaks over the showroom
        g.addView(ui, new FrameLayout.LayoutParams(-1, -1));
        final int M = (int) (16 * dn), TOP = (int) (12 * dn), COL = (int) (148 * dn), PLAYW = (int) (168 * dn);   // one grid for the whole lobby
        // ================= TOP-LEFT: profile =================
        LinearLayout prof = new LinearLayout(this); prof.setOrientation(LinearLayout.HORIZONTAL); prof.setGravity(Gravity.CENTER_VERTICAL);
        prof.setPadding((int) (6 * dn), 0, (int) (16 * dn), 0); prof.setBackground(lobbyPanel(dn, 0xE62B2E36, 0xCC1E2027, 12)); prof.setMinimumWidth(COL);
        FrameLayout av = new FrameLayout(this); GradientDrawable avb = new GradientDrawable(); avb.setShape(GradientDrawable.OVAL); avb.setColor(0xFF6B7080); av.setBackground(avb);
        ensureAvatarLoaded(); chipAvIcon = new LobbyIcon(this, 5); av.addView(chipAvIcon, new FrameLayout.LayoutParams(-1, -1)); chipAv = circleImg(myAvatarBmp); av.addView(chipAv, new FrameLayout.LayoutParams(-1, -1)); refreshAvatars(); prof.addView(av, new LinearLayout.LayoutParams((int) (38 * dn), (int) (38 * dn)));
        LinearLayout pt = new LinearLayout(this); pt.setOrientation(LinearLayout.VERTICAL); pt.setPadding((int) (14 * dn), 0, 0, 0);
        chipName = lobbyText(sp.getString("player_name", "Player"), 16, Color.WHITE, true); pt.addView(chipName);
        final int lvl = sp.getInt("player_lvl", 1), xp = sp.getInt("player_xp", 0);
        LinearLayout lr = new LinearLayout(this); lr.setOrientation(LinearLayout.HORIZONTAL); lr.setGravity(Gravity.CENTER_VERTICAL);
        lr.addView(lobbyText("Lv. " + lvl, 11, 0xFFD6D8DE, false));
        final float[] xpAnim = {0f}; final View bar = new View(this) { final Paint bp = new Paint(Paint.ANTI_ALIAS_FLAG);
            @Override protected void onDraw(Canvas c) { float w = getWidth(), h = getHeight(); bp.setColor(0x99000000); c.drawRoundRect(new RectF(0, 0, w, h), h / 2, h / 2, bp);
                bp.setColor(0xFF47C2FF); c.drawRoundRect(new RectF(0, 0, Math.max(h, w * xpAnim[0]), h), h / 2, h / 2, bp); } };
        LinearLayout.LayoutParams blp = new LinearLayout.LayoutParams((int) (92 * dn), (int) (4 * dn)); blp.leftMargin = (int) (8 * dn); lr.addView(bar, blp);
        pt.addView(lr); prof.addView(pt); animateBar(bar, xpAnim, Math.min(1f, xp / 100f), 700);
        prof.setClickable(true); prof.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { lobbyProfile(g, dn); } });
        FrameLayout.LayoutParams plp0 = new FrameLayout.LayoutParams(-2, (int) (48 * dn), Gravity.TOP | Gravity.START); plp0.setMargins(M, TOP, 0, 0); ui.addView(prof, plp0);
        // ================= TOP-RIGHT: coins + gems + settings =================
        LinearLayout cur = new LinearLayout(this); cur.setOrientation(LinearLayout.HORIZONTAL);
        for (int k = 0; k < 2; k++) {
            LinearLayout cap = new LinearLayout(this); cap.setOrientation(LinearLayout.HORIZONTAL); cap.setGravity(Gravity.CENTER_VERTICAL);
            cap.setBackground(lobbyChip(dn)); cap.setPadding((int) (9 * dn), 0, (int) (2 * dn), 0);
            cap.addView(lobbyIcon(k == 0 ? R.drawable.ic_lobby_coin : R.drawable.ic_lobby_gem), new LinearLayout.LayoutParams((int) (17 * dn), (int) (17 * dn)));
            TextView val = lobbyText(String.valueOf(sp.getInt(k == 0 ? "coins" : "gems", 0)), 12f, 0xFFF2F5FA, true); val.setMinWidth((int) (38 * dn)); val.setPadding((int) (8 * dn), 0, (int) (4 * dn), 0); cap.addView(val);
            FrameLayout plus = new FrameLayout(this); plus.addView(lobbyIcon(R.drawable.ic_lobby_plus), new FrameLayout.LayoutParams((int) (14 * dn), (int) (14 * dn), Gravity.CENTER));
            cap.addView(plus, new LinearLayout.LayoutParams((int) (28 * dn), (int) (34 * dn)));
            final String nm = k == 0 ? "Coins" : "Gems";
            plus.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { lobbyInfo(g, nm, new String[]{"Earn " + nm.toLowerCase() + " by driving and drifting.", "The shop is coming in a later update."}); } });
            LinearLayout.LayoutParams clp = new LinearLayout.LayoutParams(-2, (int) (34 * dn)); if (k > 0) clp.leftMargin = (int) (6 * dn); cur.addView(cap, clp);
        }
        FrameLayout gear = new FrameLayout(this); gear.setBackground(lobbyChip(dn));
        gear.addView(lobbyIcon(R.drawable.ic_lobby_gear), new FrameLayout.LayoutParams((int) (18 * dn), (int) (18 * dn), Gravity.CENTER));
        LinearLayout.LayoutParams glp = new LinearLayout.LayoutParams((int) (34 * dn), (int) (34 * dn)); glp.leftMargin = (int) (6 * dn); cur.addView(gear, glp);
        gear.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { openSettings(); } });
        FrameLayout.LayoutParams curl = new FrameLayout.LayoutParams(-2, -2, Gravity.TOP | Gravity.END); curl.setMargins(0, TOP, M, 0); ui.addView(cur, curl);
        // ================= LEFT MENU (same left edge and width as profile and banner) =================
        final String[] names = {"Stats", "Shop"}; final int[] icons = {R.drawable.ic_lobby_stats, R.drawable.ic_lobby_shop};
        LinearLayout menu = new LinearLayout(this); menu.setOrientation(LinearLayout.VERTICAL);
        for (int i = 0; i < names.length; i++) {
            LinearLayout b = new LinearLayout(this); b.setOrientation(LinearLayout.HORIZONTAL); b.setGravity(Gravity.CENTER_VERTICAL); b.setPadding((int) (12 * dn), 0, (int) (8 * dn), 0);
            GradientDrawable bg = lobbyPanel(dn, 0xD9181C25, 0xB3181C25, 8); bg.setStroke(Math.max(1, (int) dn), 0x26FFFFFF);
            b.setBackground(new android.graphics.drawable.RippleDrawable(android.content.res.ColorStateList.valueOf(0x446FD0FF), bg, null));
            android.widget.ImageView ic = new android.widget.ImageView(this); ic.setImageResource(icons[i]);
            b.addView(ic, new LinearLayout.LayoutParams((int) (18 * dn), (int) (18 * dn)));
            TextView t = lobbyText(names[i], 12f, 0xFFF2F5FA, true); t.setSingleLine(true); t.setPadding((int) (10 * dn), 0, 0, 0); b.addView(t);
            final int idx = i;
            b.setOnClickListener(new View.OnClickListener() { public void onClick(View v) {
                if (idx == 0) lobbyInfo(g, "Stats", new String[]{"Best drift score: " + sp.getInt("best_drift", 0), "Distance driven: " + sp.getInt("dist_km", 0) + " km"});
                else lobbyInfo(g, "Shop", new String[]{"Paint, wheels and upgrades are coming soon."});
            } });
            LinearLayout.LayoutParams blp2 = new LinearLayout.LayoutParams(COL, (int) (36 * dn)); if (i > 0) blp2.topMargin = (int) (6 * dn); menu.addView(b, blp2);
        }
        FrameLayout.LayoutParams mlp = new FrameLayout.LayoutParams(-2, -2, Gravity.TOP | Gravity.START); mlp.setMargins(M, (int) (76 * dn), 0, 0); ui.addView(menu, mlp);
        // ================= BOTTOM-LEFT: banner (picture) =================
        FrameLayout ban = new FrameLayout(this); ban.setBackground(lobbyPanel(dn, 0xFFEFF3F8, 0xFFEFF3F8, 10)); ban.setPadding((int) (2 * dn), (int) (2 * dn), (int) (2 * dn), (int) (2 * dn));
        android.widget.ImageView im = new android.widget.ImageView(this); im.setScaleType(android.widget.ImageView.ScaleType.CENTER_CROP); im.setImageResource(R.drawable.lobby_banner);
        final float bro = 8 * dn;
        if (android.os.Build.VERSION.SDK_INT >= 21) { im.setClipToOutline(true); im.setOutlineProvider(new android.view.ViewOutlineProvider() { public void getOutline(View v, android.graphics.Outline o) { o.setRoundRect(0, 0, v.getWidth(), v.getHeight(), bro); } }); }
        ban.addView(im, new FrameLayout.LayoutParams(-1, -1));
        ban.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { lobbyMaps(g, dn); } });
        FrameLayout.LayoutParams banl = new FrameLayout.LayoutParams(COL, (int) (64 * dn), Gravity.BOTTOM | Gravity.START); banl.setMargins(M, 0, 0, TOP); ui.addView(ban, banl);
        // ================= BOTTOM, next to the banner: wing / paint / car =================
        LinearLayout tune = new LinearLayout(this);
        final String[] tn = {"Wing", "Colour", "Car"}; final int[] ti = {R.drawable.ic_lobby_wing, R.drawable.ic_lobby_paint, R.drawable.ic_lobby_car};
        for (int i = 0; i < 3; i++) {
            final int idx = i; LinearLayout b = new LinearLayout(this); b.setOrientation(LinearLayout.VERTICAL); b.setGravity(Gravity.CENTER); b.setBackground(lobbyChip(dn));
            b.addView(lobbyIcon(ti[i]), new LinearLayout.LayoutParams((int) (22 * dn), (int) (22 * dn)));
            TextView t = lobbyText(tn[i], 11, 0xFFF2F5FA, true); t.setGravity(Gravity.CENTER); b.addView(t);
            b.setOnClickListener(new View.OnClickListener() { public void onClick(View v) {
                if (idx == 0) lobbyWing(g, dn);
                else if (idx == 1) lobbyPaint(g, dn);
                else lobbyCar(g, dn);
            } });
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams((int) (64 * dn), (int) (50 * dn)); if (i > 0) lp.leftMargin = (int) (6 * dn); tune.addView(b, lp);
        }
        FrameLayout.LayoutParams tul = new FrameLayout.LayoutParams(-2, -2, Gravity.BOTTOM | Gravity.START); tul.setMargins(M + COL + (int) (10 * dn), 0, 0, TOP + (int) (7 * dn)); ui.addView(tune, tul);
        // ================= BOTTOM-RIGHT, above the map: play with friends (no online mode yet) =================
        TextView fr = lobbyText("Play with Friends", 12f, 0xFFF2F5FA, true); fr.setGravity(Gravity.CENTER_VERTICAL); fr.setSingleLine(true); fr.setBackground(lobbyChip(dn));
        fr.setPadding((int) (12 * dn), 0, (int) (8 * dn), 0); fr.setCompoundDrawablePadding((int) (8 * dn));
        android.graphics.drawable.Drawable fri = getResources().getDrawable(R.drawable.ic_lobby_friends, getTheme()), frc = getResources().getDrawable(R.drawable.ic_lobby_chevron, getTheme());
        fri.setBounds(0, 0, (int) (17 * dn), (int) (17 * dn)); frc.setBounds(0, 0, (int) (14 * dn), (int) (14 * dn)); fr.setCompoundDrawables(fri, null, frc, null);
        FrameLayout.LayoutParams frl = new FrameLayout.LayoutParams(PLAYW, (int) (34 * dn), Gravity.BOTTOM | Gravity.END); frl.setMargins(0, 0, M, TOP + (int) (94 * dn)); ui.addView(fr, frl);
        fr.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { lobbyRoom(g, dn); } });
        // ================= BOTTOM-RIGHT: selected map + PLAY =================
        mapChip = lobbyText(mapChipText(), 12f, 0xFFF2F5FA, true); mapChip.setGravity(Gravity.CENTER_VERTICAL); mapChip.setSingleLine(true); mapChip.setBackground(lobbyChip(dn));
        mapChip.setPadding((int) (12 * dn), 0, (int) (8 * dn), 0); mapChip.setCompoundDrawablePadding((int) (8 * dn));
        android.graphics.drawable.Drawable pin = getResources().getDrawable(R.drawable.ic_lobby_pin, getTheme()), chev = getResources().getDrawable(R.drawable.ic_lobby_chevron, getTheme());
        pin.setBounds(0, 0, (int) (17 * dn), (int) (17 * dn)); chev.setBounds(0, 0, (int) (14 * dn), (int) (14 * dn)); mapChip.setCompoundDrawables(pin, null, chev, null);
        FrameLayout.LayoutParams chl = new FrameLayout.LayoutParams(PLAYW, (int) (34 * dn), Gravity.BOTTOM | Gravity.END); chl.setMargins(0, 0, M, TOP + (int) (54 * dn)); ui.addView(mapChip, chl);
        mapChip.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { lobbyMaps(g, dn); } });
        final PlayBtn play = new PlayBtn(this, dn);
        FrameLayout.LayoutParams plp = new FrameLayout.LayoutParams(PLAYW, (int) (46 * dn), Gravity.BOTTOM | Gravity.END); plp.setMargins(0, 0, M, TOP); ui.addView(play, plp);
        play.setOnClickListener(new View.OnClickListener() { public void onClick(View v) {
            play.setClickable(false);
            if (lan != null && lan.players().size() < 2) goOffline();
            watching = true;   // solo start: no more invitations
            startGame(outer);       // loading screen appears on top of the lobby; the world is built now, then the lobby is removed and you can drive
        } });
        final TextView dbg = new TextView(this); dbg.setTextColor(0xFFFFFF00); dbg.setTextSize(10); dbg.setBackgroundColor(0x99000000); dbg.setPadding(8, 2, 8, 2);
        ui.addView(dbg, new FrameLayout.LayoutParams(-2, -2, Gravity.BOTTOM | Gravity.START));
        loadH.post(new Runnable() { public void run() {
            if (garageView != g) return; LanPlay q = lan;
            dbg.setText(q == null ? "LAN: off" : "LAN tx " + q.dbgTx + " err " + q.dbgTxErr + " rx " + q.dbgRx + " from " + q.dbgFrom + " near " + q.nearby().size() + " hints " + q.hints + "\nerr: " + q.dbgErr);
            loadH.postDelayed(this, 1000);
        } });
        g.setAlpha(0f); outer.addView(g, new FrameLayout.LayoutParams(-1, -1)); g.animate().alpha(1f).setDuration(350).withEndAction(new Runnable() { public void run() { bootDone = true; } }).start();
        watchLobby();
    }
    // after a lost GL context: start the game again in a fresh process
    void restartApp() {
        runOnUiThread(new Runnable() { public void run() {
            try { android.content.Intent i = getPackageManager().getLaunchIntentForPackage(getPackageName()); i.addFlags(android.content.Intent.FLAG_ACTIVITY_NEW_TASK | android.content.Intent.FLAG_ACTIVITY_CLEAR_TASK); startActivity(i); } catch (Exception e) { }
            finish(); Runtime.getRuntime().exit(0);
        } });
    }

    // keyboard (HTML: W / S / A / D, arrows, Space = handbrake, R = reset)
    int keyBit(int k) {
        switch (k) {
            case KeyEvent.KEYCODE_W: case KeyEvent.KEYCODE_DPAD_UP: return 4;
            case KeyEvent.KEYCODE_S: case KeyEvent.KEYCODE_DPAD_DOWN: return 8;
            case KeyEvent.KEYCODE_A: case KeyEvent.KEYCODE_DPAD_LEFT: return 32;
            case KeyEvent.KEYCODE_D: case KeyEvent.KEYCODE_DPAD_RIGHT: return 64;
            case KeyEvent.KEYCODE_SPACE: return 16;
            case KeyEvent.KEYCODE_SHIFT_LEFT: case KeyEvent.KEYCODE_SHIFT_RIGHT: case KeyEvent.KEYCODE_N: return 128;
        }
        return 0;
    }
    @Override public boolean onKeyDown(int k, KeyEvent e) {
        if (k == KeyEvent.KEYCODE_R) { if (e.getRepeatCount() == 0) nReset(); return true; }
        if (k == KeyEvent.KEYCODE_E || k == KeyEvent.KEYCODE_PAGE_UP) { if (e.getRepeatCount() == 0) nShift(1); return true; }       // manual gearbox: E / Page up = shift up
        if (k == KeyEvent.KEYCODE_Q || k == KeyEvent.KEYCODE_PAGE_DOWN) { if (e.getRepeatCount() == 0) nShift(-1); return true; }   // Q / Page down = shift down
        int b = keyBit(k); if (b == 0) return super.onKeyDown(k, e);
        kmask |= b; nInput(mask | kmask); return true;
    }
    @Override public boolean onKeyUp(int k, KeyEvent e) {
        int b = keyBit(k); if (b == 0) return super.onKeyUp(k, e);
        kmask &= ~b; nInput(mask | kmask); return true;
    }

    @Override protected void onPause() { engine.stop(); super.onPause(); if (gl != null) gl.onPause(); }
    @Override protected void onStop() { engine.stop(); super.onStop(); }
    @Override protected void onDestroy() { goOffline(); engine.stop(); loadH.removeCallbacksAndMessages(null); super.onDestroy(); if (isFinishing()) android.os.Process.killProcess(android.os.Process.myPid()); }
    @Override protected void onResume() { super.onResume(); if (gl != null) gl.onResume(); if (gameStarted) { engine.am = getAssets(); engine.start(); } }
    @Override public void onBackPressed() { if (settingsLayer != null) closeSettings(); else super.onBackPressed(); }
}
