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
            if (getVisibility() != View.VISIBLE || ((MainActivity) getContext()).settingsLayer != null) return;
            ((MainActivity) getContext()).nCarPose(pose); ((MainActivity) getContext()).nDrift(in);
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
            p.setStyle(Paint.Style.FILL); p.setTextAlign(al); p.setTextSize(((MainActivity) getContext()).dp(sizeDp)); p.setColor(col);
            p.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD)); p.setShadowLayer(((MainActivity) getContext()).dp(2), 0, 0, 0xFF000000); c.drawText(s, x, y, p); p.clearShadowLayer();
        }

        @Override protected void onDraw(Canvas c) {
            final float w = ((MainActivity) getContext()).dp(MAP_W), h = ((MainActivity) getContext()).dp(MAP_H), cr = ((MainActivity) getContext()).dp(14);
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
            p.setStrokeWidth(((MainActivity) getContext()).dp(6)); p.setColor(0xFF3A3F47); c.drawPath(road, p);
            p.setStrokeWidth(((MainActivity) getContext()).dp(1.2f)); p.setColor(0x88FFFFFF); c.drawPath(road, p);
            p.setStrokeWidth(((MainActivity) getContext()).dp(6)); p.setColor(0xFFFF3D3D); c.drawPath(zone, p);
            p.setStyle(Paint.Style.FILL); p.setColor(0xFFFFFFFF);   // car arrow
            final Path ar = new Path(); ar.moveTo(carX, carY - ((MainActivity) getContext()).dp(7)); ar.lineTo(carX + ((MainActivity) getContext()).dp(5), carY + ((MainActivity) getContext()).dp(5)); ar.lineTo(carX, carY + ((MainActivity) getContext()).dp(2)); ar.lineTo(carX - ((MainActivity) getContext()).dp(5), carY + ((MainActivity) getContext()).dp(5)); ar.close(); c.drawPath(ar, p);
            c.restore();
            p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(((MainActivity) getContext()).dp(1.5f)); p.setColor(0x44FFFFFF); c.drawRoundRect(rf, cr, cr, p);
            // ---- text lines under the map ----
            final float ty = h + ((MainActivity) getContext()).dp(18);
            if (msgT > 0) { text(c, msg, 0, ty, 15, msgCol, Paint.Align.LEFT); return; }
            if (!inZone) {
                final int d = Math.max(0, Math.round(dist / 10f) * 10);
                text(c, "Entering collision zone in " + d + "m", 0, ty, 14, d < 150 ? 0xFFFFB74D : 0xFFFFFFFF, Paint.Align.LEFT);
            } else {
                final boolean ok = drifting || graceT > 0;
                text(c, passed ? "ZONE CLEARED" : "Maintain Drift", 0, ty, 15, passed ? 0xFF2EE59D : ok ? 0xFF2EE59D : 0xFFFF5252, Paint.Align.LEFT);
                final float bw = ((MainActivity) getContext()).dp(150), by = ty + ((MainActivity) getContext()).dp(8), bh = ((MainActivity) getContext()).dp(8), f = Math.min(1f, holdT / NEED_T);
                p.setStyle(Paint.Style.FILL); p.setColor(0x55FFFFFF); rf.set(0, by, bw, by + bh); c.drawRoundRect(rf, bh / 2, bh / 2, p);
                p.setColor(ok ? 0xFF2EE59D : 0xFFFF5252); rf.set(0, by, Math.max(bh, bw * f), by + bh); c.drawRoundRect(rf, bh / 2, bh / 2, p);
                text(c, String.format(java.util.Locale.US, "%.1fs / %.0fs", Math.min(holdT, NEED_T), NEED_T), bw + ((MainActivity) getContext()).dp(8), by + bh, 13, 0xFFFFFFFF, Paint.Align.LEFT);
            }
        }
    }
