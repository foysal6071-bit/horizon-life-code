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

    class Slider extends View {
        final float min, max, step; float val; final int accent; final MainActivity.FloatCb cb; final TextView label; final MainActivity.Fmt fmt;
        final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        Slider(Context ctx, float min, float max, float step, float val, int accent, MainActivity.Fmt fmt, TextView label, MainActivity.FloatCb cb) {
            super(ctx); this.min = min; this.max = max; this.step = step; this.val = val; this.accent = accent; this.fmt = fmt; this.label = label; this.cb = cb;
            label.setText(fmt.f(val));
        }
        @Override protected void onMeasure(int w, int h) { setMeasuredDimension((int) ((MainActivity) getContext()).dp(190), (int) ((MainActivity) getContext()).dp(38)); }
        @Override protected void onDraw(Canvas c) {
            float w = getWidth(), cy = getHeight() / 2f, pad = ((MainActivity) getContext()).dp(11), tw = w - 2 * pad, f = (val - min) / (max - min);
            p.setStyle(Paint.Style.STROKE); p.setStrokeCap(Paint.Cap.ROUND); p.setStrokeWidth(((MainActivity) getContext()).dp(5));
            p.setColor(0x33FFFFFF); c.drawLine(pad, cy, w - pad, cy, p);
            p.setColor(accent | 0xFF000000); c.drawLine(pad, cy, pad + tw * f, cy, p);
            p.setStyle(Paint.Style.FILL); p.setColor(0xFFFFFFFF); c.drawCircle(pad + tw * f, cy, ((MainActivity) getContext()).dp(9), p);
            p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(((MainActivity) getContext()).dp(2.5f)); p.setColor(accent | 0xFF000000); c.drawCircle(pad + tw * f, cy, ((MainActivity) getContext()).dp(9), p);
        }
        @Override public boolean onTouchEvent(MotionEvent e) {
            if (getParent() != null) getParent().requestDisallowInterceptTouchEvent(true);
            float pad = ((MainActivity) getContext()).dp(11), f = Math.max(0f, Math.min(1f, (e.getX() - pad) / (getWidth() - 2 * pad)));
            float v = min + f * (max - min); if (step > 0) v = Math.round(v / step) * step; v = Math.max(min, Math.min(max, v));
            if (v != val) { val = v; label.setText(fmt.f(v)); invalidate(); if (e.getActionMasked() != MotionEvent.ACTION_CANCEL) cb.on(v); }
            return true;
        }
    }
