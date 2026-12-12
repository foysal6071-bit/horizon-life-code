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

    class RoomBtn extends FrameLayout {
        final android.widget.ImageView icon; final TextView label; final float dn, rad; int styleKey = 0;
        RoomBtn(android.content.Context ctx, float dn, float rad, int iconRes, float iconDp, String text, float size) {
            super(ctx); this.dn = dn; this.rad = rad;
            LinearLayout row = new LinearLayout(((MainActivity) getContext())); row.setOrientation(LinearLayout.HORIZONTAL); row.setGravity(Gravity.CENTER);
            icon = new android.widget.ImageView(((MainActivity) getContext())); if (iconRes != 0) { icon.setImageResource(iconRes); row.addView(icon, new LinearLayout.LayoutParams((int) (iconDp * dn), (int) (iconDp * dn))); }
            label = ((MainActivity) getContext()).lobbyText(text, size, Color.WHITE, true); label.setShadowLayer(0, 0, 0, 0); label.setLetterSpacing(0.08f); label.setSingleLine(true); label.setIncludeFontPadding(false);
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
