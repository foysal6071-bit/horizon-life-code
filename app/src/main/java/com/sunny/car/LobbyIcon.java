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

    class LobbyIcon extends View {
        final int kind; final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        LobbyIcon(Context c, int kind) { super(c); this.kind = kind; }
        @Override protected void onDraw(Canvas c) {
            float w = getWidth(), h = getHeight(), s = Math.min(w, h); c.save(); c.translate((w - s) / 2, (h - s) / 2); c.scale(s / 100f, s / 100f);
            p.setStyle(Paint.Style.FILL); p.setColor(Color.WHITE); p.setStrokeCap(Paint.Cap.ROUND); p.setStrokeJoin(Paint.Join.ROUND);
            Path q = new Path();
            switch (kind) {
                case 0: {   // gear
                    p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(18); c.drawCircle(50, 50, 26, p);
                    p.setStrokeWidth(15); for (int i = 0; i < 8; i++) { double a = i * Math.PI / 4; c.drawLine(50 + (float) Math.cos(a) * 33, 50 + (float) Math.sin(a) * 33, 50 + (float) Math.cos(a) * 44, 50 + (float) Math.sin(a) * 44, p); }
                    break; }
                case 1: {   // car (front view)
                    q.moveTo(14, 62); q.lineTo(14, 50); q.lineTo(24, 28); q.quadTo(26, 22, 34, 22); q.lineTo(66, 22); q.quadTo(74, 22, 76, 28); q.lineTo(86, 50); q.lineTo(86, 62); q.close(); c.drawPath(q, p);
                    c.drawRoundRect(new RectF(14, 58, 30, 80), 4, 4, p); c.drawRoundRect(new RectF(70, 58, 86, 80), 4, 4, p);
                    p.setColor(0xFF2A2D35); Path w2 = new Path(); w2.moveTo(30, 32); w2.lineTo(70, 32); w2.lineTo(78, 48); w2.lineTo(22, 48); w2.close(); c.drawPath(w2, p);
                    c.drawCircle(27, 57, 4.5f, p); c.drawCircle(73, 57, 4.5f, p); break; }
                case 2: {   // stats bars
                    c.drawRoundRect(new RectF(14, 52, 34, 90), 3, 3, p); c.drawRoundRect(new RectF(40, 12, 60, 90), 3, 3, p); c.drawRoundRect(new RectF(66, 34, 86, 90), 3, 3, p); break; }
                case 3: {   // trophy
                    q.moveTo(28, 12); q.lineTo(72, 12); q.lineTo(72, 40); q.quadTo(72, 62, 50, 64); q.quadTo(28, 62, 28, 40); q.close(); c.drawPath(q, p);
                    p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(7); c.drawArc(new RectF(8, 16, 34, 44), 90, 180, false, p); c.drawArc(new RectF(66, 16, 92, 44), -90, 180, false, p);
                    p.setStyle(Paint.Style.FILL); c.drawRect(44, 62, 56, 78, p); c.drawRoundRect(new RectF(30, 78, 70, 90), 4, 4, p); break; }
                case 4: {   // shopping cart
                    p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(8); q.moveTo(6, 14); q.lineTo(20, 14); q.lineTo(30, 62); q.lineTo(78, 62); c.drawPath(q, p);
                    p.setStyle(Paint.Style.FILL); Path b = new Path(); b.moveTo(23, 26); b.lineTo(92, 26); b.lineTo(82, 54); b.lineTo(29, 54); b.close(); c.drawPath(b, p);
                    c.drawCircle(38, 80, 8, p); c.drawCircle(70, 80, 8, p); break; }
                case 5: {   // person (avatar)
                    p.setColor(0xFFDCDDE2); c.drawCircle(50, 38, 20, p); c.drawArc(new RectF(16, 62, 84, 130), 180, 180, true, p); break; }
                case 6: {   // checkered flag
                    p.setColor(0xFF1B1B1F); c.drawRoundRect(new RectF(14, 8, 22, 94), 3, 3, p);
                    Path f = new Path(); f.moveTo(22, 14); f.cubicTo(44, 4, 56, 28, 90, 14); f.lineTo(90, 62); f.cubicTo(56, 76, 44, 52, 22, 62); f.close();
                    c.save(); c.clipPath(f); p.setColor(Color.WHITE); c.drawRect(0, 0, 100, 100, p); p.setColor(0xFF1B1B1F);
                    for (int r = 0; r < 5; r++) for (int cc = 0; cc < 6; cc++) if (((r + cc) & 1) == 0) c.drawRect(22 + cc * 12, 4 + r * 14, 34 + cc * 12, 18 + r * 14, p);
                    c.restore(); break; }
                case 7: {   // plus
                    p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(13); c.drawLine(50, 18, 50, 82, p); c.drawLine(18, 50, 82, 50, p); break; }
                case 8: {   // coin
                    p.setColor(0xFFB8741A); c.drawCircle(50, 50, 47, p); p.setColor(0xFFFFC21A); c.drawCircle(50, 50, 41, p); p.setColor(0xFFFFE070); c.drawCircle(50, 50, 31, p);
                    p.setColor(0xFFE59A10); p.setTextAlign(Paint.Align.CENTER); p.setTypeface(Typeface.DEFAULT_BOLD); p.setTextSize(52); c.drawText("$", 50, 69, p); break; }
                case 9: {   // gem
                    Path gm = new Path(); gm.moveTo(26, 14); gm.lineTo(74, 14); gm.lineTo(94, 38); gm.lineTo(50, 92); gm.lineTo(6, 38); gm.close();
                    p.setShader(new LinearGradient(0, 14, 0, 92, 0xFF7FE3FF, 0xFF1C7BE0, Shader.TileMode.CLAMP)); c.drawPath(gm, p); p.setShader(null);
                    p.setColor(0x66FFFFFF); Path t = new Path(); t.moveTo(26, 14); t.lineTo(50, 38); t.lineTo(74, 14); t.close(); c.drawPath(t, p);
                    p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(3); p.setColor(0x88FFFFFF); c.drawLine(6, 38, 94, 38, p); c.drawLine(50, 38, 50, 92, p); break; }
            }
            c.restore();
        }
    }
