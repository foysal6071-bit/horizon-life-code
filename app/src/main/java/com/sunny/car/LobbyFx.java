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
