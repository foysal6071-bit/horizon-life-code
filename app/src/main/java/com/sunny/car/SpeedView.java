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

    class SpeedView extends View {
        float kmh, shown;
        final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        final RectF rf = new RectF();
        SpeedView(android.content.Context ctx) { super(ctx); }
        boolean mph;
        float disp(float v) { return mph ? v * 0.621371f : v; }
        void set(float v) { final float old = shown; kmh = v; shown += (v - shown) * 0.35f; if (Math.abs(v - shown) < 0.2f) shown = v; if (Math.abs(shown - old) > 0.05f) invalidate(); }
        @Override protected void onDraw(Canvas c) {
            final float w = getWidth(), h = getHeight(), cx = w / 2f, cy = h / 2f, R = Math.min(w, h) / 2f - ((MainActivity) getContext()).dp(2);
            final float max = mph ? 150f : 240f, f = Math.min(1f, Math.max(0f, disp(shown) / max));
            final float A0 = 135f, SW = 270f;
            p.setShader(null); p.setStyle(Paint.Style.FILL); p.setColor(0x99101318); c.drawCircle(cx, cy, R, p);                       // dial face
            p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(((MainActivity) getContext()).dp(1.5f)); p.setColor(0x44FFFFFF); c.drawCircle(cx, cy, R, p);
            final float ar = R - ((MainActivity) getContext()).dp(7); rf.set(cx - ar, cy - ar, cx + ar, cy + ar);
            p.setStrokeCap(Paint.Cap.ROUND); p.setStrokeWidth(((MainActivity) getContext()).dp(6));
            p.setColor(0x33FFFFFF); c.drawArc(rf, A0, SW, false, p);                                                              // track
            final float redF = 0.82f;
            p.setColor(0xFF19E3C8); c.drawArc(rf, A0, SW * Math.min(f, redF), false, p);                                          // teal progress
            if (f > redF) { p.setColor(0xFFFF3D3D); c.drawArc(rf, A0 + SW * redF, SW * (f - redF), false, p); }                  // red zone
            p.setStrokeCap(Paint.Cap.BUTT);
            p.setStyle(Paint.Style.STROKE);                                                                                         // ticks + labels
            final int steps = 12;
            for (int i = 0; i <= steps; i++) {
                final double a = Math.toRadians(A0 + SW * i / steps); final boolean major = (i % 2 == 0);
                final float r1 = ar - ((MainActivity) getContext()).dp(7), r2 = r1 - ((MainActivity) getContext()).dp(major ? 7 : 4);
                p.setStrokeWidth(((MainActivity) getContext()).dp(major ? 1.8f : 1.1f)); p.setColor(i / (float) steps > redF ? 0xFFFF6B6B : 0xCCFFFFFF);
                c.drawLine(cx + (float) Math.cos(a) * r1, cy + (float) Math.sin(a) * r1, cx + (float) Math.cos(a) * r2, cy + (float) Math.sin(a) * r2, p);
            }
            p.setStyle(Paint.Style.FILL); p.setTextAlign(Paint.Align.CENTER); p.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD)); p.setTextSize(((MainActivity) getContext()).dp(8.5f)); p.setColor(0xAAFFFFFF);
            for (int i = 0; i <= steps; i += 2) {
                final double a = Math.toRadians(A0 + SW * i / steps); final float rl = ar - ((MainActivity) getContext()).dp(24);
                c.drawText(String.valueOf(Math.round(max * i / steps)), cx + (float) Math.cos(a) * rl, cy + (float) Math.sin(a) * rl + ((MainActivity) getContext()).dp(3), p);
            }
            final double na = Math.toRadians(A0 + SW * f);                                                                          // needle
            final float nl = ar - ((MainActivity) getContext()).dp(12), tx = cx + (float) Math.cos(na) * nl, ty = cy + (float) Math.sin(na) * nl;
            p.setStyle(Paint.Style.STROKE); p.setStrokeCap(Paint.Cap.ROUND); p.setStrokeWidth(((MainActivity) getContext()).dp(5)); p.setColor(0x33FF2A2A); c.drawLine(cx, cy, tx, ty, p);
            p.setStrokeWidth(((MainActivity) getContext()).dp(2.4f)); p.setColor(0xFFFF3030); c.drawLine(cx, cy, tx, ty, p);
            p.setStyle(Paint.Style.FILL); p.setColor(0xFF1B1F26); c.drawCircle(cx, cy, ((MainActivity) getContext()).dp(7), p); p.setColor(0xFFFF3030); c.drawCircle(cx, cy, ((MainActivity) getContext()).dp(3.2f), p);
            final float bw = R * 0.80f, bh = ((MainActivity) getContext()).dp(20), by = cy + R * 0.50f;                                                           // digital box
            p.setColor(0xCC05070A); c.drawRoundRect(new RectF(cx - bw / 2, by, cx + bw / 2, by + bh), ((MainActivity) getContext()).dp(5), ((MainActivity) getContext()).dp(5), p);
            p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(((MainActivity) getContext()).dp(1)); p.setColor(0x66FFFFFF); c.drawRoundRect(new RectF(cx - bw / 2, by, cx + bw / 2, by + bh), ((MainActivity) getContext()).dp(5), ((MainActivity) getContext()).dp(5), p);
            p.setStyle(Paint.Style.FILL); p.setColor(0xFFFFFFFF); p.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD_ITALIC)); p.setTextSize(((MainActivity) getContext()).dp(17));
            c.drawText(String.valueOf((int) disp(kmh)), cx, by + bh - ((MainActivity) getContext()).dp(4.5f), p);
            p.setTextSize(((MainActivity) getContext()).dp(7.5f)); p.setColor(0xAAFFFFFF); p.setTextAlign(Paint.Align.CENTER); c.drawText(mph ? "MPH" : "KM/H", cx, by - ((MainActivity) getContext()).dp(4), p);
        }
    }
