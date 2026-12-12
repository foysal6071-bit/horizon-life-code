package com.sunny.car;

import android.media.AudioAttributes;
import android.media.AudioFormat;
import android.media.AudioRecord;
import android.media.AudioTrack;
import android.media.MediaRecorder;
import android.media.audiofx.AcousticEchoCanceler;
import android.media.audiofx.NoiseSuppressor;
import java.util.ArrayDeque;

/**
 * Voice chat for a friends' room (like the PUBG / Free Fire squad voice): 16 kHz mono, 20 ms frames, mu-law (1 byte per sample, 16 KB/s) over the same UDP socket as the game
 * (LanPlay.sendVoice / LanPlay.VoiceSink). The mic only sends while somebody is actually talking (voice gate), the speaker mixes every friend who talks into one AudioTrack.
 * Capture and playback each run in their own thread; nothing here touches the UI thread.
 */
final class VoiceChat implements LanPlay.VoiceSink {
    static final int RATE = 16000, FRAME = 320;          // 320 samples = 20 ms
    private final LanPlay lan;
    volatile boolean micOn, spkOn = true; volatile String error;
    private volatile boolean released;
    private final long[] heard = new long[LanPlay.MAX]; private volatile long selfAt;
    private final ArrayDeque<byte[]>[] q; private final boolean[] primed = new boolean[LanPlay.MAX]; private volatile long lastAny;
    private Thread capT, playT;

    @SuppressWarnings("unchecked")
    VoiceChat(LanPlay lan) { this.lan = lan; q = new ArrayDeque[LanPlay.MAX]; for (int i = 0; i < q.length; i++) q[i] = new ArrayDeque<>(); }

    // ---- mu-law (G.711) ----
    private static final short[] DEC = new short[256];
    static { for (int i = 0; i < 256; i++) { int u = ~i & 0xFF, sign = u & 0x80, exp = (u >> 4) & 7, man = u & 15; int s = (((man << 3) + 0x84) << exp) - 0x84; DEC[i] = (short) (sign != 0 ? -s : s); } }
    private static byte enc(short pcm) {
        int s = pcm, sign = 0; if (s < 0) { s = -s; sign = 0x80; } if (s > 32635) s = 32635; s += 0x84;
        int exp = 7; for (int m = 0x4000; (s & m) == 0 && exp > 0; m >>= 1) exp--;
        int man = (s >> (exp + 3)) & 15; return (byte) ~(sign | (exp << 4) | man);
    }

    boolean speaking(int slot) { return slot >= 0 && slot < heard.length && System.currentTimeMillis() - heard[slot] < 350; }
    boolean selfSpeaking() { return micOn && System.currentTimeMillis() - selfAt < 350; }

    // ---------------- microphone ----------------
    /** start / stop sending my voice; false = the microphone could not be opened */
    synchronized boolean setMic(boolean on) {
        if (released) return false;
        if (!on) { micOn = false; return true; }
        if (micOn) return true;
        final AudioRecord r = open(); if (r == null) { error = "Microphone not available"; return false; }
        micOn = true; error = null;
        capT = new Thread(new Runnable() { public void run() { capture(r); } }, "hd-voice-mic"); capT.setDaemon(true); capT.setPriority(Thread.MAX_PRIORITY); capT.start();
        return true;
    }
    private AudioRecord open() {
        final int min = AudioRecord.getMinBufferSize(RATE, AudioFormat.CHANNEL_IN_MONO, AudioFormat.ENCODING_PCM_16BIT); if (min <= 0) return null;
        final int[] src = {MediaRecorder.AudioSource.VOICE_COMMUNICATION, MediaRecorder.AudioSource.MIC};   // VOICE_COMMUNICATION = the phone's own echo / noise filters when it has them
        for (int s : src) try {
            AudioRecord r = new AudioRecord(s, RATE, AudioFormat.CHANNEL_IN_MONO, AudioFormat.ENCODING_PCM_16BIT, Math.max(min, FRAME * 2 * 6));
            if (r.getState() == AudioRecord.STATE_INITIALIZED) {
                try { if (AcousticEchoCanceler.isAvailable()) { AcousticEchoCanceler e = AcousticEchoCanceler.create(r.getAudioSessionId()); if (e != null) e.setEnabled(true); } } catch (Throwable t) { }
                try { if (NoiseSuppressor.isAvailable()) { NoiseSuppressor n = NoiseSuppressor.create(r.getAudioSessionId()); if (n != null) n.setEnabled(true); } } catch (Throwable t) { }
                return r;
            }
            r.release();
        } catch (Throwable t) { }
        return null;
    }
    private void capture(AudioRecord r) {
        final short[] pcm = new short[FRAME]; final byte[] out = new byte[FRAME]; double floor = 300; int hang = 0;
        try {
            r.startRecording();
            while (micOn && !released && lan.inRoom()) {
                int got = 0; while (got < FRAME) { int n = r.read(pcm, got, FRAME - got); if (n <= 0) { micOn = false; error = "Microphone stopped"; break; } got += n; }
                if (got < FRAME) break;
                double e = 0; for (int i = 0; i < FRAME; i++) e += (double) pcm[i] * pcm[i]; final double rms = Math.sqrt(e / FRAME);
                if (rms < floor * 2) floor = floor * 0.97 + rms * 0.03; floor = Math.max(120, Math.min(1500, floor));   // learns the room noise, so a fan or the engine of the friend's car next to him does not keep the gate open
                if (rms > floor * 2.6 + 150) hang = 12; else if (hang > 0) hang--;                                        // 12 frames (240 ms) of hang time: no clipped word endings
                if (hang == 0) continue;
                for (int i = 0; i < FRAME; i++) { int v = pcm[i] * 2; out[i] = enc((short) Math.max(-32768, Math.min(32767, v))); }   // x2 gain: phone mics are quiet
                selfAt = System.currentTimeMillis(); lan.sendVoice(out, FRAME);
            }
        } catch (Throwable t) { error = "Microphone error"; }
        finally { micOn = false; try { r.stop(); } catch (Throwable t) { } r.release(); }
    }

