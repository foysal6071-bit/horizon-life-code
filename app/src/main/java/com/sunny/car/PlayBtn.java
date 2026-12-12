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
