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

    class SvgIcon {
        static final String[] STEER_L = { "FM14.5 5.5v13L4.5 12z", "FM21 5.5v13l-8.5-6.5z" };
        static final String[] STEER_R = { "FM9.5 5.5v13L19.5 12z", "FM3 5.5v13l8.5-6.5z" };
        static final String[] PEDAL_GAS = { "M8.2 2.8h7.6a1.6 1.6 0 0 1 1.6 1.4l1.4 15.2a2 2 0 0 1-2 2.2H7.2a2 2 0 0 1-2-2.2L6.6 4.2a1.6 1.6 0 0 1 1.6-1.4z", "FM8.4 7h7.2v1.9H8.4z", "FM8.2 11h7.6v1.9H8.2z", "FM8 15h8v1.9H8z" };
        static final String[] PEDAL_BRAKE = { "M5.5 5.5h13a3 3 0 0 1 3 3v7a3 3 0 0 1-3 3h-13a3 3 0 0 1-3-3v-7a3 3 0 0 1 3-3z", "FM6.8 9h1.9v6H6.8z", "FM11 9h1.9v6H11z", "FM15.3 9h1.9v6h-1.9z" };
        static final String[] NITRO = { "FM13.4 2.4L5.2 13.2h5.6l-1.4 8.4 9.4-11.8h-5.8z" };
        static final String[] HANDBRAKE = { "M12 5.8a6.2 6.2 0 1 0 0 12.4 6.2 6.2 0 1 0 0-12.4z", "M12 8.8v3.9", "FM12 14.1a1 1 0 1 0 0 2 1 1 0 1 0 0-2z", "M4.63 6.84A9 9 0 0 0 4.63 17.16", "M19.37 6.84A9 9 0 0 1 19.37 17.16" };
        static final String[] MOON = { "FM12 3a6 6 0 0 0 9 9 9 9 0 1 1-9-9z" };
        static final String[] SUN = { "FM12 7.5a4.5 4.5 0 1 0 0 9 4.5 4.5 0 1 0 0-9z", "M12 2v2.2", "M12 19.8V22", "M4.93 4.93l1.55 1.55", "M17.52 17.52l1.55 1.55", "M2 12h2.2", "M19.8 12H22", "M6.48 17.52l-1.55 1.55", "M19.07 4.93l-1.55 1.55" };
        static final String[] WHEEL = { "M12 3a9 9 0 1 0 0 18 9 9 0 1 0 0-18z", "FM12 9.3a2.7 2.7 0 1 0 0 5.4 2.7 2.7 0 1 0 0-5.4z", "M3.3 11.2h5.9", "M14.8 11.2h5.9", "M12 14.7V20.7" };
        static final String[] SLIDERS = { "M21 4h-7", "M10 4H3", "M21 12h-9", "M8 12H3", "M21 20h-5", "M12 20H3", "M14 2v4", "M8 10v4", "M16 18v4" };
        static final String[] CAMERA = { "M3 8a2 2 0 0 1 2-2h2l1.6-2h6.8l1.6 2h2a2 2 0 0 1 2 2v10a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z", "FM12 9.4a3.6 3.6 0 1 0 0 7.2 3.6 3.6 0 1 0 0-7.2z" };
        static final String[] RAIN = { "M7 16.5a4.5 4.5 0 0 1-.3-9 5.5 5.5 0 0 1 10.5 1.2A3.8 3.8 0 0 1 17 16.5z", "M8 19l-1 2", "M13 19l-1 2", "M18 19l-1 2" };
        static final String[] CLOSE = { "M18 6L6 18", "M6 6l12 12" };
        static final String[] RESET = { "M3.5 12a8.5 8.5 0 1 0 2.7-6.2", "FM2.6 2.8v6.6h6.6z" };
        static final java.util.HashMap<String, Path> cache = new java.util.HashMap<>();

        // draws the icon centred at (cx, cy), `size` px wide, in colour `col`, with a soft glow underneath; later paths of a chevron pair are dimmer
        static void draw(Canvas c, Paint p, String[] paths, float cx, float cy, float size, int col, float stroke, boolean glow) {
            c.save(); c.translate(cx - size / 2, cy - size / 2); final float k = size / 24f; c.scale(k, k);
            p.setStyle(Paint.Style.STROKE); p.setStrokeCap(Paint.Cap.ROUND); p.setStrokeJoin(Paint.Join.ROUND); p.setShader(null);
            for (int i = 0; i < paths.length; i++) {
                final boolean fillP = paths[i].charAt(0) == 'F'; Path path = parse(fillP ? paths[i].substring(1) : paths[i]);
                final boolean dim = paths == STEER_L || paths == STEER_R ? i == 1 : false;
                final int cc = dim ? (col & 0x00FFFFFF) | 0x70000000 : col;
                if (fillP) { p.setStyle(Paint.Style.FILL); p.setColor(cc); c.drawPath(path, p); p.setStyle(Paint.Style.STROKE); continue; }
                if (glow) { p.setStrokeWidth(stroke * 2.3f); p.setColor((cc & 0x00FFFFFF) | ((cc >>> 24) / 4 << 24)); c.drawPath(path, p); }
                p.setStrokeWidth(stroke); p.setColor(cc); c.drawPath(path, p);
            }
            c.restore();
        }

        static Path parse(String d) {
            Path cached = cache.get(d); if (cached != null) return cached;
            java.util.ArrayList<String> t = new java.util.ArrayList<>();
            java.util.regex.Matcher m = java.util.regex.Pattern.compile("[MmLlHhVvCcQqAaZz]|-?(?:\\d+\\.?\\d*|\\.\\d+)(?:[eE][-+]?\\d+)?").matcher(d);
            while (m.find()) t.add(m.group());
            Path path = new Path(); int i = 0; char cmd = 'M'; float x = 0, y = 0, sx = 0, sy = 0;
            while (i < t.size()) {
                String tok = t.get(i);
                if (Character.isLetter(tok.charAt(0))) { cmd = tok.charAt(0); i++; if (cmd == 'Z' || cmd == 'z') { path.close(); x = sx; y = sy; continue; } }
                final boolean rel = Character.isLowerCase(cmd);
                switch (Character.toUpperCase(cmd)) {
                    case 'M': { float nx = f(t, i++) + (rel ? x : 0), ny = f(t, i++) + (rel ? y : 0); path.moveTo(nx, ny); x = sx = nx; y = sy = ny; cmd = rel ? 'l' : 'L'; break; }
                    case 'L': { float nx = f(t, i++) + (rel ? x : 0), ny = f(t, i++) + (rel ? y : 0); path.lineTo(nx, ny); x = nx; y = ny; break; }
                    case 'H': { float nx = f(t, i++) + (rel ? x : 0); path.lineTo(nx, y); x = nx; break; }
                    case 'V': { float ny = f(t, i++) + (rel ? y : 0); path.lineTo(x, ny); y = ny; break; }
                    case 'C': { float x1 = f(t, i++) + (rel ? x : 0), y1 = f(t, i++) + (rel ? y : 0), x2 = f(t, i++) + (rel ? x : 0), y2 = f(t, i++) + (rel ? y : 0), nx = f(t, i++) + (rel ? x : 0), ny = f(t, i++) + (rel ? y : 0);
                        path.cubicTo(x1, y1, x2, y2, nx, ny); x = nx; y = ny; break; }
                    case 'Q': { float x1 = f(t, i++) + (rel ? x : 0), y1 = f(t, i++) + (rel ? y : 0), nx = f(t, i++) + (rel ? x : 0), ny = f(t, i++) + (rel ? y : 0);
                        path.quadTo(x1, y1, nx, ny); x = nx; y = ny; break; }
                    case 'A': { float rx = f(t, i++), ry = f(t, i++); i++; boolean large = f(t, i++) != 0, sweep = f(t, i++) != 0;
                        float nx = f(t, i++) + (rel ? x : 0), ny = f(t, i++) + (rel ? y : 0); arc(path, x, y, rx, ry, large, sweep, nx, ny); x = nx; y = ny; break; }
                    default: i++;
                }
            }
            cache.put(d, path); return path;
        }
        static float f(java.util.ArrayList<String> t, int i) { return i < t.size() ? Float.parseFloat(t.get(i)) : 0f; }

        // SVG elliptical arc (axis-aligned) -> Path.arcTo (endpoint to centre parameterisation, SVG spec F.6.5)
        static void arc(Path path, float x0, float y0, float rx, float ry, boolean large, boolean sweep, float x, float y) {
            rx = Math.abs(rx); ry = Math.abs(ry);
            if (rx == 0 || ry == 0 || (x0 == x && y0 == y)) { path.lineTo(x, y); return; }
            double dx = (x0 - x) / 2.0, dy = (y0 - y) / 2.0, lam = dx * dx / (rx * (double) rx) + dy * dy / (ry * (double) ry);
            if (lam > 1) { double sq = Math.sqrt(lam); rx *= sq; ry *= sq; }
            double num = rx * rx * ry * ry - rx * rx * dy * dy - ry * ry * dx * dx, den = rx * rx * dy * dy + ry * ry * dx * dx;
            double co = (large == sweep ? -1 : 1) * Math.sqrt(Math.max(0, num / den));
            double cxp = co * (rx * dy / ry), cyp = co * -(ry * dx / rx), cx = cxp + (x0 + x) / 2.0, cy = cyp + (y0 + y) / 2.0;
            double th1 = Math.atan2((dy - cyp) / ry, (dx - cxp) / rx), th2 = Math.atan2((-dy - cyp) / ry, (-dx - cxp) / rx), dth = th2 - th1;
            if (!sweep && dth > 0) dth -= 2 * Math.PI; else if (sweep && dth < 0) dth += 2 * Math.PI;
            path.arcTo(new RectF((float) (cx - rx), (float) (cy - ry), (float) (cx + rx), (float) (cy + ry)), (float) Math.toDegrees(th1), (float) Math.toDegrees(dth));
        }
    }
