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

    class CarPreview extends View {
        int col; final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        CarPreview(Context c, int rgb) { super(c); col = rgb; }
        void setColor(int rgb) { col = rgb; invalidate(); }
        @Override protected void onDraw(Canvas c) {
            float w = getWidth(), h = getHeight(), s = Math.min(w / 320f, h / 130f);
            c.save(); c.translate((w - 320f * s) / 2f, (h - 130f * s) / 2f); c.scale(s, s);
            p.setStyle(Paint.Style.FILL); p.setColor(0x55000000); c.drawOval(new RectF(20, 100, 300, 124), p);          // ground shadow
            Path b = new Path(); b.moveTo(10, 92); b.lineTo(14, 70); b.quadTo(20, 60, 50, 56); b.lineTo(100, 38); b.quadTo(130, 18, 160, 18); b.lineTo(205, 18); b.quadTo(235, 20, 252, 46);
            b.lineTo(296, 56); b.quadTo(310, 62, 310, 80); b.lineTo(308, 92); b.close();
            p.setColor(0xFF000000 | col); c.drawPath(b, p);
            p.setColor(0x33FFFFFF); c.drawRect(14, 76, 306, 79, p);                                                    // body line
            Path gl2 = new Path(); gl2.moveTo(108, 40); gl2.quadTo(134, 24, 160, 24); gl2.lineTo(200, 24); gl2.quadTo(226, 26, 240, 46); gl2.lineTo(108, 46); gl2.close();
            p.setColor(0xFF1A2230); c.drawPath(gl2, p);
            p.setColor(0x33FFFFFF); c.drawRect(166, 24, 170, 46, p);
            p.setColor(0xFF0A0A0C); c.drawCircle(76, 94, 22, p); c.drawCircle(248, 94, 22, p);
            p.setColor(0xFFC8CCD4); c.drawCircle(76, 94, 13, p); c.drawCircle(248, 94, 13, p);
            p.setColor(0xFF2A2D35); c.drawCircle(76, 94, 5, p); c.drawCircle(248, 94, 5, p);
            c.restore();
        }
    }
