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

    class Toggle extends View {
        boolean on; final int accent; final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        Toggle(Context ctx, boolean on, int accent, final MainActivity.BoolCb cb) {
            super(ctx); this.on = on; this.accent = accent; setClickable(true);
            setOnClickListener(new View.OnClickListener() { public void onClick(View v) { Toggle.this.on = !Toggle.this.on; invalidate(); cb.on(Toggle.this.on); } });
        }
        @Override protected void onMeasure(int w, int h) { setMeasuredDimension((int) ((MainActivity) getContext()).dp(48), (int) ((MainActivity) getContext()).dp(28)); }
        @Override protected void onDraw(Canvas c) {
            float w = getWidth(), h = getHeight(), r = h / 2;
            p.setStyle(Paint.Style.FILL); p.setColor(on ? 0x55FFFFFF : 0x14FFFFFF); c.drawRoundRect(new RectF(0, 0, w, h), r, r, p);
            p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(((MainActivity) getContext()).dp(1.2f)); p.setColor(on ? 0xCCFFFFFF : 0x66FFFFFF); c.drawRoundRect(new RectF(((MainActivity) getContext()).dp(0.6f), ((MainActivity) getContext()).dp(0.6f), w - ((MainActivity) getContext()).dp(0.6f), h - ((MainActivity) getContext()).dp(0.6f)), r, r, p); p.setStyle(Paint.Style.FILL);
            p.setColor(on ? 0xFFFFFFFF : 0xFFAEB6C2); c.drawCircle(on ? w - r : r, r, r - ((MainActivity) getContext()).dp(3.5f), p);
        }
    }
