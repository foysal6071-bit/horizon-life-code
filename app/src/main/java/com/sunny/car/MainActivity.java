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

public class MainActivity extends LobbyBase {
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
     SpeedView speed; StraightHud strHud; boolean strHudOn; MiniMapView miniMap; DriftView driftView; View wheelView, bl, br;
      View settingsLayer; IconBtn wheelBtn, rainBtn; TextView fpsTv; EngineSound engine = new EngineSound();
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
        // ---- rain on/off: rain streaks and raindrop rings on puddles only while enabled ----
        rainBtn = new IconBtn(this, IconBtn.RAIN);
        rainBtn.on = gb("gfx_rainroad", false);
        rainBtn.setContentDescription(rainBtn.on ? "Stop rain" : "Start rain");
        rainBtn.setOnClickListener(new View.OnClickListener() {
            public void onClick(View v) {
                boolean on = !gb("gfx_rainroad", false);
                sp.edit().putBoolean("gfx_rainroad", on).apply();
                nRainRoad(on);
                rainBtn.on = on;
                rainBtn.setContentDescription(on ? "Stop rain" : "Start rain");
                rainBtn.invalidate();
            }
        });
        addTop(root, rainBtn, 4);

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

    // round glass icon button (night / wheel / reset)

    // =====================================================================================
    //  Drift score HUD: points grow with speed x slip angle, the combo multiplier climbs the longer the chain lasts
    //  and with every direction switch. Let go of the drift for ~1.6 s and the score is banked; a hard hit loses it.
    // =====================================================================================


    // =====================================================================================
    //  Straight Highway HUD (top left): small road map, "Entering collision zone in 480m", "Maintain Drift" timer.
    //  Pure Java: the road line cx(z) is the same formula as StraightMap in straight_map.h, the drift test is the same as DriftView.
    //  Collision zones repeat every ZONE_PERIOD m (1800 divides the 7200 m road tile, so the endless wrap never shifts them).
    // =====================================================================================

    // round speedometer: dark dial, teal progress arc (turns red near the top), tick marks, needle and a digital read-out box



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
        nTexQ(gi("gfx_tex", 0) - 1); final int q2 = gi("gfx_quality2", 1); nSuperSmooth(q2 == 0 ? 1 : 0); nRainRoad(gb("gfx_rainroad", false)); if (rainBtn != null) { rainBtn.on = gb("gfx_rainroad", false); rainBtn.setContentDescription(rainBtn.on ? "Stop rain" : "Start rain"); rainBtn.invalidate(); } nTraffic((lan == null || !lan.inRoom()) && gb("gfx_traffic", true) ? 1 : 0); nBackfire(gb("gfx_backfire", true) ? 1 : 0); nSpeedFx(gb("gfx_speedfx", false) ? 1 : 0); nBloom(gb("gfx_bloom", true) ? 1 : 0); nTaau(gi("gfx_taau_mode", recommendQuality() >= 2 ? 2 : 0));   /* weak phones start with TAAU off (less memory + GPU) */ nShadows(gb("gfx_shadows", true) ? 1 : 0); nQuality(Math.max(0, q2 - 1)); nViewDist(q2 == 0 ? 0.75f : 1f);   /* draw distance follows the preset (native code already scales Low 0.55x, High 1.4x) */ nTreeDist(q2 == 0 ? 1000f : (q2 == 1 ? 1500f : (q2 == 2 ? 2000f : 3500f)), q2 <= 1 ? 90f : (q2 == 2 ? 100f : 150f)); nAssists(gb("drv_abs", true) ? 1 : 0, gb("drv_tcs", true) ? 1 : 0, gb("drv_esc", true) ? 1 : 0, gf("drv_thrcurve", 1.35f), gf("drv_brkcurve", 1.25f)); nGrassDist(q2 <= 1 ? 0.4f : (q2 == 2 ? 0.55f : 1f)); nSoilTex(q2 == 0 ? 0f : (q2 == 1 ? 0.6f : (q2 == 2 ? 0.9f : 1.2f)));   /* soil texture follows the graphics quality preset */ nGrassOff(q2 == 0 || !gb("gfx_grass", true) ? 1 : 0); nGrassMode(q2 <= 2 ? 2 : 0);   /* grass follows the graphics quality preset */ nGfx(gf("gfx_fov", 57f) * (float) Math.PI / 180f, gb("gfx_tyre", true) ? 1 : 0, gb("gfx_nature", false) ? 1 : 0);   autoApply(); }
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
