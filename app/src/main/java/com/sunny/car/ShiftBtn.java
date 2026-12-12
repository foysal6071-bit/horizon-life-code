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

    class ShiftBtn extends View {
        final int dir; boolean down; final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        ShiftBtn(android.content.Context ctx, int dir) { super(ctx); this.dir = dir; setClickable(true); }
        @Override public boolean onTouchEvent(MotionEvent e) {
            final int a = e.getActionMasked();
            if (a == MotionEvent.ACTION_DOWN) { down = true; ((MainActivity) getContext()).nShift(dir); if (((MainActivity) getContext()).haptic) performHapticFeedback(android.view.HapticFeedbackConstants.VIRTUAL_KEY); invalidate(); }
            else if (a == MotionEvent.ACTION_UP || a == MotionEvent.ACTION_CANCEL) { down = false; invalidate(); }
            return true;
        }
        @Override protected void onDraw(Canvas c) {
            final float w = getWidth(), h = getHeight(), pad = ((MainActivity) getContext()).dp(4);
            p.setShader(null); p.setStyle(Paint.Style.FILL); p.setColor(down ? 0x28FFFFFF : 0x06FFFFFF); c.drawRoundRect(new RectF(pad, pad, w - pad, h - pad), ((MainActivity) getContext()).dp(16), ((MainActivity) getContext()).dp(16), p);
            p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(((MainActivity) getContext()).dp(1.4f)); p.setColor(down ? 0xCCFFFFFF : 0x66FFFFFF); c.drawRoundRect(new RectF(pad, pad, w - pad, h - pad), ((MainActivity) getContext()).dp(16), ((MainActivity) getContext()).dp(16), p);
            p.setStyle(Paint.Style.FILL); p.setColor(down ? 0xFFFFFFFF : 0xE6FFFFFF); p.setTextSize(((MainActivity) getContext()).dp(15)); p.setTextAlign(Paint.Align.CENTER); p.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD));
            c.drawText(dir > 0 ? "SHIFT +" : "SHIFT -", w / 2, h / 2 - (p.ascent() + p.descent()) / 2f, p);
        }
    }