    // ---------------- speaker ----------------
    @Override public void onVoice(int slot, byte[] d, int off, int len) {
        if (released || slot < 0 || slot >= q.length || len <= 0 || len > FRAME * 2) return;
        final long now = System.currentTimeMillis(); heard[slot] = now; lastAny = now;
        if (!spkOn) return;
        final byte[] f = new byte[len]; System.arraycopy(d, off, f, 0, len);
        synchronized (q) { ArrayDeque<byte[]> a = q[slot]; a.addLast(f); while (a.size() > 10) a.pollFirst(); }       // never more than 200 ms behind
        ensurePlayback();
    }
    private synchronized void ensurePlayback() {
        if (playT != null && playT.isAlive()) return;
        playT = new Thread(new Runnable() { public void run() { play(); } }, "hd-voice-spk"); playT.setDaemon(true); playT.setPriority(Thread.MAX_PRIORITY); playT.start();
    }
    private void play() {
        AudioTrack t = null;
        try {
            final int min = AudioTrack.getMinBufferSize(RATE, AudioFormat.CHANNEL_OUT_MONO, AudioFormat.ENCODING_PCM_16BIT);
            t = new AudioTrack.Builder()
                .setAudioAttributes(new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_MEDIA).setContentType(AudioAttributes.CONTENT_TYPE_SPEECH).build())
                .setAudioFormat(new AudioFormat.Builder().setEncoding(AudioFormat.ENCODING_PCM_16BIT).setSampleRate(RATE).setChannelMask(AudioFormat.CHANNEL_OUT_MONO).build())
                .setBufferSizeInBytes(Math.max(min, FRAME * 2 * 4)).setTransferMode(AudioTrack.MODE_STREAM).build();
            t.play();
            final short[] mix = new short[FRAME]; final int[] acc = new int[FRAME];
            while (!released && System.currentTimeMillis() - lastAny < 8000) {                  // stops by itself after 8 s of silence; the next voice packet starts it again
                java.util.Arrays.fill(acc, 0);
                synchronized (q) {
                    for (int s = 0; s < q.length; s++) {
                        final ArrayDeque<byte[]> a = q[s];
                        if (!primed[s]) { if (a.size() >= 2) primed[s] = true; else continue; }   // 40 ms of cushion against Wi-Fi jitter before a speaker starts
                        final byte[] f = a.pollFirst(); if (f == null) { primed[s] = false; continue; }
                        for (int i = 0; i < f.length && i < FRAME; i++) acc[i] += DEC[f[i] & 0xFF];
                    }
                }
                for (int i = 0; i < FRAME; i++) mix[i] = (short) Math.max(-32768, Math.min(32767, acc[i]));
                t.write(mix, 0, FRAME);                                                          // blocking write = the 20 ms clock of the playback
            }
        } catch (Throwable e) { }
        finally { if (t != null) { try { t.stop(); } catch (Throwable e) { } t.release(); } synchronized (q) { for (int i = 0; i < q.length; i++) { q[i].clear(); primed[i] = false; } } }
    }

    void release() { released = true; micOn = false; }
}
