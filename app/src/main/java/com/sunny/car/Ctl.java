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
            if (a == MotionEvent.ACTION_DOWN) { down = true; ((MainActivity) getContext()).mask |= bit; if (((MainActivity) getContext()).haptic) performHapticFeedback(android.view.HapticFeedbackConstants.VIRTUAL_KEY); }
            else if (a == MotionEvent.ACTION_UP || a == MotionEvent.ACTION_CANCEL) { down = false; ((MainActivity) getContext()).mask &= ~bit; if (pedal) { if (kind == GAS) MainActivity.pedT = -1; else MainActivity.pedB = -1; MainActivity.nPedals(MainActivity.pedT, MainActivity.pedB); } }
            else if (a != MotionEvent.ACTION_MOVE) return true;
            if (down && pedal) {   // analog pedal: touch near the top of the pedal = full, near the bottom = light (about 30 %)
                final float v = Math.max(0.45f, Math.min(1f, 1f - 0.55f * Math.max(0f, Math.min(1f, e.getY() / Math.max(1f, getHeight())))));
                if (kind == GAS) MainActivity.pedT = v; else MainActivity.pedB = v;
                MainActivity.nPedals(MainActivity.pedT, MainActivity.pedB);
            }
            MainActivity.nInput(((MainActivity) getContext()).mask | ((MainActivity) getContext()).kmask); invalidate(); return true;
        }
        void text(Canvas c, String s, float cx, float cy, float size, int col) {
            p.setStyle(Paint.Style.FILL); p.setColor(col); p.setTextSize(size); p.setTextAlign(Paint.Align.CENTER);
            p.setTypeface(Typeface.create("sans-serif-condensed", Typeface.BOLD));
            c.drawText(s, cx, cy - (p.ascent() + p.descent()) / 2f, p);
        }
        // colourless glass buttons: faint white fill, thin white border, white icon (brighter + soft glow while pressed)
        @Override protected void onDraw(Canvas c) {
            final float w = getWidth(), h = getHeight(), cx = w / 2, cy = h / 2, pad = ((MainActivity) getContext()).dp(3);
            c.save();   // same look pressed or not (no scale, no glow, no brighter fill)
            final RectF r = new RectF(pad, pad, w - pad, h - pad);
            final Path shape = new Path();
            final float big = ((MainActivity) getContext()).dp(24), small = ((MainActivity) getContext()).dp(6), sq = ((MainActivity) getContext()).dp(20);
            if (kind == LEFT || kind == RIGHT || kind == HAND || kind == NOS) shape.addOval(r, Path.Direction.CW);
            else if (kind == GAS) shape.addRoundRect(r, new float[]{big, big, big, big, small, small, small, small}, Path.Direction.CW);
            else if (kind == BRAKE) shape.addRoundRect(r, new float[]{small, small, small, small, big, big, big, big}, Path.Direction.CW);
            else shape.addRoundRect(r, new float[]{sq, sq, sq, sq, sq, sq, sq, sq}, Path.Direction.CW);
            p.setShader(null); p.setStyle(Paint.Style.FILL); p.setColor(0x1FFFFFFF); c.drawPath(shape, p);
            p.setStyle(Paint.Style.STROKE);
            p.setStrokeWidth(((MainActivity) getContext()).dp(1.5f)); p.setColor(0x8CFFFFFF); c.drawPath(shape, p);
            final int ic = 0xF0FFFFFF;
            if (kind == LEFT || kind == RIGHT) {
                SvgIcon.draw(c, p, kind == LEFT ? SvgIcon.STEER_L : SvgIcon.STEER_R, cx, cy, Math.min(w, h) * 0.50f, ic, 2.6f, true);
            } else if (kind == GAS || kind == BRAKE) {
                final boolean gas = kind == GAS;
                final float iy = gas ? cy - ((MainActivity) getContext()).dp(12) : cy + ((MainActivity) getContext()).dp(12), ty = gas ? cy + ((MainActivity) getContext()).dp(32) : cy - ((MainActivity) getContext()).dp(32);
                c.save(); c.rotate(gas ? 90 : -90, cx, iy);   // the steering chevrons turned up (gas) or down (brake)
                SvgIcon.draw(c, p, SvgIcon.STEER_L, cx, iy, w * 0.44f, ic, 2.6f, true);
                c.restore();
                text(c, gas ? "GAS" : "BRAKE", cx, ty, ((MainActivity) getContext()).dp(15), ic);
            } else if (kind == NOS) {
                final float lv = Math.max(0f, Math.min(1f, MainActivity.nNosLevel()));
                SvgIcon.draw(c, p, SvgIcon.NITRO, cx, cy - ((MainActivity) getContext()).dp(15), ((MainActivity) getContext()).dp(30), ic, 1.8f, true);
                text(c, "N2O", cx, cy + ((MainActivity) getContext()).dp(13), ((MainActivity) getContext()).dp(14), ic);
                final float bw = w * 0.46f, bx = cx - bw / 2, by = r.bottom - ((MainActivity) getContext()).dp(11);
                p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(((MainActivity) getContext()).dp(3.5f)); p.setStrokeCap(Paint.Cap.ROUND);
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
