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

    class CropView extends View {
        final Bitmap bmp; final Matrix m = new Matrix(); float cx, cy, rad, minS, lx, ly;
        final Paint ip = new Paint(Paint.FILTER_BITMAP_FLAG | Paint.ANTI_ALIAS_FLAG), dim = new Paint(Paint.ANTI_ALIAS_FLAG), ring = new Paint(Paint.ANTI_ALIAS_FLAG); final Path hole = new Path(); final ScaleGestureDetector sg;
        CropView(Context c, Bitmap b) {
            super(c); bmp = b; dim.setColor(0xB30B0E14); ring.setStyle(Paint.Style.STROKE); ring.setColor(0xFFFFFFFF); ring.setStrokeWidth(2.5f * c.getResources().getDisplayMetrics().density);
            sg = new ScaleGestureDetector(c, new ScaleGestureDetector.SimpleOnScaleGestureListener() { public boolean onScale(ScaleGestureDetector d) {
                float cur = scaleNow(), ns = Math.max(minS, Math.min(minS * 6f, cur * d.getScaleFactor())); m.postScale(ns / cur, ns / cur, d.getFocusX(), d.getFocusY()); clamp(); invalidate(); return true; } });
        }
        float scaleNow() { float[] v = new float[9]; m.getValues(v); return v[Matrix.MSCALE_X]; }
        @Override protected void onSizeChanged(int w, int h, int ow, int oh) {
            cx = w * 0.42f; cy = h / 2f; rad = Math.min(h * 0.36f, w * 0.3f); minS = 2 * rad / Math.min(bmp.getWidth(), bmp.getHeight());
            m.reset(); m.postScale(minS, minS); m.postTranslate(cx - bmp.getWidth() * minS / 2, cy - bmp.getHeight() * minS / 2);
            hole.reset(); hole.addRect(0, 0, w, h, Path.Direction.CW); hole.addCircle(cx, cy, rad, Path.Direction.CCW);
        }
        void clamp() {   // the photo must always cover the whole circle
            RectF r = new RectF(0, 0, bmp.getWidth(), bmp.getHeight()); m.mapRect(r); float dx = 0, dy = 0;
            if (r.left > cx - rad) dx = cx - rad - r.left; else if (r.right < cx + rad) dx = cx + rad - r.right;
            if (r.top > cy - rad) dy = cy - rad - r.top; else if (r.bottom < cy + rad) dy = cy + rad - r.bottom;
            m.postTranslate(dx, dy);
        }
        @Override public boolean onTouchEvent(MotionEvent e) {
            sg.onTouchEvent(e); int a = e.getActionMasked();
            if (a == MotionEvent.ACTION_DOWN || a == MotionEvent.ACTION_POINTER_DOWN || a == MotionEvent.ACTION_POINTER_UP) { int pi = (a == MotionEvent.ACTION_POINTER_UP && e.getActionIndex() == 0) ? 1 : 0; if (pi < e.getPointerCount()) { lx = e.getX(pi); ly = e.getY(pi); } }
            else if (a == MotionEvent.ACTION_MOVE && !sg.isInProgress() && e.getPointerCount() == 1) { m.postTranslate(e.getX() - lx, e.getY() - ly); lx = e.getX(); ly = e.getY(); clamp(); invalidate(); }
            return true;
        }
        @Override protected void onDraw(Canvas c) { c.drawBitmap(bmp, m, ip); c.drawPath(hole, dim); c.drawCircle(cx, cy, rad, ring); }
        Bitmap result() {   // what is inside the circle, 96 x 96
            Bitmap big = Bitmap.createBitmap(288, 288, Bitmap.Config.ARGB_8888); Canvas c = new Canvas(big); Matrix om = new Matrix(m); om.postTranslate(-(cx - rad), -(cy - rad)); om.postScale(288f / (2 * rad), 288f / (2 * rad)); c.drawBitmap(bmp, om, ip);
            return Bitmap.createScaledBitmap(big, 96, 96, true);
        }
    }
